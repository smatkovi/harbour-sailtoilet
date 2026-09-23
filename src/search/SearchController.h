#ifndef SAILTOILET_SEARCHCONTROLLER_H
#define SAILTOILET_SEARCHCONTROLLER_H

// SearchController — QML singleton "ToiletSearch" in harbour.sailtoilet 1.0.
// The state machine that ties QueryPolicy, OverpassClient and StorageWorker
// together, and the owner of the search centre (follow-device or manual) and
// the current radius.
//
// It does not hold the position service. AppGraph wires the service's
// fixAccepted -> onFixAccepted and the position state/demand NOTIFYs ->
// onPositionStatus with string-based connects, so this class builds and is
// tested on a host without QtPositioning.
//
// Fair use: every Overpass request goes through the private startQuery(),
// whose complete caller list is:
//
//     1. refresh()                     user pulled the pulley
//     2. evaluateCoverage()            first fix / centre set with no fresh
//                                      coverage. Also reached for the centre
//                                      restored by start() and for a pending
//                                      coverage check (m_coverageCheckPending),
//                                      from onFreshAreasLoaded() and from
//                                      onClientBusyChanged() when the client
//                                      becomes idle, at most once per event.
//                                      start() itself never calls
//                                      startQuery(); followDevice() arms the
//                                      pending flag while the client is busy.
//     3. onFixAccepted()               QueryPolicy::decideAuto == Requery
//     4. onRadiusChanged()             the radius setting changed
//     5. setManualCentre()             "search here" on the map
//
// This class owns no timer (a gate enumerates every timer in src/), no
// periodic poll, and no unconditional query on resume: resume re-runs
// decideAuto and gets None when coverage is still fresh. The QElapsedTimer
// only measures, it never fires.
//
// lastErrorText is built only from fixed tr() sentences. No HTTP status
// code, no QNetworkReply::errorString() and no Overpass `remark` text ever
// reaches a property, the log or the UI. Every sentence is digit-free; the
// only number that crosses to QML is retryWaitText()'s minute figure,
// derived from our own clamped deadline.
//
// widenRadius() clamps at 5000; setManualCentre() rejects non-finite and
// out-of-range coordinates.
//
// The QML-callable surface is an allowlist. Qt exposes every public slot of
// a registered object to QML by name, so start(), setNowUtc(),
// setApplicationActive(), onFixAccepted() and onPositionStatus() are private
// slots: still meta-methods (the by-name self-post and AppGraph's connects
// resolve), but QML cannot call e.g. `ToiletSearch.onFixAccepted(...)` to
// inject a fake fix. The public method set is exactly: refresh, cancel,
// setManualCentre, followDevice, widenRadius, dismissError, clearCache,
// clearAllData, requestStats, setListFlicking (all Q_INVOKABLE) plus the
// property getters. tst_searchcontroller pins that list.
//
// Every cache load carries a requestId; a superseded result is dropped on
// arrival rather than painted over a newer one.

#include "../geo/GeoTypes.h"
#include "../data/ToiletRecord.h"
#include "../overpass/OverpassClient.h"
#include "OpeningHours.h"
// For QueryPolicy::Context, which contextNow() returns by value. A pure
// header (no QObject, no I/O).
#include "QueryPolicy.h"

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QVector>

class AppSettings;
class NetworkPolicy;
class StorageWorker;
class ToiletListModel;

class SearchController : public QObject
{
    Q_OBJECT

