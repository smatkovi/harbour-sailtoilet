#ifndef SAILTOILET_TILELOADER_H
#define SAILTOILET_TILELOADER_H

// TileLoader: GUI thread. The only thing in the app that issues a tile
// network request.
//
// Ported from harbour-sailtide (src/map/TileLoader.{h,cpp}), MIT licensed,
// (c) 2025 the harbour-sailtide authors, retained per CON-05 / MIT-PKG-02:
//   Permission is hereby granted, free of charge, to any person obtaining a
//   copy of this software ... THE SOFTWARE IS PROVIDED "AS IS", WITHOUT
//   WARRANTY OF ANY KIND. (Full MIT text in LICENSE / RELEASE_GATE.)
//
// Differences from the sailtide original:
//   * requestFetch() takes validated integers (z, x, y), not a URL string:
//     the URL is built here from TileProvider::kTileUrlTemplate, so nothing
//     but three range-checked integers can influence it.
//   * fetched() carries an int FailureClass, not a server-supplied error
//     string; raw HTTP text never reaches the UI or the log.
//   * Tile-outage circuit breaker (403/429/5xx -> Blocked, 60 s doubling to
//     300 s, nothing issued during the pause).
//   * At most 2 requests in flight, enforced here as well as in
//     NetworkPolicy.
//   * A tile that failed is not retried until the viewport changes
//     (resetViewportFailures(), called by MapController).
//   * No disk cache of its own: HTTP caching is the QNAM's
//     QNetworkDiskCache.
//
// Nothing here blocks. A TileImageProvider response that needs bytes
// registers with the broker and returns, freeing its pool thread; the bytes
// arrive later on this (GUI) thread and are validated and decoded back on
// the pool. There is no prefetch, area download or offline path: the only
// entry point takes one tile at a time and the only caller is a visible
// Image.

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QVector>
#include <QTimer>

class NetworkAccess;
class QNetworkReply;

class TileLoader : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int lastFailureClass READ lastFailureClass NOTIFY lastFailureClassChanged)
    // tilesPaused() is deliberately not a property: its value depends on the
    // clock, so an honest NOTIFY would need another timer.
