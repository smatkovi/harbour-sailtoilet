#include "NetworkAccess.h"
#include "NoOpCookieJar.h"
#include "HttpRequestGuard.h"
#include "../app/Logging.h"

#include <QAuthenticator>
#include <QDir>
#include <QNetworkDiskCache>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSslConfiguration>
#include <QSslSocket>
#include <QList>

namespace {

// Tile disk cache only.
const qint64 kTileDiskCacheBytes = 40LL * 1024LL * 1024LL;

} // namespace

// The language header sent on every request of both channels (FR-55,
// ADR-067, MIT-NET-13). Without it Qt fills the header from the system
// locale and every request leaks the phone language. It is a compile-time
// constant, identical for every user, and never derived from the locale,
// settings or the in-app language choice.
static const char kAcceptLanguage[] = "en";

NetworkAccess::NetworkAccess(const QString &userAgent, const QString &tileCacheDir, QObject *parent)
    : QObject(parent)
    , m_cookieJar(new NoOpCookieJar(this))
    , m_cache(nullptr)
    , m_userAgent(userAgent.toUtf8())
    , m_requestCount(0)
    , m_lastVerdict(NetworkPolicy::Admitted)
{
    // setCookieJar() re-parents the jar onto m_nam, which then owns it; m_nam
    // is a member, so the jar dies with this object without a double delete.
    m_nam.setCookieJar(m_cookieJar);

    // TLS 1.2 floor, no ceiling. TlsV1_2OrLater exists since Qt 5.5; on the
    // device's Qt 5.6 (built against OpenSSL 1.1+) it uses the version-
    // flexible method, so TLS 1.3 is negotiated where the server wants it.
    // QSsl::TlsV1_2 would pin exactly 1.2, and overpass-api.de accepts only
    // TLS 1.3. VerifyPeer is Qt's default but is set explicitly so a changed
    // default cannot weaken it. No custom CA: the system store is the only
    // trust anchor.
    QSslConfiguration cfg = QSslConfiguration::defaultConfiguration();
    cfg.setProtocol(QSsl::TlsV1_2OrLater);
    cfg.setPeerVerifyMode(QSslSocket::VerifyPeer);
    QSslConfiguration::setDefaultConfiguration(cfg);

    // The disk cache is for tiles only; Overpass requests opt out per
    // request in issue().
    if (!tileCacheDir.isEmpty()) {
        QDir().mkpath(tileCacheDir);
        m_cache = new QNetworkDiskCache(this);
        m_cache->setCacheDirectory(tileCacheDir);
        m_cache->setMaximumCacheSize(kTileDiskCacheBytes);
        m_nam.setCache(m_cache);   // re-parents onto m_nam, as with the jar
    }

    // Never answer an auth challenge; abort instead. String-based connects
    // fail silently at runtime, so each result is checked.
    {
        const bool c = connect(&m_nam, SIGNAL(authenticationRequired(QNetworkReply *, QAuthenticator *)),
                               this, SLOT(onAuthenticationRequired(QNetworkReply *, QAuthenticator *)));
        Q_ASSERT(c);
        if (!c) qCWarning(lcNet, "NetworkAccess: authenticationRequired -> onAuthenticationRequired connect failed");
    }
    {
        const bool c = connect(&m_nam, SIGNAL(proxyAuthenticationRequired(QNetworkProxy, QAuthenticator *)),
                               this, SLOT(onProxyAuthenticationRequired(QNetworkProxy, QAuthenticator *)));
        Q_ASSERT(c);
        if (!c) qCWarning(lcNet, "NetworkAccess: proxyAuthenticationRequired -> onProxyAuthenticationRequired connect failed");
    }
}

bool NetworkAccess::networkAllowed() const
{
    return m_policy.networkAllowed();
}

void NetworkAccess::setNetworkAllowed(bool allowed)
{
    if (m_policy.networkAllowed() == allowed) {
        return;
    }
    m_policy.setNetworkAllowed(allowed);
    // Diagnostic: a boolean, nothing else.
    qDiag("diag: foreground gate allowed=%d", allowed ? 1 : 0);
    emit networkAllowedChanged();
    if (!allowed) {
        abortChannel(NetworkPolicy::TileChannel);
    }
}

void NetworkAccess::abortAll()
{
    // Aborts go through HttpRequestGuard::abortReply(), never a bare abort():
    // the guard must record its outcome before the device closes.
    abortChannel(-1);
}

void NetworkAccess::abortChannel(int channel)
{
    // channel < 0: every channel. Iterate a snapshot, never the live hash:
    // abort() emits finished() synchronously and onReplyFinished() erases
    // the entry. Re-check contains() because one abort can remove others.
    const QList<QNetworkReply *> snapshot = m_activeReplies.keys();
    for (int i = 0; i < snapshot.size(); ++i) {
        QNetworkReply *reply = snapshot.at(i);
        if (reply && m_activeReplies.contains(reply) && reply->isRunning()
            && (channel < 0 || m_activeReplies.value(reply) == channel)) {
            HttpRequestGuard::abortReply(reply);
        }
    }
}

void NetworkAccess::clearTileCache()
{
    if (m_cache) {
        m_cache->clear();
    }
}