    Q_PROPERTY(int state READ state NOTIFY stateChanged)
    Q_PROPERTY(int centreMode READ centreMode NOTIFY centreChanged)
    Q_PROPERTY(double centreLat READ centreLat NOTIFY centreChanged)
    Q_PROPERTY(double centreLon READ centreLon NOTIFY centreChanged)
    Q_PROPERTY(bool hasCentre READ hasCentre NOTIFY centreChanged)
    // True when distances and bearings in ToiletModel are measured from the
    // searched map centre (Manual mode), false when from the device. Lets a
    // page label a distance without re-deriving it from centreMode.
    Q_PROPERTY(bool distancesFromMapCentre READ distancesFromMapCentre NOTIFY centreChanged)
    Q_PROPERTY(int radiusMetres READ radiusMetres NOTIFY radiusChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool offlineResults READ offlineResults NOTIFY offlineResultsChanged)
    Q_PROPERTY(qint64 dataFetchedAtUtc READ dataFetchedAtUtc NOTIFY dataFetchedAtChanged)
    Q_PROPERTY(int lastErrorClass READ lastErrorClass NOTIFY errorChanged)
    Q_PROPERTY(QString lastErrorText READ lastErrorText NOTIFY errorChanged)
    // The deadline itself is C++-only, so QML cannot compute a remaining
    // time of its own.
    Q_PROPERTY(bool    retryPending  READ retryPending  NOTIFY retryChanged)
    Q_PROPERTY(QString retryWaitText READ retryWaitText NOTIFY retryChanged)
    // A count, not a flag: QML keys the reset note on it ("reset:<n>"), so a
    // second reset in one session is a new note rather than a repeat of one
    // already dismissed.
    Q_PROPERTY(int storageResetCount READ storageResetCount NOTIFY storageResetCountChanged)
    // Read-only; carries a ManualOutcome value (see the enum).
    Q_PROPERTY(int lastManualOutcome READ lastManualOutcome NOTIFY lastManualOutcomeChanged)

public:
    enum CentreMode { FollowDevice = 0, Manual = 1 };
    Q_ENUM(CentreMode)

    // Every value has exactly one MainPage placeholder.
    enum State {
        Idle = 0,              // before start(); never re-entered
        AcquiringPosition = 1, // no centre; a page holds (or will hold) demand
        // Entered by loadFromCache() only when nothing is on screen yet, so
        // a repaint under existing rows does not flash "Loading saved
        // results". start() and onIngested() still set it unconditionally.
        // The meaning is narrower than the name; the name and number are
        // kept because tests and the QML pages are keyed on them.
        LoadingCache = 2,
        Querying = 3,
        Ready = 4,             // >= 1 candidate on screen
        Empty = 5,             // EARNED: 0 candidates AND fresh coverage for (centre, radius)
        Error = 6,             // a query failed, or was refused before it existed
        NoPosition = 7,        // no centre AND position state in {Unavailable, Disabled}
        NotSearched = 8        // a centre exists, 0 candidates cached, no fresh coverage,
                               // no query in flight, no current error
    };
    Q_ENUM(State)

    // What the app did with the last explicit manual action, and why.
    //
    // A record, not a decider: each value reports a decision the existing
    // predicates (circleCovered, the same-key window, decideManual,
    // inBackoff) already took in the same call from the same contextNow().
    // Nothing reads it to decide anything. It exists so a declined
    // "Search here" can be shown to the user.
    //
    // Session-only: never persisted, so a fresh process reads
    // NoManualOutcome. A decline still stamps no floor, persists nothing and
    // sets or clears no error.
    enum ManualOutcome {
        NoManualOutcome                = 0,   // nothing to report
        ManualIssued                   = 1,   // the action issued a request
        ManualDeclinedCovered          = 2,   // fresh coverage for this circle
        ManualDeclinedAnsweredRecently = 3,   // same key inside the repeat window
        ManualDeclinedFloor            = 4,   // inside the manual floor
        ManualDeclinedPause            = 5,   // decideManual refused in backoff
        ManualDeclinedBusy             = 6    // a query is already in flight
    };
    Q_ENUM(ManualOutcome)

    // `autoStart`: post start() to self on the first event-loop turn.
    // Tests pass false to drive the sequence by hand.
    SearchController(AppSettings *settings,
                     ToiletListModel *model,
                     StorageWorker *worker,
                     OverpassClient *client,
                     NetworkPolicy *policy,
                     bool autoStart = true,
                     QObject *parent = nullptr);

