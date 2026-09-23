#include "TileLoader.h"

#include <QNetworkReply>
#include <QUrl>

#include "../app/Logging.h"
#include "../geo/SlippyMath.h"
#include "../net/HttpRequestGuard.h"
#include "../net/NetworkAccess.h"
#include "../net/NetworkPolicy.h"
#include "TileProvider.h"

// Nothing in this file logs a z/x/y, a URL or a body: tile indices are
// coordinates. Counts, enum values and HTTP status codes only.
// Every request goes through NetworkAccess::get(), which attaches
// HttpRequestGuard with the 256 KiB / 15 s caps and the image/png,
// status-200 and no-redirect rules. This file constructs no QNetworkRequest
// and never reads a reply that the guard did not pass.

TileLoader::TileLoader(NetworkAccess *net, QObject *parent)
    : QObject(parent)
    , m_net(net)
    , m_flicking(false)
    , m_lastFailureClass(NoFailure)
    , m_outageUntilMs(0)
    , m_outageSeconds(0)
    , m_lastOutagePauseEndMs(-1)
    , m_recoveryArmed(false)
    // "Never asked" is not "the link is up", so the first network-served
    // tile of a session is a transition and emits once.
    , m_hostContact(ContactUnknown)
    , m_testClockOffsetMs(0)
{
    m_clock.start();

    m_releaseTimer.setSingleShot(true);
    m_releaseTimer.setInterval(kFlickReleaseMs);
    connect(&m_releaseTimer, &QTimer::timeout, this, &TileLoader::flushPending);

    if (m_net) {
        connect(m_net, &NetworkAccess::networkAllowedChanged,
                this, &TileLoader::onNetworkAllowedChanged);
    }
}

QString TileLoader::keyFor(int z, int x, int y)
{
    return QString::number(z) + QLatin1Char('/')
         + QString::number(x) + QLatin1Char('/')
         + QString::number(y);
}

bool TileLoader::tilesPaused() const
{
    return outageActive();
}

qint64 TileLoader::nowMs() const
{
    // m_testClockOffsetMs is 0 in production; only advanceTestClockMs()
    // changes it.
    return m_clock.elapsed() + m_testClockOffsetMs;
}

bool TileLoader::outageActive() const
{
    return m_outageUntilMs > 0 && nowMs() < m_outageUntilMs;
}

void TileLoader::noteCompletion(QNetworkReply *reply)
{
    // The derivation half: all three inputs come off the reply here.
    const bool fromCache =
        reply && reply->attribute(QNetworkRequest::SourceIsFromCacheAttribute).toBool();
    const HttpRequestGuard::Outcome outcome = HttpRequestGuard::outcomeFor(reply);
    const HttpRequestGuard::HostReach reach = HttpRequestGuard::hostReachFor(reply);
    noteCompletion(fromCache, int(outcome), int(reach));
}

void TileLoader::noteCompletion(bool fromCache, int outcome, int hostReach)
{
    // The decision half, split out so noteTileCompletionForTest() reaches
    // the same decision (tests cannot manufacture an Ok reply from the
    // pinned host).
    //
    // `outcome == Ok` alone is not evidence of contact: a QNetworkDiskCache
    // hit also completes Ok, hence the !fromCache conjunct.
    //
    // The two branches are mutually exclusive (Ok implies NoError, which is
    // never ReachNotSent); they are one if/else so they cannot overlap.
    if (!fromCache && outcome == int(HttpRequestGuard::Ok)) {
        const bool transition = (m_hostContact != ContactMade);
        m_hostContact = ContactMade;
        if (transition) {
            // Bounded by state, not time: at most one emission per
            // ContactLost -> ContactMade cycle, so a recovery burst emits
            // once and needs no debounce timer.
            emit tileHostAnswered();
        }
    } else if (hostReach == int(HttpRequestGuard::ReachNotSent)) {
            // A proven local failure: the request never left the device.
            // Arms the next recovery and emits nothing.
        m_hostContact = ContactLost;
    }
}

// The only place m_releaseTimer is started. Takes the shorter of what is
// already pending and `ms`, so a waiting entry is never pushed out by a
// later arming.
void TileLoader::armRelease(int ms)
{
    if (!m_releaseTimer.isActive() || m_releaseTimer.remainingTime() > ms) {
        m_releaseTimer.start(ms);
    }
}