QNetworkReply *NetworkAccess::get(const QUrl &url, NetworkPolicy::Channel channel,
                                  qint64 maxBytes, int timeoutMs)
{
    return issue(url, channel, nullptr, maxBytes, timeoutMs);
}

QNetworkReply *NetworkAccess::post(const QUrl &url, NetworkPolicy::Channel channel,
                                   const QByteArray &formBody, qint64 maxBytes, int timeoutMs)
{
    return issue(url, channel, &formBody, maxBytes, timeoutMs);
}

QNetworkReply *NetworkAccess::issue(const QUrl &url, NetworkPolicy::Channel channel,
                                    const QByteArray *formBody, qint64 maxBytes, int timeoutMs)
{
    // The single admission decision for the whole app, made before a
    // QNetworkRequest exists. New checks belong in NetworkPolicy, where they
    // are unit-testable without I/O.
    const qint64 nowMs = m_policy.nowMs();
    const NetworkPolicy::Verdict verdict = m_policy.admit(url, channel, nowMs);
    // Recorded on every call, Admitted included, so lastVerdict() is never
    // a stale refusal.
    m_lastVerdict = verdict;
    if (verdict != NetworkPolicy::Admitted) {
        // Log the verdict and channel, never the URL.
        qCDebug(lcNet, "NetworkAccess: request refused, channel=%d verdict=%d",
                static_cast<int>(channel), static_cast<int>(verdict));
        qDiag("diag: request refused channel=%d verdict=%d", int(channel), int(verdict));
        return nullptr;
    }

    QNetworkRequest request(url);
    // Both headers are identical on every request and for every user: the
    // User-Agent comes from compile-time constants and the language header
    // is the fixed kAcceptLanguage, so nothing about the device, its locale
    // or the user's settings is added.
    request.setRawHeader("User-Agent", m_userAgent);
    request.setRawHeader("Accept-Language", kAcceptLanguage);

    if (channel == NetworkPolicy::OverpassChannel) {
        // An API response is never read from or written to disk.
        request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                             QNetworkRequest::AlwaysNetwork);
        request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    } else {
        // Tiles: use the disk cache and honour the server's HTTP caching
        // headers, which is what the OSMF tile policy asks for.
        request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                             QNetworkRequest::PreferNetwork);
        request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, true);
    }
    // No Authorization header, no credential reuse, and redirects are left at
    // Qt's default of not following.

    QNetworkReply *reply = nullptr;
    if (formBody) {
        request.setHeader(QNetworkRequest::ContentTypeHeader,
                          QStringLiteral("application/x-www-form-urlencoded"));
        reply = m_nam.post(request, *formBody);
    } else {
        reply = m_nam.get(request);
    }
    if (!reply) {
        return nullptr;
    }

    m_policy.noteStarted(channel, nowMs);
    m_activeReplies.insert(reply, static_cast<int>(channel));
    ++m_requestCount;

    // Attach the guard before the sslErrors connection below, so on a TLS
    // failure the guard's onSslErrors() records TlsFailed before anyone
    // aborts. The lambda also names TlsFailed explicitly, so the outcome is
    // right whichever receiver runs first.
    HttpRequestGuard::attach(reply, channel, maxBytes, timeoutMs);

    // Checked: a silent miss would leak the reply in m_activeReplies and in
    // the policy's in-flight accounting.
    {
        const bool c = connect(reply, SIGNAL(finished()), this, SLOT(onReplyFinished()));
        Q_ASSERT(c);
        if (!c) qCWarning(lcNet, "NetworkAccess: finished -> onReplyFinished connect failed");
    }

    connect(reply, static_cast<void (QNetworkReply::*)(const QList<QSslError> &)>(&QNetworkReply::sslErrors),
            this, [reply](const QList<QSslError> &errors) {
        // Log the count only, never a URL or certificate subject, and abort.
        qCWarning(lcNet, "NetworkAccess: TLS validation failed (%d error(s)), aborting",
                  errors.size());
        // The TlsFailed argument matters: the parameter defaults to Aborted.
        if (reply->isRunning()) {
            HttpRequestGuard::abortReply(reply, HttpRequestGuard::TlsFailed);
        }
    });

    return reply;
}

void NetworkAccess::onReplyFinished()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply) {
        return;
    }
    const QHash<QNetworkReply *, int>::iterator it = m_activeReplies.find(reply);
    if (it != m_activeReplies.end()) {
        m_policy.noteFinished(static_cast<NetworkPolicy::Channel>(it.value()));
        m_activeReplies.erase(it);
    }
}

void NetworkAccess::onAuthenticationRequired(QNetworkReply *reply, QAuthenticator *authenticator)
{
    // Neither endpoint is authenticated; a challenge means something is
    // impersonating one (or a captive portal). Offer nothing and end it.
    Q_UNUSED(authenticator)
    qCWarning(lcNet, "NetworkAccess: unexpected authentication challenge, aborting");
    if (reply && reply->isRunning()) {
        HttpRequestGuard::abortReply(reply);
    }
}

void NetworkAccess::onProxyAuthenticationRequired(const QNetworkProxy &proxy, QAuthenticator *authenticator)
{
    Q_UNUSED(proxy)
    Q_UNUSED(authenticator)
    qCWarning(lcNet, "NetworkAccess: proxy authentication challenge, aborting all");
    abortAll();
}