    int state() const;
    int centreMode() const;
    double centreLat() const;
    double centreLon() const;
    bool hasCentre() const;
    bool distancesFromMapCentre() const { return m_hasCentre && m_centreMode == Manual; }
    int radiusMetres() const;
    bool busy() const;
    bool offlineResults() const;
    qint64 dataFetchedAtUtc() const;
    int lastErrorClass() const;
    QString lastErrorText() const;
    // Plain public getter, not a property or invokable, so QML cannot
    // compute a remaining time of its own from it. The host tests read it.
    qint64 retryAvailableAtUtc() const;
    // The one remaining-time quantity, computed on read so there is no
    // snapshot to go stale.
    bool retryPending() const;
    QString retryWaitText() const;
    int storageResetCount() const;
    // Plain getter behind the read-only property; the value is a
    // ManualOutcome.
    int lastManualOutcome() const;

    // ---- the entire QML-callable method surface --------------------------
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void setManualCentre(double lat, double lon);
    Q_INVOKABLE void followDevice();
    Q_INVOKABLE void widenRadius();
    Q_INVOKABLE void dismissError();
    Q_INVOKABLE void clearCache();
    Q_INVOKABLE void clearAllData();
    Q_INVOKABLE void requestStats();
    // A re-sort is deferred while the list is under a finger and applied
    // when it stops, so rows never jump mid-flick.
    Q_INVOKABLE void setListFlicking(bool flicking);
    // ---- end of the QML-callable surface --------------------------------

    // Test seam: a plain public method (not a slot, not Q_INVOKABLE), so QML
    // cannot reach it. Moves nowUtc() so tests can show the 300 s local hold
    // expiring. Nothing in src/ calls it; the offset is 0 in production.
    void advanceTestClockSeconds(qint64 seconds);
    // Test seam, same treatment. Moves nowMonotonicMs(), which the manual
    // and automatic floors are measured on and the UTC offset does not
    // touch. It only advances: there is deliberately no seam that shrinks a
    // shipped constant. Nothing in src/ calls it.
    void advanceTestMonotonicMs(qint64 ms);
    // The exact predicate startQuery(manual=false) consults, so a test
    // asserting the hold boundary asserts the production code path rather
    // than a copy of it. Plain const method, same rule as above.
    bool localHoldActiveAt(qint64 utc) const;

signals:
    void stateChanged();
    void centreChanged();
    void radiusChanged();
    void busyChanged();
    void offlineResultsChanged();
    void dataFetchedAtChanged();
    void errorChanged();
    // Fires when the deadline is set, zeroed, or another minute of it has
    // gone (setNowUtc). dismissError() does not emit it: dismissing the
    // banner leaves the fair-use countdown untouched.
    void retryChanged();
    void storageResetCountChanged();
    // Emitted by noteManualOutcome() unconditionally (a repeated decline is
    // a new tap) and by withdrawManualOutcome() only when the value moved.
    void lastManualOutcomeChanged();
    void resultsChanged();                 // for CoverController
    void statsReady(int recordCount, qint64 dbBytes, qint64 newestFetchUtc);