// Bounded insert. The bound is enforced by evicting the oldest entry and
// answering its waiter, never by dropping it silently, which would leave a
// QQuickImageResponse stuck in Image.Loading.
//
// The answer is finish(key, QByteArray(), false, NoFailure), the same local
// answer the foreground gate uses: no FailureClass, nothing shown except one
// tile falling back to its blurry z-1 parent until MapTileGrid retries it.
// No request leaves the device for it.
//
// Eviction is oldest-first and release newest-first: an entry the user has
// moved past is displaced by the newer traffic. No age sweep, no timer.
void TileLoader::queuePending(const QString &key, const Tile &t)
{
    if (!m_pending.contains(key) && m_pending.size() >= int(kMaxPendingTiles)) {
        QString oldestKey;
        qint64 oldestMs = 0;
        bool haveOldest = false;
        for (QHash<QString, Tile>::const_iterator it = m_pending.constBegin();
             it != m_pending.constEnd(); ++it) {
            if (!haveOldest || it.value().queuedAtMs < oldestMs) {
                haveOldest = true;
                oldestMs = it.value().queuedAtMs;
                oldestKey = it.key();
            }
        }
        if (haveOldest) {
            m_pending.remove(oldestKey);
            // Answered, not dropped: the EVICTED exit documented at
            // cancelAll().
            finish(oldestKey, QByteArray(), false, NoFailure);
        }
    }
    m_pending.insert(key, t);
}

void TileLoader::noteTileCompletionForTest(bool fromCache, int outcome, int hostReach)
{
    // Forwards to the same decision the production path takes.
    noteCompletion(fromCache, outcome, hostReach);
}

void TileLoader::advanceTestClockMs(qint64 ms)
{
    // Forward only: nowMs() is monotonic, and queue ordering depends on
    // queuedAtMs never moving backwards.
    if (ms < 0) return;
    m_testClockOffsetMs += ms;
}

void TileLoader::setLastFailureClass(FailureClass cls)
{
    if (m_lastFailureClass == cls) return;
    m_lastFailureClass = cls;
    emit lastFailureClassChanged();
}

int TileLoader::nextOutageSeconds(int previousSeconds)
{
    if (previousSeconds <= 0) return kOutageFirstSeconds;
    return qMin<int>(kOutageMaxSeconds, previousSeconds * 2);
}

bool TileLoader::isOutageStatus(int httpStatus)
{
    return httpStatus == 403 || httpStatus == 429
        || (httpStatus >= 500 && httpStatus <= 599);
}

int TileLoader::retryAfterSeconds(const QByteArray &rawHeaderValue)
{
    // Same shape as OverpassClient::retryAfterSeconds(const QByteArray &).
    //
    // The header has two legal forms: a delta in seconds, and an HTTP-date.
    // toInt() rejects the date form, which is then treated as absent rather
    // than guessed at; a clock-skewed device would compute a nonsense delay
    // from it.
    if (rawHeaderValue.isEmpty()) {
        return 0;
    }
    bool ok = false;
    const int seconds = rawHeaderValue.trimmed().toInt(&ok);
    if (!ok || seconds < 0) {
        return 0;
    }
    return qMin<int>(seconds, int(kRetryAfterMaxSeconds));
}

