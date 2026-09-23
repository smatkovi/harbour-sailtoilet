#include "HttpRequestGuard.h"
#include "../app/Logging.h"

#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QVariant>

namespace {

const int kReadBufferHeadroom = 64 * 1024;

// Strips parameters: "image/png; foo=bar" -> "image/png", lowercased.
QString mediaType(const QString &contentType)
{
    const int semi = contentType.indexOf(QLatin1Char(';'));
    const QString base = (semi >= 0) ? contentType.left(semi) : contentType;
    return base.trimmed().toLower();
}

// The one place the HostReach split is taken. ReachNotSent is a closed list
// of five errors that prove the request never reached the origin host;
// everything else is ReachAssumed.
HttpRequestGuard::HostReach hostReachForError(QNetworkReply::NetworkError err)
{
    switch (err) {
    case QNetworkReply::HostNotFoundError:
        // Name resolution never produced an address, so no packet carried
        // the GET.
        return HttpRequestGuard::ReachNotSent;
    case QNetworkReply::UnknownNetworkError:
        // Qt's "there is no usable network", e.g. airplane mode.
        return HttpRequestGuard::ReachNotSent;
    case QNetworkReply::NetworkSessionFailedError:
        // The bearer session could not be brought up. Nothing left the
        // device.
        return HttpRequestGuard::ReachNotSent;
    case QNetworkReply::ProxyNotFoundError:
        // The configured proxy was not resolvable, so the origin host
        // received nothing.
        return HttpRequestGuard::ReachNotSent;
    case QNetworkReply::ProxyConnectionRefusedError:
        // A peer (the proxy) was reached, but the origin host received
        // nothing, and the origin is what this classification is about.
        return HttpRequestGuard::ReachNotSent;
    default:
        // Everything else, including an unknown value, counts as reached:
        // when in doubt, assume the request left. That covers the other
        // proxy errors too, since a proxy that closed, timed out or asked
        // for authentication may already have forwarded the request.
        return HttpRequestGuard::ReachAssumed;
    }
}

} // namespace

HttpRequestGuard::HttpRequestGuard(QNetworkReply *reply, NetworkPolicy::Channel channel,
                                   qint64 maxBytes, int timeoutMs)
    : QObject(reply)
    , m_reply(reply)
    , m_channel(channel)
    , m_maxBytes(maxBytes)
    , m_bytesReceived(0)
    , m_deadline(new QTimer(this))
    , m_outcome(Pending)
    , m_hostReach(ReachPending)
{
    // Bound what Qt buffers between a chunk arriving and drain() emptying it.
    m_reply->setReadBufferSize(m_maxBytes + kReadBufferHeadroom);

    // These connections are the guard. String-based connects fail silently
    // at runtime, so each is asserted and logged (Q_ASSERT is compiled out
    // in release builds).
    {
        const bool c = connect(m_reply, SIGNAL(metaDataChanged()), this, SLOT(onMetaDataChanged()));
        Q_ASSERT(c);
        if (!c) qCWarning(lcNet, "HttpRequestGuard: metaDataChanged -> onMetaDataChanged connect failed");
    }
    {
        const bool c = connect(m_reply, SIGNAL(readyRead()), this, SLOT(onReadyRead()));
        Q_ASSERT(c);
        if (!c) qCWarning(lcNet, "HttpRequestGuard: readyRead -> onReadyRead connect failed");
    }
    {
        const bool c = connect(m_reply, SIGNAL(finished()), this, SLOT(onFinished()));
        Q_ASSERT(c);
        if (!c) qCWarning(lcNet, "HttpRequestGuard: finished -> onFinished connect failed");
    }
    {
        const bool c = connect(m_reply, SIGNAL(sslErrors(QList<QSslError>)), this, SLOT(onSslErrors()));
        Q_ASSERT(c);
        if (!c) qCWarning(lcNet, "HttpRequestGuard: sslErrors -> onSslErrors connect failed");
    }

    // One single-shot total deadline; nothing restarts it.
    m_deadline->setSingleShot(true);
    {
        const bool c = connect(m_deadline, SIGNAL(timeout()), this, SLOT(onDeadline()));
        Q_ASSERT(c);
        if (!c) qCWarning(lcNet, "HttpRequestGuard: timeout -> onDeadline connect failed");
    }
    m_deadline->start(timeoutMs);
}