    // -> StorageWorker (queued, value payloads only)
    void requestCandidates(quint32 requestId, double lat, double lon, int radiusM);
    void requestIngest(QueryKey key, BBox box, int radiusM, QByteArray body, qint64 fetchedAtUtc);
    void requestFreshAreas();
    void requestClearCache();
    void requestClearAll();
    void requestStatsFromWorker();

private slots:
    // ---- reached only by name; never public, never Q_INVOKABLE
    //
    // Startup handshake, posted to self from the constructor with
    // Qt::QueuedConnection; runs once on the first event-loop turn. Emits
    // requestFreshAreas() first, then restores the persisted centre (if any)
    // and loads the cache. Never calls startQuery().
    void start();
    // ClockService minute tick, dispatched by AppGraph by name.
    void setNowUtc(qint64 utc);
    // QGuiApplication::applicationStateChanged, via AppGraph by name. Resume
    // re-runs decideAuto and nothing else.
    void setApplicationActive(bool activeNow);
    // The position service's fixAccepted, connected by AppGraph with the string
    // form SIGNAL(fixAccepted(double,double,double,qint64)) /
    // SLOT(onFixAccepted(double,double,double,qint64)). The normalised
    // signature must stay exactly that.
    void onFixAccepted(double lat, double lon, double accM, qint64 utc);
    // Position state/demand, forwarded by AppGraph by name as
    // onPositionStatus(int,int). Value types only; no positioning type
    // crosses this boundary.
    void onPositionStatus(int positionState, int demand);
    // TileLoader::tileHostAnswered(), forwarded by AppGraph by name: "the
    // tile host answered us with a tile". Must never be wired to
    // networkResumed(), which also fires on returning to the foreground and
    // would clear the note in airplane mode.
    //
    // It clears the network error note and does not re-attempt: nothing is
    // issued and nothing is logged. Private for the same reason as
    // setNowUtc.
    void onTileHostAnswered();

    void onCandidatesLoaded(quint32 requestId, QVector<ToiletRecord> records,
                            QVector<OpeningHours::RuleSet> hours, CacheMeta meta);
    void onIngested(QueryKey key, int count, int dropped);
    void onIngestFailed(QueryKey key, int reason);
    void onFreshAreasLoaded(QVector<FetchedArea> areas);
    void onCacheCleared();
    void onAllCleared();
    void onStatsLoaded(int recordCount, qint64 dbBytes, qint64 newestFetchUtc);
    void onDatabaseWasReset();
    void onQuerySucceeded(const QueryKey &key, const QByteArray &body, qint64 fetchedAtUtc);
    void onQueryFailed(const QueryKey &key, OverpassClient::ErrorClass cls, int retryAfterSec);
    void onRadiusChanged();
    void onClientBusyChanged();

private:
    // The only place OverpassClient::request() is called; see the header
    // comment for its caller list. Every exit lands in a named state.
    // Returns true iff a request was admitted.
    bool startQuery(bool manual);
    void evaluateCoverage();
    // The one consumer of m_coverageCheckPending. Clears the flag before
    // evaluating; fires at most once per event.
    void consumePendingCoverageCheck();
    void loadFromCache();
    void setState(State s);
    void setCentre(double lat, double lon, CentreMode mode, bool persist);
    void setError(int errorClass, qint64 retryAtUtc);
    void clearError();
    // The whole backoff charge in one place: the quiet-period decay check,
    // the ladder step, and recording m_lastBackoffEndMonotonicMs. Returns
    // the seconds to charge; the caller turns them into the UTC deadline.
    // Shared by onQueryFailed() and the server-provoked branch of
    // onIngestFailed() so both channels follow the same rule. A local ingest
    // fault does not call it.
    int chargeBackoff(int retryAfterSec);
    QString textForErrorClass(int errorClass, qint64 retryAtUtc) const;
    // NetworkPolicy::Verdict -> OverpassClient::ErrorClass.
    static int errorClassForVerdict(int verdict);
    // The state a centre-with-no-centre situation resolves to from the last
    // reported position state (NoPosition or AcquiringPosition).
    State stateForNoCentre() const;
    // The state an Error with no rows on screen resolves to once cleared.
    // Returns a value and changes nothing. Shared by dismissError() (a user
    // action) and onTileHostAnswered() (a network event) so they agree by
    // construction; the network path does not call dismissError() itself.
    State stateAfterErrorCleared() const;
    void applyPendingResort();
    // The QueryPolicy::Context startQuery() builds, in one place, so that
    // setManualCentre()'s pre-consult and startQuery()'s own decision can
    // never drift apart.
    QueryPolicy::Context contextNow() const;
    void noteManualOutcome(ManualOutcome o);   // latch + NOTIFY + one diag line
    void withdrawManualOutcome();              // latch to NoManualOutcome, no diag line
    bool rowsOnScreen() const;
    qint64 nowUtc() const;
    qint64 nowMonotonicMs() const;