void TileLoader::enterOutage(int reason, int httpStatus, int retryAfterSec)
{
    // The tile host may block or throttle without notice. A block is
    // answered by going quiet, not by retrying: 60 s the first time,
    // doubling up to 300 s while it persists.
    const qint64 now = nowMs();

    // A ladder that has been quiet for more than kOutageDecaySeconds
    // restarts at kOutageFirstSeconds. The quiet period is measured from
    // the end of the previous pause, never from its entry: time inside a
    // pause is time the app was forbidden to ask, not evidence that the
    // host is healthy. A second entry while a pause is still active gives a
    // negative difference, so the ladder doubles rather than decays.
    //
    // The sentinel is -1 and the test ">= 0" (see the member declaration).
    // The comparison is strictly ">": a quiet period of exactly
    // kOutageDecaySeconds keeps the ladder.
    if (m_lastOutagePauseEndMs >= 0
        && now - m_lastOutagePauseEndMs > qint64(kOutageDecaySeconds) * 1000) {
        m_outageSeconds = 0;
    }

    // The ladder is what we choose; Retry-After is what the host demands;
    // the app obeys the longer of the two. onMinuteTick() gates on
    // !outageActive(), so honouring the header also holds the recovery.
    m_outageSeconds = nextOutageSeconds(m_outageSeconds);
    // Named retryAfterSec, not retryAfterSeconds, which would hide the
    // static parse helper.
    const int served = (retryAfterSec < 0)
                           ? 0
                           : qMin<int>(retryAfterSec, int(kRetryAfterMaxSeconds));
    // A pause already in force is extended, never shortened: the outer
    // qMax keeps the later end. Once a pause has expired m_outageUntilMs is
    // in the past, so the qMax simply picks the new value. The success
    // branch of the reply lambda resets m_outageUntilMs to 0.
    m_outageUntilMs = qMax(m_outageUntilMs, now + qint64(qMax(m_outageSeconds, served)) * 1000);
    // The only writer of m_lastOutagePauseEndMs, and it must stay after the
    // line above: the decay is measured from the pause end this entry just
    // established. A success does not clear it (it zeroes the ladder, so
    // the decay is a no-op anyway).
    m_lastOutagePauseEndMs = m_outageUntilMs;

    // The only place m_recoveryArmed is set.
    m_recoveryArmed = true;

    m_releaseTimer.stop();

    // Cancel everything queued or in flight: during the pause the app must
    // issue nothing at all, whatever the viewport does.
    const QHash<QString, Tile> pending = m_pending;
    m_pending.clear();
    for (QHash<QString, Tile>::const_iterator it = pending.constBegin();
         it != pending.constEnd(); ++it) {
        finish(it.key(), QByteArray(), false, Blocked);
    }

    const QList<QString> keys = m_inFlight.keys();
    for (int i = 0; i < keys.size(); ++i) {
        abortInFlight(keys.at(i), m_inFlight.value(keys.at(i)));
        finish(keys.at(i), QByteArray(), false, Blocked);
    }

    setLastFailureClass(Blocked);

    // The first argument is the ladder (m_outageSeconds), not the effective
    // pause, so the log shows the ladder climbing. Whole seconds, an enum
    // value and an HTTP status code only: no URL, host, reason phrase or
    // tile index.
    qCWarning(lcMap,
              "tile outage: pausing tile requests for %d s (reason=%d status=%d)",
              m_outageSeconds, reason, httpStatus);
}

void TileLoader::onMinuteTick()
{
    // The pause has ended: re-approach the host once. Driven by name from
    // AppGraph on the ClockService minute tick (no extra timer); the tick is
    // stopped while the app is not active, which scopes this to the
    // foreground.
    if (!m_recoveryArmed || outageActive()) return;
    // Defence in depth: the gate and the tick are set together, network
    // first. The recovery stays armed when it does not act, so a pause that
    // ended while the app was backgrounded is not silently spent.
    if (!m_net || !m_net->networkAllowed()) return;

    // Disarm before clearing and emitting, so two ticks cannot both act.
    m_recoveryArmed = false;

    // A pause ending is a new chance for every tile of the current
    // viewport, not only the keys the outage blocked.
    m_failedThisViewport.clear();

    // Logs nothing: a tick is not a fault. The outcome is visible as the
    // "tiles unavailable" label clearing or a new outage line.
    emit networkResumed();
}

void TileLoader::onNetworkAllowedChanged()
{
    if (!m_net || !m_net->networkAllowed()) return;
    flushPending();
    emit networkResumed();
}

void TileLoader::setFlicking(bool flicking)
{
    if (m_flicking == flicking) return;
    m_flicking = flicking;
    if (m_flicking) {
        m_releaseTimer.stop();
    } else {
        armRelease(int(kFlickReleaseMs)); // released kFlickReleaseMs after motion stops
    }
}

void TileLoader::resetViewportFailures()
{
    m_failedThisViewport.clear();
}

// Drains the queue newest-first: the last addresses queued are the ones
// under the user's thumb when a flick stopped.
//
// Snapshot and clear before draining: requestFetch() can re-insert into
// m_pending, so draining the live container would loop forever. Whatever
// requestFetch() cannot place goes back through queuePending(), so the
// bound still holds.
void TileLoader::flushPending()
{
    if (m_flicking) return;
    if (m_pending.isEmpty()) return;

    // Snapshot, ordered newest-first, then clear (see above).
    QVector<QString> order;
    order.reserve(m_pending.size());
    for (QHash<QString, Tile>::const_iterator it = m_pending.constBegin();
         it != m_pending.constEnd(); ++it) {
        order.append(it.key());
    }
    const QHash<QString, Tile> pending = m_pending;
    m_pending.clear();
    // Insertion sort on queuedAtMs, descending. The set is bounded by
    // kMaxPendingTiles, so this stays cheap.
    for (int i = 1; i < order.size(); ++i) {
        const QString key = order.at(i);
        const qint64 stamp = pending.value(key).queuedAtMs;
        int j = i - 1;
        while (j >= 0 && pending.value(order.at(j)).queuedAtMs < stamp) {
            order[j + 1] = order.at(j);
            --j;
        }
        order[j + 1] = key;
    }

    for (int i = 0; i < order.size(); ++i) {
        const Tile t = pending.value(order.at(i));
        requestFetch(order.at(i), t.z, t.x, t.y);
    }
}

