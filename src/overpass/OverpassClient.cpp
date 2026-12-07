#include "OverpassClient.h"
#include "OverpassQuery.h"

#include "../app/Logging.h"
#include "../app/TextSanitizer.h"
#include "../net/Endpoints.h"
#include "../net/HttpRequestGuard.h"
#include "../net/NetworkAccess.h"

#include <QDateTime>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QVariant>

namespace {

const int kDebugTextMaxLen  = 120;

OverpassClient::ErrorClass classifyStatus(int status)
{
    if (status == 429) return OverpassClient::RateLimited;
    if (status == 504) return OverpassClient::GatewayTimeout;
    if (status >= 500 && status < 600) return OverpassClient::ServerError;
    return OverpassClient::BadResponse;
}

OverpassClient::ErrorClass classifyTransport(QNetworkReply::NetworkError err)
{
    switch (err) {
    case QNetworkReply::HostNotFoundError:
    case QNetworkReply::ProxyNotFoundError:
        return OverpassClient::Dns;
    case QNetworkReply::SslHandshakeFailedError:
        return OverpassClient::Tls;
    case QNetworkReply::TimeoutError:
    case QNetworkReply::ProxyTimeoutError:
        return OverpassClient::Timeout;
    case QNetworkReply::OperationCanceledError:
        return OverpassClient::Cancelled;
    case QNetworkReply::ConnectionRefusedError:
    case QNetworkReply::RemoteHostClosedError:
    case QNetworkReply::ProxyConnectionRefusedError:
    case QNetworkReply::ProxyConnectionClosedError:
    case QNetworkReply::NetworkSessionFailedError:
    case QNetworkReply::TemporaryNetworkFailureError:
    case QNetworkReply::UnknownNetworkError:
    case QNetworkReply::UnknownProxyError:
    case QNetworkReply::ProxyAuthenticationRequiredError:
        return OverpassClient::NoRoute;
    default:
        return OverpassClient::BadResponse;
    }
}

} // namespace

OverpassClient::OverpassClient(NetworkAccess *net, QObject *parent)
    : QObject(parent)
    , m_net(net)
    , m_suppressFailure(false)
    , m_lastRefusal(NetworkPolicy::Admitted)
    , m_endpointIndex(0)
{
}

void OverpassClient::setEndpointIndex(int index)
{
    if (index < 0 || index >= Endpoints::kOverpassCount) {
        qCWarning(lcNet, "OverpassClient: ignoring unknown endpoint index");
        return;
    }
    m_endpointIndex = index;
}

bool OverpassClient::busy() const
{
    return !m_reply.isNull();
}

bool OverpassClient::request(const QueryKey &key, const BBox &box)
{
    if (busy() && key == m_currentKey) {
        return true;   // same key already in flight: no-op
    }

    const QByteArray body = OverpassQuery::formBody(box);
    if (body.isEmpty()) {
        // An invalid box never becomes a request.
        qCWarning(lcNet, "OverpassClient: refusing request for an invalid bbox");
        return false;
    }
    if (!m_net) {
        return false;
    }

    if (busy()) {
        // Different key: the old query is obsolete. Abort it silently; being
        // superseded is not a failure.
        cancel();
    }

    QNetworkReply *reply = m_net->post(QUrl(QString::fromLatin1(Endpoints::kOverpassUrls[m_endpointIndex])),
                                       NetworkPolicy::OverpassChannel, body,
                                       OverpassQuery::maxResponseBytes(),
                                       OverpassQuery::timeoutMs());
    if (!reply) {
        // Declined by NetworkPolicy before any QNetworkRequest existed.
        // Record the verdict so the caller can name the refusal; a
        // CircuitOpen countdown still comes from NetworkPolicy.
        m_lastRefusal = m_net->lastVerdict();
        return false;
    }

    m_reply = reply;
    m_currentKey = key;
    m_suppressFailure = false;
    // String-based connect, so checked: a silent miss would leave the client
    // permanently busy.
    {
        const bool c = connect(reply, SIGNAL(finished()), this, SLOT(onReplyFinished()));
        Q_ASSERT(c);
        if (!c) qCWarning(lcNet, "OverpassClient: finished -> onReplyFinished connect failed");
    }
    emit busyChanged();
    return true;
}

void OverpassClient::cancel()
{
    if (!busy()) {
        return;
    }
    QNetworkReply *reply = m_reply.data();
    m_suppressFailure = true;
    // Drop our finished() connection first: abort() delivers finished()
    // synchronously and the classifier must not run for a discarded reply.
    // m_reply is live here, so a failed disconnect is a genuine fault.
    {
        const bool c = disconnect(reply, SIGNAL(finished()), this, SLOT(onReplyFinished()));
        Q_ASSERT(c);
        if (!c) qCWarning(lcNet, "OverpassClient: finished -> onReplyFinished disconnect failed");
    }
    m_reply.clear();
    m_currentKey.clear();
    // The HttpRequestGuard that NetworkAccess attached is a second receiver
    // (a child of the reply). Only abortReply() sets its outcome before
    // abort() delivers finished() synchronously.
    if (reply->isRunning()) {
        HttpRequestGuard::abortReply(reply);
    }
    reply->deleteLater();
    m_suppressFailure = false;
    emit busyChanged();
}