public:
    // Drives the "map tiles unavailable" label on MapPage.
    enum FailureClass {
        NoFailure = 0,
        NoRoute,
        Dns,
        Tls,
        Timeout,
        Blocked,      // 403/429/5xx from the tile host
        BadResponse
    };
    Q_ENUM(FailureClass)

    // An enum rather than static const ints: enumerators are prvalues, so
    // qMin()/qMax() cannot ODR-use them and no out-of-line definition is
    // needed (the Sailfish toolchain is stricter about this than the host).
    enum Limits {
        kMaxInFlight = 2,
        kFlickReleaseMs = 120,
        kOutageFirstSeconds = 60,
        kOutageMaxSeconds = 300,
        // Bound on m_pending, the queue that holds requests while the map
        // is flicking or kMaxInFlight downloads are running. At least twice
        // the worst-case tile count of one fresh viewport (C_worst = 90 at
        // 1080 x 2340, so 2 x 90 = 180), so a second viewport can never
        // truncate the first. tst_tilegridmodel checks this against
        // MapController's own geometry.
        //
        // There is no volume cap or pace on the tile channel: the OSMF tile
        // usage policy sets no request rate; it forbids bulk download,
        // prefetch and offline use and requires identification and caching,
        // all of which hold structurally.
        kMaxPendingTiles = 192,
        // An outage ladder that has been quiet this long restarts at
        // kOutageFirstSeconds. The quiet period is measured from the end of
        // the previous pause (m_lastOutagePauseEndMs), not from when it was
        // entered, so this window is independent of kOutageMaxSeconds and
        // kRetryAfterMaxSeconds.
        kOutageDecaySeconds = 900,
        // Ceiling on a served Retry-After, in seconds. Deliberately the same
        // as QueryPolicy::kServedPauseCapSeconds on the Overpass channel:
        // 3600 s is the rolling accounting window, so a longer pause could
        // not be told apart from having stopped asking.
        kRetryAfterMaxSeconds = 3600
    };

    // Three-valued on purpose: "we have never asked" is not "we know the
    // link is up". C++ only; nothing crosses to QML.
    enum HostContact { ContactUnknown = 0, ContactLost = 1, ContactMade = 2 };

    // Why the tile channel degraded; the value is printed by the outage log
    // line. OutageHostRefused (403/429/5xx from the tile host) is the only
    // producer of enterOutage(). The value 2 is retired and not reused, so
    // a "reason=2" line in an old log keeps its meaning.
    enum OutageReason { OutageHostRefused = 1 };

    explicit TileLoader(NetworkAccess *net, QObject *parent = nullptr);

    int lastFailureClass() const { return int(m_lastFailureClass); }
    bool tilesPaused() const;

    // Key form is "z/x/y", the same one TileGridModel::keyFor() produces.
    static QString keyFor(int z, int x, int y);

    // The outage schedule, pure: 0 -> 60 -> 120 -> 240 -> 300 -> 300 s.
    static int nextOutageSeconds(int previousSeconds);

    // Which HTTP outcomes from the tile host are a tile outage
    // (403 / 429 / 5xx) rather than an ordinary failure.
    static bool isOutageStatus(int httpStatus);

    // The Retry-After delta the tile host served, in seconds. The HTTP-date
    // form is treated as absent rather than guessed at (a clock-skewed
    // device would compute a nonsense delay). Absent, unparseable or
    // negative -> 0. Clamped to kRetryAfterMaxSeconds.
    //
    // Pure and static so tests can reach it without a real QNetworkReply;
    // not a slot or Q_INVOKABLE, so QML cannot reach it.
    static int retryAfterSeconds(const QByteArray &rawHeaderValue);

    // Enters the tile-outage pause. Public so a unit test can reach it
    // without a live 403; not a slot or Q_INVOKABLE, so QML cannot call it.
    //
    // Host-charged only: its one production call site is the
    // isOutageStatus(status) branch of the reply lambda. Nothing the app
    // imposes on itself calls it, so "Map tiles temporarily unavailable"
    // is always a statement about the host.
    //
    // `reason` (an OutageReason) and `httpStatus` are only logged.
    // `retryAfterSec` is the host's own demand: it moves only the pause's
    // end, never the ladder. (Not named retryAfterSeconds, which would hide
    // the static helper above.)
    void enterOutage(int reason = OutageHostRefused, int httpStatus = 0,
                     int retryAfterSec = 0);

    // Length of the current pause in seconds (0 = none). C++ only.
    int outagePauseSeconds() const { return m_outageSeconds; }

    // Read-only view of the decay's reference point, so a test can check
    // the constructed value is the -1 sentinel. Not a meta-method, so QML
    // cannot reach it; nothing in src/ calls it.
    qint64 lastOutagePauseEndMs() const { return m_lastOutagePauseEndMs; }

    // ---- Test seams ------------------------------------------------------
    // Plain public C++ methods, not slots or Q_INVOKABLE, so QML cannot
    // reach them.
    //
    // (1) Feed one completion into noteCompletion()'s decision, so tests can
    //     drive the HostContact transitions without a live tile server.
    //     `outcome` is an HttpRequestGuard::Outcome, `hostReach` an
    //     HttpRequestGuard::HostReach.
    void noteTileCompletionForTest(bool fromCache, int outcome, int hostReach);
    // (2) Move this object's monotonic clock forward, so a test need not
    //     wait 60 s for a pause to end. The offset is 0 in production.
    void advanceTestClockMs(qint64 ms);

    // The single entry point. z/x/y must already be range-checked by the
    // caller (TileImageProvider does); they are re-checked here. Always
    // answers exactly once with fetched(): a waiter that is never answered
    // is a QQuickImageResponse that never finishes.
    //
    // Deliberately not a slot or Q_INVOKABLE: from QML it would be an
    // arbitrary fetch-by-address entry point. Callers are
    // TileFetchBroker::enqueue and this class's own flushPending(), both
    // by pointer.
    void requestFetch(QString key, int z, int x, int y);

    // Best-effort: drops a queued request. An in-flight reply is left to
    // complete because another visible tile may be waiting on the same key.
    // Plain method for the same reason as requestFetch.
    //
    // Unlike the exits described at cancelAll(), this does not call
    // finish(), and that is correct: TileFetchBroker::cancelResponse() calls
    // it only when no waiter for the key remains, and has already answered
    // the cancelled response itself. A finish() here would be a second
    // answer to a key nobody is waiting on.
    void cancel(QString key);

public slots:
    // Page pop / foreground gate close: abort everything, answer every
    // waiter, drop the queue, stop m_releaseTimer. The only public
    // meta-method of this class: MapPage calls it when the page goes
    // Inactive.
    //
    // A key that has entered m_pending leaves it by exactly one of three
    // routes, and each calls finish() exactly once:
    //
    //   ISSUED    flushPending() -> requestFetch() -> issue(), and the reply
    //             lambda finishes the key on every path.
    //   EVICTED   queuePending() at kMaxPendingTiles answers the oldest
    //             entry with finish(key, QByteArray(), false, NoFailure)
    //             before it inserts the new one.
    //   CANCELLED this function answers every remaining queued key the same
    //             way.
    //
    // An unanswered response would leave the Image in Image.Loading, and
    // MapTileGrid.qml's recovery paths only react to Image.Error.
    void cancelAll();