void TileLoader::finish(const QString &key, const QByteArray &data, bool ok, FailureClass cls)
{
    emit fetched(key, data, ok, int(cls));
}

void TileLoader::requestFetch(QString key, int z, int x, int y)
{
    // Defence in depth: the provider has already validated these, but this
    // is the function that turns them into a URL.
    const int span = SlippyMath::tilesAcross(z);
    if (z < TileProvider::kZoomMin || z > TileProvider::kZoomMax ||
        x < 0 || y < 0 || x >= span || y >= span) {
        finish(key, QByteArray(), false, BadResponse);
        return;
    }

    if (m_inFlight.contains(key)) {
        return; // dedup: the in-flight request broadcasts fetched() to us too
    }

    if (outageActive()) {
        // Viewport changes during the pause issue nothing. This check sits
        // above every guard with a side effect, so a burst of requestFetch()
        // calls in one frame cannot double the ladder repeatedly. Keep it
        // first after the dedup.
        finish(key, QByteArray(), false, Blocked);
        return;
    }

    if (m_failedThisViewport.contains(key)) {
        // Not retried more than once per viewport. Answered from the
        // per-viewport memory and not queued, so no later drain spends a
        // request on it.
        finish(key, QByteArray(), false, m_lastFailureClass);
        return;
    }

    Tile t;
    t.z = z; t.x = x; t.y = y;
    // Monotonic clock, never wall time: release and eviction order both
    // depend on this stamp, and a device clock step would reorder them.
    t.queuedAtMs = nowMs();

    if (m_flicking) {
        // Queued, not issued, until motion stops.
        queuePending(key, t);
        armRelease(int(kFlickReleaseMs));
        return;
    }

    if (!m_net || !m_net->networkAllowed()) {
        // Foreground gate closed. Answer now rather than queue: a waiter
        // that is never answered is a response that never finishes. The
        // tile lands in Image.Error and is re-requested on networkResumed().
        finish(key, QByteArray(), false, NoFailure);
        return;
    }

    if (m_inFlight.size() >= kMaxInFlight) {
        // Local half of the 2-request cap. Queue rather than fail: failing
        // on saturation would blank whole grid areas after a zoom.
        queuePending(key, t);
        armRelease(int(kFlickReleaseMs));
        return;
    }

    issue(key, t);
}

