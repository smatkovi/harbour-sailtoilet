#ifndef SAILTOILET_NETWORKACCESS_H
#define SAILTOILET_NETWORKACCESS_H

// Portions of this file are derived from harbour-sailtide
// (src/net/NetworkAccess.{h,cpp}), MIT licensed. Retained per CON-05.
//
// NetworkAccess: GUI thread, not exposed to QML. The one process-wide
// QNetworkAccessManager and the app's entire outbound network surface; its
// only callers are OverpassClient and TileLoader. QNetworkRequest is
// constructed nowhere else (a security gate checks this).
//
// Two hosts, each bound to exactly one channel (NetworkPolicy):
//   overpass-api.de        -> OverpassChannel   POST, 2 MiB, 30 s, 1 in flight
//   tile.openstreetmap.org -> TileChannel       GET,  256 KiB, 15 s, 2 in flight
//
// Hardening applied once, for every request:
//   - admission by NetworkPolicy::admit() at the single point in issue();
//     nothing is constructed before it returns Admitted.
//   - TLS floor and VerifyPeer; any sslErrors aborts the reply. TLS errors
//     are never ignored and no custom CA is added.
//   - redirects are never followed (Qt's default); any 3xx is reported as
//     HttpRequestGuard::Redirected.
//   - NoOpCookieJar, no Authorization header, and authentication or proxy
//     authentication challenges abort the reply instead of offering
//     credentials.
//   - User-Agent is exactly the constructor argument, built from
//     compile-time constants only (nothing device-, user- or locale-derived).
//   - Overpass responses are never cached on disk; only the tile channel
//     uses the QNetworkDiskCache (tileCacheDir, 40 MiB).
//   - size, time and status limits are attached per reply by
//     HttpRequestGuard.
//
// Foreground gate: networkAllowed starts false. AppGraph mirrors
// "application is active" into it (this class avoids QtGui to stay
// GUI-free). When it goes false nothing new is admitted and every in-flight
// tile reply is aborted; an Overpass search already on the wire may finish,
// bounded by its own timeout and size cap, so the cover can show results.

#include <QObject>
#include <QNetworkAccessManager>
#include <QHash>
#include <QString>
#include <QUrl>

#include "NetworkPolicy.h"

class NoOpCookieJar;
class QNetworkDiskCache;
class QNetworkReply;

class NetworkAccess : public QObject
{
    Q_OBJECT
public:
    // userAgent: the exact User-Agent header.
    // tileCacheDir: QNetworkDiskCache root; empty installs no cache at all.
    explicit NetworkAccess(const QString &userAgent, const QString &tileCacheDir,
                           QObject *parent = nullptr);

    // Return nullptr when NetworkPolicy declines (gate closed, bad scheme or
    // host, channel mismatch, a concurrency cap, or the circuit breaker).
    // Callers must treat nullptr as "not now", never as a network error, and
    // must not retry in a loop.
    QNetworkReply *get(const QUrl &url, NetworkPolicy::Channel channel,
                       qint64 maxBytes, int timeoutMs);
    QNetworkReply *post(const QUrl &url, NetworkPolicy::Channel channel,
                        const QByteArray &formBody, qint64 maxBytes, int timeoutMs);

    void setNetworkAllowed(bool allowed);
    bool networkAllowed() const;

    // Cumulative count of admitted requests since construction (test hook).
    int requestCount() const { return m_requestCount; }

    NetworkPolicy *policy() const { return const_cast<NetworkPolicy *>(&m_policy); }

    // The verdict NetworkPolicy::admit() returned on the most recent
    // get()/post(). OverpassClient reads it to name a refusal. Deliberately
    // not a property, invokable or slot, so QML cannot reach it.
    NetworkPolicy::Verdict lastVerdict() const { return m_lastVerdict; }

public slots:
    void abortAll();

    // Must stay a slot: StorageWorker reaches it from the worker thread via
    // QMetaObject::invokeMethod(net, "clearTileCache", ...), which resolves
    // by name. The tile cache records which map areas the user viewed, so
    // "Clear all data" must reach it.
    void clearTileCache();

signals:
    void networkAllowedChanged();

private slots:
    void onReplyFinished();
    void onAuthenticationRequired(QNetworkReply *reply, QAuthenticator *authenticator);
    void onProxyAuthenticationRequired(const QNetworkProxy &proxy, QAuthenticator *authenticator);

private:
    // Aborts the running replies of one channel (a NetworkPolicy::Channel
    // value), or of every channel when channel < 0.
    void abortChannel(int channel);
    QNetworkReply *issue(const QUrl &url, NetworkPolicy::Channel channel,
                         const QByteArray *formBody, qint64 maxBytes, int timeoutMs);

    QNetworkAccessManager m_nam;
    NoOpCookieJar *m_cookieJar;
    QNetworkDiskCache *m_cache;      // owned by m_nam; null when no tileCacheDir
    QByteArray m_userAgent;
    NetworkPolicy m_policy;
    QHash<QNetworkReply *, int> m_activeReplies;   // reply -> channel
    int m_requestCount;
    NetworkPolicy::Verdict m_lastVerdict;
};

#endif // SAILTOILET_NETWORKACCESS_H
