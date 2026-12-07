#ifndef SAILTOILET_OVERPASSCLIENT_H
#define SAILTOILET_OVERPASSCLIENT_H

// OverpassClient: GUI thread. Owns at most one in-flight Overpass reply and
// turns its outcome into a small closed enum.
//
// The Overpass `remark` text, the HTTP reason phrase and errorString() are
// attacker-influenceable, so nothing but ErrorClass and an integer
// retryAfterSec leaves this object. SearchController maps ErrorClass to its
// own localised text; no server-supplied text reaches QML or a release log.
//
// Retry-After is parsed here but not clamped: retryAfterSeconds() reports
// what the host said, or 0 when the header is absent, unparseable, negative,
// too large for an int, or in HTTP-date form. The single clamp is applied at
// the point of use, in QueryPolicy::backoffSeconds.
//
// The response body is not parsed here; it is emitted as bytes and parsed by
// OverpassParser on the StorageWorker thread.

#include <QByteArray>
#include <QObject>
#include <QPointer>

#include "../geo/GeoTypes.h"
#include "../net/NetworkPolicy.h"

class NetworkAccess;
class QNetworkReply;

class OverpassClient : public QObject
{
    Q_OBJECT
public:
    enum ErrorClass {
        NoRoute,
        Dns,
        Tls,
        Timeout,
        RateLimited,      // 429
        GatewayTimeout,   // 504
        ServerError,      // other 5xx
        BadResponse,      // 3xx, wrong content type, too big, unparseable
        Cancelled = 8,
        // Refusals that happen before a QNetworkRequest exists, so that
        // SearchController can land in a named state. Values are stable.
        NotAllowed = 9,   // NetworkPolicy::GateClosed (foreground gate shut)
        Busy = 10,        // NetworkPolicy::ChannelBusy / TotalBusy
        Internal = 11,    // BadScheme / BadHost / ChannelMismatch / invalid box
        // A local storage fault while saving a good response. Never has a
        // retry countdown. Not emitted by this class; set by
        // SearchController::onIngestFailed.
        StorageError = 12
    };
    Q_ENUM(ErrorClass)

    explicit OverpassClient(NetworkAccess *net, QObject *parent = nullptr);

    // Same key while in flight: no-op, returns true (dedup rule 1).
    // Different key while in flight: the old reply is aborted first, without
    // a failed() for it.
    // Returns false when the box is invalid or NetworkAccess declined
    // (gate closed, cap, or circuit breaker; the caller shows the countdown
    // from NetworkPolicy, it is not an error class).
    bool request(const QueryKey &key, const BBox &box);

    // Which Endpoints::kOverpassUrls entry the next request() uses. Out of
    // range is ignored, so the URL is always one the build knows; a change
    // while a reply is in flight does not disturb it. Plain setter, not a
    // slot or Q_INVOKABLE: AppGraph drives it from AppSettings, QML cannot.
    void setEndpointIndex(int index);

    void cancel();          // aborts without emitting failed()
    bool busy() const;
    const QueryKey &currentKey() const { return m_currentKey; }

    // The NetworkPolicy verdict recorded the last time request() returned
    // false because NetworkAccess declined (read from
    // NetworkAccess::lastVerdict() at that moment). Admitted until the first
    // refusal. Deliberately a plain member, not a Q_PROPERTY, Q_INVOKABLE or
    // slot, so no verdict number is exposed to QML.
    NetworkPolicy::Verdict lastRefusal() const { return m_lastRefusal; }

    // The Retry-After delta the host served, in seconds. Absent, empty,
    // unparseable, negative or HTTP-date form -> 0 (never -1). Otherwise the
    // host's own figure, unclamped; QueryPolicy::backoffSeconds clamps it.
    //
    // Static and taking raw bytes, like TileLoader::retryAfterSeconds(), so
    // tests can reach it without a real reply. Not a slot or Q_INVOKABLE, so
    // QML cannot call it.
    static int retryAfterSeconds(const QByteArray &rawHeaderValue);

signals:
    void succeeded(const QueryKey &key, const QByteArray &body, qint64 fetchedAtUtc);
    void failed(const QueryKey &key, OverpassClient::ErrorClass cls, int retryAfterSec);
    void busyChanged();

private slots:
    void onReplyFinished();

private:
    // One-line forwarder over retryAfterSeconds(). Kept so the Retry-After
    // header-name literal stays in the .cpp: a security gate requires it to
    // appear only in OverpassClient.cpp and TileLoader.cpp.
    int  parseRetryAfter(QNetworkReply *reply) const;

    NetworkAccess *m_net;
    QPointer<QNetworkReply> m_reply;
    QueryKey m_currentKey;
    bool m_suppressFailure;   // set while we abort deliberately
    NetworkPolicy::Verdict m_lastRefusal;
    int m_endpointIndex;
};

#endif // SAILTOILET_OVERPASSCLIENT_H