void TileLoader::issue(const QString &key, const Tile &t)
{
    const QUrl url(QString::fromLatin1(TileProvider::kTileUrlTemplate)
                       .arg(t.z).arg(t.x).arg(t.y));

    QNetworkReply *reply = m_net->get(url, NetworkPolicy::TileChannel,
                                      TileProvider::kTileMaxBytes,
                                      TileProvider::kTileTimeoutMs);
    if (!reply) {
        // Transient refusal (NetworkPolicy's own cap). Queue and retry,
        // bounded, with an explicit interval.
        queuePending(key, t);
        armRelease(int(kFlickReleaseMs));
        qCDebug(lcMap, "tile request deferred (pending=%d inFlight=%d)",
                int(m_pending.size()), int(m_inFlight.size()));
        return;
    }

    m_inFlight.insert(key, reply);

    connect(reply, &QNetworkReply::finished, this, [this, key, reply]() {
        m_inFlight.remove(key);
        reply->deleteLater();

        const int status =
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const HttpRequestGuard::Outcome outcome = HttpRequestGuard::outcomeFor(reply);

        // Placement matters: after the outcome is read and before the first
        // branch, so every path through this lambda records the completion
        // exactly once (including 403/429/5xx and every failure class).
        noteCompletion(reply);

        if (outcome == HttpRequestGuard::Ok) {
            // The ladder (m_outageSeconds) is not reset here: a success, or
            // a disk-cache hit, says nothing about whether the host has
            // stopped refusing. The ladder decays only through
            // enterOutage()'s quiet period.
            m_outageUntilMs = 0;
            // The host answered, so there is no pause end left to act on.
            m_recoveryArmed = false;
            setLastFailureClass(NoFailure);
            // The body lives in the guard, which drained and counted it as
            // it arrived; the reply's own buffer is empty.
            finish(key, HttpRequestGuard::bodyFor(reply), true, NoFailure);
            flushPending();
            return;
        }

        // A tile outage is a policy signal, not an error to retry through.
        if (isOutageStatus(status)) {
            m_failedThisViewport.insert(key);
            finish(key, QByteArray(), false, Blocked);
            // Obey a served Retry-After if it is longer than our ladder.
            // The header value is never logged, only the ladder is.
            enterOutage(OutageHostRefused, status,
                        retryAfterSeconds(reply->rawHeader("Retry-After")));
            return;
        }

        FailureClass cls = BadResponse;
        switch (outcome) {
        case HttpRequestGuard::TimedOut:
            cls = Timeout;
            break;
        case HttpRequestGuard::TlsFailed:
            cls = Tls;
            break;
        case HttpRequestGuard::Aborted:
            cls = NoFailure; // our own cancellation; not a diagnosis
            break;
        case HttpRequestGuard::TransportError:
            // Maps the error to a user-facing FailureClass only. Whether the
            // host was reached is decided once, in the guard (HostReach), not
            // here. TLS failures never get here: the guard classifies them as
            // TlsFailed, handled above.
            switch (reply->error()) {
            case QNetworkReply::HostNotFoundError:
                cls = Dns;
                break;
            case QNetworkReply::TimeoutError:
                cls = Timeout;
                break;
            case QNetworkReply::ConnectionRefusedError:
            case QNetworkReply::NetworkSessionFailedError:
            case QNetworkReply::TemporaryNetworkFailureError:
            case QNetworkReply::UnknownNetworkError:
            case QNetworkReply::ProxyConnectionRefusedError:
                cls = NoRoute;
                break;
            default:
                cls = BadResponse;
                break;
            }
            break;
        default: // TooLarge, BadStatus, BadContentType, Redirected, Pending
            cls = BadResponse;
            break;
        }

        if (cls != NoFailure) {
            m_failedThisViewport.insert(key);
            setLastFailureClass(cls);
        }
        // Status code and enum only, never errorString().
        qCDebug(lcMap, "tile failed: outcome=%d status=%d class=%d",
                int(outcome), status, int(cls));
        finish(key, QByteArray(), false, cls);
        flushPending();
    });
}

void TileLoader::cancel(QString key)
{
    m_pending.remove(key);
}

// The abort ordering, in one place. cancelAll() and enterOutage() end a
// reply without the reply lambda running; the order is:
//
//   1. disconnect(this): drops our receivers, including the reply lambda,
//      so it cannot run against a closed device or finish() a key the
//      caller is about to finish() itself.
//   2. abortReply(): the guard (a child of the reply) classifies the reply
//      before the close, latching HostReach while reply->error() is still
//      the underlying error rather than OperationCanceledError.
//   3. noteCompletion(): after (2) so it reads the latched values, before
//      (4) so the reply is still alive. An aborted request was already on
//      the wire, so it counts.
//   4. deleteLater().
//
// No double counting: here the disconnect precedes the abort, so the
// lambda cannot also run; on NetworkAccess::abortAll()'s path there is no
// disconnect, and the lambda runs and counts.
void TileLoader::abortInFlight(const QString &key, QNetworkReply *reply)
{
    m_inFlight.remove(key);
    if (!reply) {
        return;
    }
    reply->disconnect(this);
    HttpRequestGuard::abortReply(reply);
    noteCompletion(reply);
    reply->deleteLater();
}

// Every waiter is answered, queued or in flight. An unanswered
// QQuickImageResponse would leave the Image in Image.Loading, where
// MapTileGrid.qml's Image.Error-driven recovery never fires. The full exit
// set, and why cancel(key) does not finish(), is documented in the header.
void TileLoader::cancelAll()
{
    // No queued release may outlive a cancelled page.
    m_releaseTimer.stop();

    // Snapshot before clearing: finish() emits fetched(), and a receiver may
    // re-enter this object.
    const QHash<QString, Tile> pending = m_pending;
    m_pending.clear();
    for (QHash<QString, Tile>::const_iterator it = pending.constBegin();
         it != pending.constEnd(); ++it) {
        // The same local answer the foreground gate uses: no FailureClass,
        // nothing shown. Exactly once per queued key.
        finish(it.key(), QByteArray(), false, NoFailure);
    }

    const QList<QString> keys = m_inFlight.keys();
    for (int i = 0; i < keys.size(); ++i) {
        abortInFlight(keys.at(i), m_inFlight.value(keys.at(i)));
        // Answer every waiter so no QQuickImageResponse is left hanging.
        finish(keys.at(i), QByteArray(), false, NoFailure);
    }
}