HttpRequestGuard *HttpRequestGuard::attach(QNetworkReply *reply, NetworkPolicy::Channel channel,
                                           qint64 maxBytes, int timeoutMs)
{
    if (!reply) {
        return nullptr;
    }
    HttpRequestGuard *existing =
            reply->findChild<HttpRequestGuard *>(QString(), Qt::FindDirectChildrenOnly);
    if (existing) {
        return existing;   // never attach twice
    }
    return new HttpRequestGuard(reply, channel, maxBytes, timeoutMs);
}

HttpRequestGuard::Outcome HttpRequestGuard::outcomeFor(QNetworkReply *reply)
{
    if (!reply) {
        return Pending;
    }
    HttpRequestGuard *guard = reply->findChild<HttpRequestGuard *>(QString(), Qt::FindDirectChildrenOnly);
    return guard ? guard->outcome() : Pending;
}

HttpRequestGuard::HostReach HttpRequestGuard::hostReachFor(QNetworkReply *reply)
{
    // Same "unknown" cases as outcomeFor(): null reply, no guard, or not yet
    // latched all answer ReachPending, never ReachNotSent.
    if (!reply) {
        return ReachPending;
    }
    HttpRequestGuard *guard = reply->findChild<HttpRequestGuard *>(QString(), Qt::FindDirectChildrenOnly);
    return guard ? guard->hostReach() : ReachPending;
}

QByteArray HttpRequestGuard::bodyFor(QNetworkReply *reply)
{
    if (!reply) {
        return QByteArray();
    }
    HttpRequestGuard *guard =
            reply->findChild<HttpRequestGuard *>(QString(), Qt::FindDirectChildrenOnly);
    if (!guard) {
        // Unguarded reply (only in tests that build a bare reply).
        return reply->readAll();
    }
    return guard->body();
}

void HttpRequestGuard::abortReply(QNetworkReply *reply, Outcome outcome)
{
    if (!reply) {
        return;
    }
    HttpRequestGuard *guard =
            reply->findChild<HttpRequestGuard *>(QString(), Qt::FindDirectChildrenOnly);
    if (guard) {
        // abortWith() sets m_outcome before abort(); idempotent, so an
        // already-classified reply keeps its classification.
        guard->abortWith(outcome);
        return;
    }
    // No guard (a bare test reply): nothing listens for the synchronous
    // finished(), so a plain abort is correct.
    if (reply->isRunning()) {
        reply->abort();
    }
}

void HttpRequestGuard::abortWith(Outcome outcome)
{
    if (m_outcome != Pending) {
        return;
    }
    m_outcome = outcome;
    // Must be read before abort() below, which overwrites error() with
    // OperationCanceledError. A null reply cannot be proven unsent.
    m_hostReach = m_reply ? hostReachForError(m_reply->error()) : ReachAssumed;
    m_deadline->stop();
    // Enum and byte count only: no URL, body or header value.
    qCWarning(lcNet, "HttpRequestGuard: aborting reply, outcome=%d, bytes=%lld",
              static_cast<int>(outcome), static_cast<long long>(m_bytesReceived));
    if (m_reply && m_reply->isRunning()) {
        m_reply->abort();
    }
    emit aborted(outcome);
}

void HttpRequestGuard::onMetaDataChanged()
{
    if (m_outcome != Pending || !m_reply) {
        return;
    }
    // A declared Content-Length over the cap is refused before any body is
    // read. An absent or lying header is caught by drain() instead.
    const QVariant lengthVar = m_reply->header(QNetworkRequest::ContentLengthHeader);
    if (lengthVar.isValid()) {
        bool ok = false;
        const qint64 declared = lengthVar.toLongLong(&ok);
        if (ok && declared > m_maxBytes) {
            abortWith(TooLarge);
        }
    }
}