int OverpassClient::retryAfterSeconds(const QByteArray &rawHeaderValue)
{
    // The header has two legal forms: a delta in seconds and an HTTP-date.
    // toInt() rejects the date form, which is treated as absent rather than
    // guessed at (a clock-skewed device would compute a nonsense delay).
    // Returns 0, never -1, for absent/unparseable/negative: "no served pause".
    if (rawHeaderValue.isEmpty()) {
        return 0;
    }
    bool ok = false;
    const int seconds = rawHeaderValue.trimmed().toInt(&ok);
    if (!ok || seconds < 0) {
        return 0;
    }
    // Unclamped on purpose: QueryPolicy::backoffSeconds is the single clamp
    // on this channel. toInt(&ok) already fails on a value too large for an
    // int, so an absurd header stays absent (0), not enormous.
    return seconds;
}

int OverpassClient::parseRetryAfter(QNetworkReply *reply) const
{
    // Forwarder only; the parse lives in the static above. The header name
    // must stay in this .cpp (see the header).
    return reply ? retryAfterSeconds(reply->rawHeader("Retry-After")) : 0;
}

void OverpassClient::onReplyFinished()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply) {
        return;
    }
    if (m_suppressFailure || reply != m_reply.data()) {
        reply->deleteLater();
        return;   // superseded or cancelled: silence is the contract
    }

    const QueryKey key = m_currentKey;
    const HttpRequestGuard::Outcome outcome = HttpRequestGuard::outcomeFor(reply);
    const QVariant statusVar = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    const int status = statusVar.isValid() ? statusVar.toInt() : 0;
    const int retryAfter = parseRetryAfter(reply);

    // The only place errorString() is touched: sanitised and truncated
    // first, and debug-level only (off by default).
    if (reply->error() != QNetworkReply::NoError) {
        const QString safe = TextSanitizer::clean(reply->errorString(), kDebugTextMaxLen);
        qCDebug(lcNet, "OverpassClient: transport error (%d): %s",
                static_cast<int>(reply->error()), qPrintable(safe));
    }

    QByteArray body;
    bool success = false;
    ErrorClass cls = BadResponse;

    switch (outcome) {
    case HttpRequestGuard::Ok:
        // The guard drained and counted the body as it arrived, so the bytes
        // are in the guard, not the reply.
        body = HttpRequestGuard::bodyFor(reply);
        if (qint64(body.size()) > OverpassQuery::maxResponseBytes()) {
            cls = BadResponse;   // belt and braces; the guard already caps it
        } else {
            success = true;
        }
        break;
    case HttpRequestGuard::TooLarge:
    case HttpRequestGuard::BadContentType:
    case HttpRequestGuard::Redirected:
        cls = BadResponse;
        break;
    case HttpRequestGuard::BadStatus:
        cls = classifyStatus(status);
        break;
    case HttpRequestGuard::TimedOut:
        cls = Timeout;
        break;
    case HttpRequestGuard::TlsFailed:
        cls = Tls;
        break;
    case HttpRequestGuard::Aborted:
        cls = Cancelled;
        break;
    case HttpRequestGuard::TransportError:
    case HttpRequestGuard::Pending:
    default:
        // No guard attached (should not happen: NetworkAccess attaches one
        // to every reply), or a plain transport failure.
        if (reply->error() != QNetworkReply::NoError) {
            cls = classifyTransport(reply->error());
        } else if (status != 200) {
            cls = classifyStatus(status);
        } else {
            cls = BadResponse;
        }
        break;
    }

    const qint64 fetchedAtUtc = QDateTime::currentMSecsSinceEpoch() / 1000;

    m_reply.clear();
    m_currentKey.clear();
    reply->deleteLater();
    emit busyChanged();

    if (success) {
        qCDebug(lcNet, "OverpassClient: response accepted, %d bytes", int(body.size()));
        qDiag("diag: response accepted bytes=%d", int(body.size()));
        emit succeeded(key, body, fetchedAtUtc);
    } else {
        // Class enum, HTTP status and an integer only; no server text.
        qCWarning(lcNet, "OverpassClient: request failed, class=%d status=%d retryAfter=%d",
                  static_cast<int>(cls), status, retryAfter);
        emit failed(key, cls, retryAfter);
    }
}