    AppSettings *m_settings;
    ToiletListModel *m_model;
    StorageWorker *m_worker;
    OverpassClient *m_client;
    NetworkPolicy *m_policy;

    State m_state;
    CentreMode m_centreMode;
    double m_centreLat;
    double m_centreLon;
    bool m_hasCentre;
    bool m_started;
    bool m_appActive;
    // Set by start(), by a NotAllowed/Busy refusal, and by followDevice()
    // while the client is busy; consumed by onFreshAreasLoaded() and by
    // onClientBusyChanged(false).
    bool m_coverageCheckPending;

    // The last fix received through onFixAccepted, used by followDevice().
    bool m_hasLastFix;
    double m_lastFixLat;
    double m_lastFixLon;
    double m_lastFixAccM;

    // Last values reported through onPositionStatus(); see the pinned
    // constants in SearchController.cpp.
    int m_lastPositionState;
    int m_lastPositionDemand;
    bool m_diagNoDemandReported;           // at most once per process

    bool m_offlineResults;
    qint64 m_dataFetchedAtUtc;
    int m_lastErrorClass;
    // The served pause is never persisted: in-memory only, so restarting the
    // app is the user's escape hatch from a hostile `Retry-After: 3600`.
    qint64 m_retryAvailableAtUtc;
    int m_consecutiveFailures;
    // End of the previous backoff pause on the monotonic clock (-1 == none),
    // so a forward device-clock step cannot decay the ladder while the host
    // is still refusing. The deadline m_retryAvailableAtUtc stays UTC
    // because it is rendered.
    qint64 m_lastBackoffEndMonotonicMs;
    // Automatic-only hold after a local ingest fault; 0 == not held. Not
    // exposed to QML: a local fault has nothing to count down.
    qint64 m_localHoldUntilUtc;
    // Test-only wall-clock offset in seconds; always 0 in production (see
    // advanceTestClockSeconds()).
    qint64 m_testClockOffsetSec;
    qint64 m_testMonotonicOffsetMs;        // advanceTestMonotonicMs() only
    // Database resets this session. Explicitly zero-initialised: a garbage
    // value at startup would be a false data-loss claim to the user.
    int m_storageResetCount;
    // Session-only, never persisted; explicitly initialised to
    // NoManualOutcome so no decline note appears for a tap never made.
    ManualOutcome m_lastManualOutcome;

    quint32 m_nextRequestId;
    quint32 m_pendingLoadId;

    QElapsedTimer m_mono;                  // monotonic clock for the floors
    qint64 m_lastAutoQueryMs;
    qint64 m_lastManualQueryMs;
    qint64 m_lastLabelMs;
    bool m_hasLabelRef;
    double m_labelLat;
    double m_labelLon;
    bool m_hasSortRef;
    double m_sortLat;
    double m_sortLon;
    bool m_hasQueryRef;
    double m_queryLat;
    double m_queryLon;

    bool m_listFlicking;
    bool m_pendingResort;

    QVector<FetchedArea> m_freshAreas;
    QueryKey m_inFlightKey;
    BBox m_inFlightBox;
    int m_inFlightRadius;

    // The last key the host answered, and when, on the monotonic clock
    // (-1 == never). Stamped in onQuerySucceeded(); onCacheCleared() clears
    // both. Coverage alone is not enough: it depends on an async load and on
    // a successful ingest, so without this a manual tap after a storage
    // error would re-send the identical key every 10 s.
    QueryKey m_lastAnsweredKey;
    qint64 m_lastAnsweredKeyMs;
};

#endif // SAILTOILET_SEARCHCONTROLLER_H