void HttpRequestGuard::drain()
{
    if (!m_reply || !m_reply->isOpen()) {
        // abort() closes the device and then emits finished() synchronously,
        // so onFinished() can arrive here with a closed reply; it has nothing
        // left to deliver. A normally finished reply is still open.
        return;
    }
    // The guard owns the body: every readyRead is drained into m_body, so
    // m_bytesReceived is a running total of delivered (post-inflation) bytes
    // and the reply's own buffer never fills up and stalls the socket.
    const QByteArray chunk = m_reply->readAll();
    if (chunk.isEmpty()) {
        return;
    }
    m_bytesReceived += chunk.size();

    if (m_bytesReceived > m_maxBytes) {
        // Over the cap: discard the body (no partial oversize response is
        // ever visible) and abort at once.
        m_body.clear();
        m_body.squeeze();
        abortWith(TooLarge);
        return;
    }
    m_body.append(chunk);
}

void HttpRequestGuard::onReadyRead()
{
    if (m_outcome != Pending || !m_reply) {
        return;
    }
    drain();
}

void HttpRequestGuard::onDeadline()
{
    abortWith(TimedOut);
}

void HttpRequestGuard::onSslErrors()
{
    // NetworkAccess also aborts on this signal with TlsFailed; abortWith() is
    // idempotent, so both agree on the outcome whichever runs first.
    abortWith(TlsFailed);
}

bool HttpRequestGuard::contentTypeAcceptable() const
{
    const QString raw = m_reply->header(QNetworkRequest::ContentTypeHeader).toString();
    const QString type = mediaType(raw);
    switch (m_channel) {
    case NetworkPolicy::OverpassChannel:
        // "application/json" and "application/json; charset=utf-8".
        return type == QLatin1String("application/json");
    case NetworkPolicy::TileChannel:
        return type == QLatin1String("image/png");
    }
    return false;
}

void HttpRequestGuard::onFinished()
{
    m_deadline->stop();
    if (m_outcome == Pending) {
        // Anything that arrived without a further readyRead (a short body can
        // be delivered together with finished()) is counted and capped like
        // the rest. drain() may itself classify us as TooLarge.
        drain();
    }
    if (m_outcome == Pending) {
        // Both outcome and reach are set here only if abortWith() has not
        // already latched them; the reach recorded before an abort must not
        // be overwritten with OperationCanceledError.
        m_outcome = classifyFinished();
        m_hostReach = m_reply ? hostReachForError(m_reply->error()) : ReachAssumed;
    }
    if (m_outcome != Ok) {
        // Only an Ok reply has a body a consumer may look at; everything else
        // (TooLarge, BadContentType captive portal, BadStatus, ...) drops it.
        m_body.clear();
        m_body.squeeze();
    }
}

HttpRequestGuard::Outcome HttpRequestGuard::classifyFinished()
{
    if (!m_reply) {
        return TransportError;
    }
    const QNetworkReply::NetworkError err = m_reply->error();

    // HTTP status first: Qt reports a delivered 429 or 503 as a content
    // error, and OverpassClient must be able to tell rate limiting from a
    // broken socket. A status code means the server answered.
    const QVariant statusVar = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    const int status = statusVar.isValid() ? statusVar.toInt() : 0;
    if (status > 0) {
        if (status >= 300 && status < 400) {
            return Redirected;   // never followed
        }
        if (status != 200) {
            return BadStatus;
        }
        // status == 200 falls through to the error/content-type checks below.
    }

    if (err != QNetworkReply::NoError) {
        switch (err) {
        case QNetworkReply::OperationCanceledError:
            // Someone else aborted us: the foreground gate, or
            // OverpassClient::cancel().
            return Aborted;
        case QNetworkReply::SslHandshakeFailedError:
            return TlsFailed;
        default:
            return TransportError;
        }
    }
    if (status != 200) {
        // No status attribute at all and no error: not a usable HTTP reply.
        return BadStatus;
    }
    if (!contentTypeAcceptable()) {
        return BadContentType;
    }
    if (m_bytesReceived > m_maxBytes) {
        // Normally unreachable (drain() aborts as soon as the total crosses
        // the cap); kept as a cheap backstop.
        return TooLarge;
    }
    return Ok;
}