signals:
    // Broadcast to every requestFetch() caller for this key. `failureClass`
    // is a TileLoader::FailureClass value; it is NoFailure when ok is true.
    void fetched(QString key, QByteArray data, bool ok, int failureClass);

    // Means "ask again". It does not mean the network came back; the app
    // has learned nothing about the outside world when it fires.
    //
    // Two emitters, neither of them connectivity:
    //   * onNetworkAllowedChanged(): the foreground gate reopened.
    //   * onMinuteTick(): an outage pause ended (at most once per pause).
    // Tiles whose fetch was aborted or refused sit in Image.Error with
    // nothing else to wake them; MapController forwards this to QML as
    // tileRetryGeneration.
    void networkResumed();

    // Means "the tile host answered us with a tile", the only statement
    // about the outside world this object makes.
    //
    // The evidence is a completion with `outcome == Ok && !fromCache`:
    // HTTP 200, Content-Type image/png, a body within kTileMaxBytes, from
    // the pinned tile host over a verified certificate. A captive portal
    // cannot produce it (BadContentType), and neither can a disk-cache hit
    // (hence !fromCache).
    //
    // Emitted at most once per ContactLost -> ContactMade transition, so a
    // recovery burst yields one emission; bounded by state, so it needs no
    // debounce timer.
    void tileHostAnswered();

    void lastFailureClassChanged();

private slots:
    // Private slots: MapController invokes both by name, and QML cannot
    // reach them.
    //
    // While the map is flicking, new network fetches are queued rather than
    // issued; kFlickReleaseMs after motion stops the queue is drained.
    // Cache hits are unaffected.
    void setFlicking(bool flicking);

    // A new viewport means a tile that failed once may be asked for again.
    // Does not clear an active outage pause (m_outageUntilMs, entered only
    // by enterOutage()).
    void resetViewportFailures();

    // Driven by name from AppGraph on ClockService::nowUtcChanged (the
    // existing minute tick, so no extra timer). Acts at most once per pause
    // end, otherwise a no-op. Logs nothing: a tick is not a fault.
    void onMinuteTick();

    void flushPending();
    void onNetworkAllowedChanged();

private:
    // The queue's whole state lives in the entry. queuedAtMs comes from the
    // monotonic clock, never wall time: release order is newest-first and
    // eviction oldest-first, and a device clock step would reorder both.
    struct Tile { int z; int x; int y; qint64 queuedAtMs; };

    void issue(const QString &key, const Tile &t);
    // Bounded insert into m_pending. If `key` is new and the queue is full,
    // the entry with the smallest queuedAtMs is evicted and its waiter is
    // answered before the new one goes in. No age sweep, no extra timer.
    void queuePending(const QString &key, const Tile &t);
    // The only way m_releaseTimer is started. Every caller passes an
    // explicit interval (QTimer::start() with no argument would reuse
    // whatever interval was set last). Takes the shorter of the pending
    // deadline and `ms`, so a waiting entry is never delayed by a later
    // arming.
    void armRelease(int ms);
    void finish(const QString &key, const QByteArray &data, bool ok, FailureClass cls);
    void setLastFailureClass(FailureClass cls);
    bool outageActive() const;
    // Monotonic milliseconds for every decision in this class. Wall time is
    // untrusted.
    qint64 nowMs() const;
    // Called once per ended reply (from the reply lambda and from
    // abortInFlight()); derives its inputs from the reply and computes the
    // HostContact transitions via the overload below.
    void noteCompletion(QNetworkReply *reply);
    // The decision half, split out so noteTileCompletionForTest() reaches
    // the same decision without a real reply.
    void noteCompletion(bool fromCache, int outcome, int hostReach);
    // The abort ordering (disconnect, abortReply, noteCompletion,
    // deleteLater) lives here once, so cancelAll() and enterOutage() cannot
    // drift apart.
    void abortInFlight(const QString &key, QNetworkReply *reply);

    NetworkAccess *m_net;
    QHash<QString, QNetworkReply *> m_inFlight;
    // Queued while flicking, while the kMaxInFlight cap is saturated, and
    // while NetworkPolicy transiently refuses. Bounded at kMaxPendingTiles;
    // its three exits are documented at cancelAll().
    QHash<QString, Tile> m_pending;
    QSet<QString> m_failedThisViewport;
    bool m_flicking;
    QTimer m_releaseTimer;
    FailureClass m_lastFailureClass;

    QElapsedTimer m_clock;            // monotonic; wall time is untrusted
    qint64 m_outageUntilMs;
    int m_outageSeconds;
    // The end of the most recent outage pause, against which
    // kOutageDecaySeconds measures the quiet period. Not the entry time:
    // time inside a pause the host demanded is not evidence that the host
    // is healthy.
    //
    // -1 = never entered, and -1 only; the test is ">= 0", never "> 0", so
    // no non-negative reading can ever be mistaken for "never". A security
    // gate checks this form.
    qint64 m_lastOutagePauseEndMs;
    // Set only in enterOutage(); cleared only in onMinuteTick() when it
    // acts and in the reply lambda's success branch. Kept separate from
    // m_hostContact: "our pause ended and has not been acted on" and "the
    // host has or has not answered" are different facts.
    bool m_recoveryArmed;

    // Written only in noteCompletion(), the only emitter of
    // tileHostAnswered(). ContactUnknown initially, so the first
    // network-served tile of a session emits once.
    HostContact m_hostContact;

    qint64 m_testClockOffsetMs;       // 0 in production (advanceTestClockMs)
};

#endif // SAILTOILET_TILELOADER_H
