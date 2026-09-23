#include "SearchController.h"

#include "../app/AppSettings.h"
#include "../app/Logging.h"
#include "../data/StorageWorker.h"
#include "../geo/GeoMath.h"
#include "../net/NetworkPolicy.h"
#include "QueryPolicy.h"
#include "ToiletListModel.h"

#include <QDateTime>
#include <QMetaObject>

#include <cmath>

// QueryPolicy carries its own copy of the error taxonomy so that it stays a
// pure, QtNetwork-free class. If the two ever drift, the mapping below
// silently backs off for the wrong classes — so it is pinned here.
Q_STATIC_ASSERT(int(OverpassClient::NoRoute)        == int(QueryPolicy::NoRoute));
Q_STATIC_ASSERT(int(OverpassClient::Dns)            == int(QueryPolicy::Dns));
Q_STATIC_ASSERT(int(OverpassClient::Tls)            == int(QueryPolicy::Tls));
Q_STATIC_ASSERT(int(OverpassClient::Timeout)        == int(QueryPolicy::Timeout));
Q_STATIC_ASSERT(int(OverpassClient::RateLimited)    == int(QueryPolicy::RateLimited));
Q_STATIC_ASSERT(int(OverpassClient::GatewayTimeout) == int(QueryPolicy::GatewayTimeout));
Q_STATIC_ASSERT(int(OverpassClient::ServerError)    == int(QueryPolicy::ServerError));
Q_STATIC_ASSERT(int(OverpassClient::BadResponse)    == int(QueryPolicy::BadResponse));
Q_STATIC_ASSERT(int(OverpassClient::Cancelled)      == int(QueryPolicy::Cancelled));
// The three refusal classes are appended after Cancelled, so no existing
// value is renumbered.
Q_STATIC_ASSERT(int(OverpassClient::NotAllowed) == 9);
Q_STATIC_ASSERT(int(OverpassClient::Busy)       == 10);
Q_STATIC_ASSERT(int(OverpassClient::Internal)   == 11);
// The local-storage class, appended.
Q_STATIC_ASSERT(int(OverpassClient::StorageError) == 12);
// ToiletStore::IngestError arrives from the worker as an int and this file
// does not include ToiletStore.h, so its values are restated below as named
// constants. tst_searchcontroller pins them against the enum itself.

namespace {

// The position service's State enum, by value. This side of the boundary
// does not include QtPositioning, so the values are pinned here and checked
// by tst_searchcontroller against the service's metaobject.
//   0 Idle, 1 Acquiring, 2 Fixed, 3 Unavailable, 4 Disabled
const int kPosIdle        = 0;
const int kPosAcquiring   = 1;
const int kPosFixed       = 2;
const int kPosUnavailable = 3;
const int kPosDisabled    = 4;

// ToiletStore::IngestError, by value (see the assertions above).
const int kIngestStorageUnavailable  = 1;
const int kIngestResponseRejected    = 2;
const int kIngestTransactionFailed   = 3;
const int kIngestAllElementsRejected = 5;

// True only for the two server-provoked reasons. Every other value,
// including an unknown one, is local and never blames the server.
bool ingestReasonIsServerProvoked(int reason)
{
    return reason == kIngestResponseRejected || reason == kIngestAllElementsRejected;
}

// The class a local ingest reason surfaces as: storage faults are
// StorageError; a caller bug or an unknown value is Internal. Never
// RateLimited, and never with a countdown.
int errorClassForLocalIngestReason(int reason)
{
    if (reason == kIngestStorageUnavailable || reason == kIngestTransactionFailed) {
        return int(OverpassClient::StorageError);
    }
    return int(OverpassClient::Internal);
}

} // namespace

SearchController::SearchController(AppSettings *settings,
                                   ToiletListModel *model,
                                   StorageWorker *worker,
                                   OverpassClient *client,
                                   NetworkPolicy *policy,
                                   bool autoStart,
                                   QObject *parent)
    : QObject(parent)
    , m_settings(settings)
    , m_model(model)
    , m_worker(worker)
    , m_client(client)
    , m_policy(policy)
    , m_state(Idle)
    , m_centreMode(FollowDevice)
    , m_centreLat(0.0)
    , m_centreLon(0.0)
    , m_hasCentre(false)
    , m_started(false)
    , m_appActive(true)
    , m_coverageCheckPending(false)
    , m_hasLastFix(false)
    , m_lastFixLat(0.0)
    , m_lastFixLon(0.0)
    , m_lastFixAccM(qQNaN())
    , m_lastPositionState(kPosIdle)
    , m_lastPositionDemand(0)
    , m_diagNoDemandReported(false)
    , m_offlineResults(false)
    , m_dataFetchedAtUtc(0)
    , m_lastErrorClass(-1)
    , m_retryAvailableAtUtc(0)
    , m_consecutiveFailures(0)
    , m_lastBackoffEndMonotonicMs(-1)   // no previous pause
    , m_localHoldUntilUtc(0)
    , m_testClockOffsetSec(0)
    , m_testMonotonicOffsetMs(0)
    , m_storageResetCount(0)
    , m_lastManualOutcome(NoManualOutcome)
    , m_nextRequestId(1)
    , m_pendingLoadId(0)
    , m_lastAutoQueryMs(-1)
    , m_lastManualQueryMs(-1)
    , m_lastLabelMs(-1)
    , m_hasLabelRef(false)
    , m_labelLat(0.0)
    , m_labelLon(0.0)
    , m_hasSortRef(false)
    , m_sortLat(0.0)
    , m_sortLon(0.0)
    , m_hasQueryRef(false)
    , m_queryLat(0.0)
    , m_queryLon(0.0)
    , m_listFlicking(false)
    , m_pendingResort(false)
    , m_inFlightRadius(0)
    , m_lastAnsweredKeyMs(-1)           // never answered
{
    m_mono.start();

    if (m_settings) {
        connect(m_settings, &AppSettings::radiusMetresChanged, this, &SearchController::onRadiusChanged);
        connect(m_settings, &AppSettings::filterWheelchairChanged, this, [this]() {
            if (m_model) m_model->setFilterWheelchair(m_settings->filterWheelchair());
            emit resultsChanged();
        });
        connect(m_settings, &AppSettings::filterChangingTableChanged, this, [this]() {
            if (m_model) m_model->setFilterChangingTable(m_settings->filterChangingTable());
            emit resultsChanged();
        });
        connect(m_settings, &AppSettings::filterFreeChanged, this, [this]() {
            if (m_model) m_model->setFilterFree(m_settings->filterFree());
            emit resultsChanged();
        });
        connect(m_settings, &AppSettings::filterOpenNowChanged, this, [this]() {
            if (m_model) m_model->setFilterOpenNow(m_settings->filterOpenNow());
            emit resultsChanged();
        });
    }
    if (m_client) {
        connect(m_client, &OverpassClient::succeeded, this, &SearchController::onQuerySucceeded);
        connect(m_client, &OverpassClient::failed, this, &SearchController::onQueryFailed);
        connect(m_client, &OverpassClient::busyChanged, this, &SearchController::onClientBusyChanged);
    }
    if (m_worker) {
        // Queued in production (the worker lives on its own thread); direct
        // in tests, where the same object graph runs single-threaded.
        connect(this, &SearchController::requestCandidates, m_worker, &StorageWorker::loadCandidates);
        connect(this, &SearchController::requestIngest, m_worker, &StorageWorker::ingest);
        connect(this, &SearchController::requestFreshAreas, m_worker, &StorageWorker::freshAreas);
        connect(this, &SearchController::requestClearCache, m_worker, &StorageWorker::clearCache);
        connect(this, &SearchController::requestClearAll, m_worker, &StorageWorker::clearAll);
        connect(this, &SearchController::requestStatsFromWorker, m_worker, &StorageWorker::stats);

        connect(m_worker, &StorageWorker::candidatesLoaded, this, &SearchController::onCandidatesLoaded);
        connect(m_worker, &StorageWorker::ingested, this, &SearchController::onIngested);
        connect(m_worker, &StorageWorker::ingestFailed, this, &SearchController::onIngestFailed);
        connect(m_worker, &StorageWorker::freshAreasLoaded, this, &SearchController::onFreshAreasLoaded);
        connect(m_worker, &StorageWorker::cacheCleared, this, &SearchController::onCacheCleared);
        connect(m_worker, &StorageWorker::allCleared, this, &SearchController::onAllCleared);
        connect(m_worker, &StorageWorker::statsLoaded, this, &SearchController::onStatsLoaded);
        connect(m_worker, &StorageWorker::databaseWasReset, this, &SearchController::onDatabaseWasReset);
    }
    if (m_model && m_settings) {
        m_model->setFilterWheelchair(m_settings->filterWheelchair());
        m_model->setFilterChangingTable(m_settings->filterChangingTable());
        m_model->setFilterFree(m_settings->filterFree());
        m_model->setFilterOpenNow(m_settings->filterOpenNow());
    }

    // The startup handshake is posted to self and runs on the first
    // event-loop turn after exec() starts. invokeMethod resolves "start" by
    // name, and a failed lookup is otherwise silent, so the return value is
    // checked. Keep this the last statement of the constructor.
    if (autoStart) {
        const bool ok = QMetaObject::invokeMethod(this, "start", Qt::QueuedConnection);
        Q_ASSERT(ok);
        if (!ok) qCWarning(lcSearch, "SearchController: start() self-post failed");
    }
}

// ---- trivial accessors -------------------------------------------------

int SearchController::state() const              { return int(m_state); }
int SearchController::centreMode() const         { return int(m_centreMode); }
double SearchController::centreLat() const       { return m_centreLat; }
double SearchController::centreLon() const       { return m_centreLon; }
bool SearchController::hasCentre() const         { return m_hasCentre; }
bool SearchController::busy() const              { return m_client && m_client->busy(); }
bool SearchController::offlineResults() const    { return m_offlineResults; }
qint64 SearchController::dataFetchedAtUtc() const { return m_dataFetchedAtUtc; }
int SearchController::lastErrorClass() const     { return m_lastErrorClass; }
qint64 SearchController::retryAvailableAtUtc() const { return m_retryAvailableAtUtc; }
int SearchController::storageResetCount() const  { return m_storageResetCount; }
// Reports the latch; decides nothing.
int SearchController::lastManualOutcome() const  { return int(m_lastManualOutcome); }

// count() is the filtered row count, i.e. what the user is looking at.
// cancel() deliberately asks candidateCount() instead; see there.
bool SearchController::rowsOnScreen() const
{
    return m_model && m_model->count() > 0;
}

// The one place m_lastManualOutcome is set to a reporting value, and the
// one emission site of the manual-outcome diag line.
void SearchController::noteManualOutcome(ManualOutcome o)
{
    m_lastManualOutcome = o;
    // withdrawManualOutcome() emits nothing, so this line reports only what
    // the user explicitly asked for.
    qDiag("diag: manual outcome=%d", int(o));
    // Unconditional, even when the value is unchanged: a second declined tap
    // is a new action and must be announced as one.
    emit lastManualOutcomeChanged();
}

// Clears the latch without logging anything. Called from:
//   - startQuery(manual) returning early with no client or no centre;
//   - startQuery(manual) on an invalid bbox or a request() refusal, where
//     setError() already speaks;
//   - startQuery(automatic) issuing a request (a manual issue latches
//     ManualIssued through noteManualOutcome() instead);
//   - clearCache() and clearAllData().
// The next manual action replaces the latch via noteManualOutcome(). It is
// not withdrawn by a cache repaint, a centre change, a position fix, the
// minute tick, a page change, resume, dismissError() or elapsed time.
void SearchController::withdrawManualOutcome()
{
    if (m_lastManualOutcome == NoManualOutcome) {
        return;
    }
    m_lastManualOutcome = NoManualOutcome;
    emit lastManualOutcomeChanged();
}

// ---- retry countdown ---------------------------------------------------

// The same predicate QueryPolicy::inBackoff uses, so a control's enabled
// state and the countdown beside it cannot disagree.
bool SearchController::retryPending() const
{
    return m_retryAvailableAtUtc > 0 && nowUtc() < m_retryAvailableAtUtc;
}

// "" when no retry is pending.
QString SearchController::retryWaitText() const
{
    if (m_retryAvailableAtUtc <= 0) {
        return QString();
    }
    const qint64 raw = m_retryAvailableAtUtc - nowUtc();
    if (raw <= 0) {
        return QString();
    }
    // `raw` is a difference of wall-clock reads; a backwards clock step
    // could produce an absurd figure or overflow the int cast. No real
    // deadline is further ahead than the largest pause, so clamping hides
    // nothing.
    const qint64 remaining = qMin(raw, qint64(QueryPolicy::kServedPauseCapSeconds));
    if (remaining < 60) {
        return tr("Retry in under a minute");
    }
    return tr("Retry in %n minute(s)", "", int((remaining + 59) / 60));
}

// Computed on read, so there is no snapshot to go stale.
QString SearchController::lastErrorText() const
{
    return m_lastErrorClass < 0 ? QString()
                                : textForErrorClass(m_lastErrorClass, m_retryAvailableAtUtc);
}

int SearchController::radiusMetres() const
{
    return m_settings ? m_settings->radiusMetres() : 1000;
}

qint64 SearchController::nowUtc() const
{
    // m_testClockOffsetSec is 0 in every shipped code path; only
    // advanceTestClockSeconds() (a plain C++ method with no caller in src/)
    // ever changes it.
    return QDateTime::currentMSecsSinceEpoch() / 1000 + m_testClockOffsetSec;
}

void SearchController::advanceTestClockSeconds(qint64 seconds)
{
    m_testClockOffsetSec += seconds;
}

bool SearchController::localHoldActiveAt(qint64 utc) const
{
    // 0 == never armed / cleared.
    return m_localHoldUntilUtc > 0 && utc < m_localHoldUntilUtc;
}

qint64 SearchController::nowMonotonicMs() const
{
    // m_testMonotonicOffsetMs is 0 in every shipped code path; only
    // advanceTestMonotonicMs() (a plain C++ method with no caller in src/)
    // ever changes it, and it can only ever move the clock forward.
    return m_mono.elapsed() + m_testMonotonicOffsetMs;
}

void SearchController::advanceTestMonotonicMs(qint64 ms)
{
    // Forward only: moving the clock backwards would amount to shrinking
    // kManualQueryFloorMs, so a negative argument is ignored.
    if (ms > 0) {
        m_testMonotonicOffsetMs += ms;
    }
}

void SearchController::setState(State s)
{
    if (m_state == s) {
        return;
    }
    m_state = s;
    qCDebug(lcSearch, "SearchController: state=%d", int(s));   // enum only
    qDiag("diag: search state=%d", int(s));
    emit stateChanged();
}

SearchController::State SearchController::stateForNoCentre() const
{
    if (m_lastPositionState == kPosUnavailable || m_lastPositionState == kPosDisabled) {
        return NoPosition;
    }
    return AcquiringPosition;
}

// ---- error class -> localised human text -------------------------------

QString SearchController::textForErrorClass(int errorClass, qint64 retryAtUtc) const
{
    // retryAtUtc is unread: every sentence is digit-free and the remaining
    // time lives in retryWaitText() alone. The signature is kept on purpose.
    Q_UNUSED(retryAtUtc)
    switch (errorClass) {
    case OverpassClient::NoRoute:
    case OverpassClient::Dns:
        // One meaning only. "Showing saved results" is rendered separately
        // from offlineResults, which has its own NOTIFY.
        return tr("No connection");
    case OverpassClient::Tls:
        return tr("Secure connection failed — check the device date and time");
    case OverpassClient::Timeout:
    case OverpassClient::GatewayTimeout:
        return tr("The map data server is busy — try again in a moment");
    case OverpassClient::RateLimited:
        // Digit-free: the countdown lives in retryWaitText().
        return tr("Too many requests — the server asked us to wait");
    case OverpassClient::ServerError:
    case OverpassClient::BadResponse:
        return tr("The server returned unusable data");
    // These strings must contain no digit, no % substitution, no '/', ':',
    // '@', no host-like token and no verdict name; tst_searchcontroller
    // audits them.
    case OverpassClient::NotAllowed:
        return tr("Could not search — the app has no foreground network access");
    case OverpassClient::Busy:
        return tr("Another search is still finishing — try again in a moment");
    case OverpassClient::Internal:
        return tr("Could not search (internal error)");
    // A local fault: the server answered and we could not keep the answer.
    // Same audit as the three above, and never a countdown.
    case OverpassClient::StorageError:
        return tr("Could not save results — device storage is not available");
    default:
        return QString();
    }
}

int SearchController::errorClassForVerdict(int verdict)
{
    // Refusal verdict -> error class.
    switch (verdict) {
    case NetworkPolicy::CircuitOpen:
        return OverpassClient::RateLimited;     // countdown from NetworkPolicy
    case NetworkPolicy::GateClosed:
        return OverpassClient::NotAllowed;
    case NetworkPolicy::ChannelBusy:
    case NetworkPolicy::TotalBusy:
        return OverpassClient::Busy;
    case NetworkPolicy::BadScheme:
    case NetworkPolicy::BadHost:
    case NetworkPolicy::ChannelMismatch:
    default:
        return OverpassClient::Internal;
    }
}

void SearchController::setError(int errorClass, qint64 retryAtUtc)
{
    m_lastErrorClass = errorClass;
    m_retryAvailableAtUtc = retryAtUtc;
    // The class is logged, never the text, the URL, the reply's
    // errorString() or an HTTP status code.
    qCWarning(lcSearch, "SearchController: query failed, class=%d", errorClass);
    // Both: the sentence and the deadline are separate quantities with
    // separate NOTIFYs.
    emit errorChanged();
    emit retryChanged();
}

void SearchController::clearError()
{
    if (m_lastErrorClass < 0 && m_retryAvailableAtUtc == 0) {
        return;
    }
    m_lastErrorClass = -1;
    m_retryAvailableAtUtc = 0;
    emit errorChanged();
    emit retryChanged();              // it zeroes the deadline
}

// The whole backoff charge, in one place, because two channels (network
// and ingest) reach it.
//
// The ladder decays only after a quiet period measured from the end of the
// previous pause, not on a success: success/429/success/429 is a host that
// is still refusing. The comparison is strictly ">", and the -1 sentinel
// means a first failure cannot decay anything.
//
// The decay clock is monotonic so a forward device-clock step cannot decay
// the ladder; the returned deadline is UTC because it is rendered and
// compared by inBackoff(). Two clocks, two jobs.
//
// Recording the pause end is half the rule: without it the next decay would
// measure its quiet period from a superseded pause.
int SearchController::chargeBackoff(int retryAfterSec)
{
    if (m_lastBackoffEndMonotonicMs >= 0
        && (nowMonotonicMs() - m_lastBackoffEndMonotonicMs)
               > qint64(QueryPolicy::kLadderDecaySeconds) * 1000) {
        m_consecutiveFailures = 0;
    }
    ++m_consecutiveFailures;
    const int secs = QueryPolicy::backoffSeconds(m_consecutiveFailures, retryAfterSec);
    m_lastBackoffEndMonotonicMs = nowMonotonicMs() + qint64(secs) * 1000;
    return secs;
}

void SearchController::dismissError()
{
    // Dismissing the banner clears the text but not the backoff deadline:
    // the countdown is a fair-use commitment, not a notification. So only
    // errorChanged() is emitted.
    if (m_lastErrorClass < 0) {
        return;
    }
    m_lastErrorClass = -1;
    emit errorChanged();
    // An Error placeholder must not outlive the banner it points at. With
    // rows on screen the list stays; with none, the state is NotSearched.
    // This is a user action; network events use clearError() instead.
    if (m_state == Error && !(m_model && m_model->count() > 0)) {
        setState(stateAfterErrorCleared());
    }
}

SearchController::State SearchController::stateAfterErrorCleared() const
{
    // Returns a value; changes nothing. Shared by dismissError() and
    // onTileHostAnswered() so both reach the same state.
    return m_hasCentre ? NotSearched : stateForNoCentre();
}

// ---- recovery clear from the tile channel ------------------------------
//
// A tile-channel event may withdraw a search-channel "No connection" claim
// and do nothing else. It arrives only on a real, non-cached tile from the
// pinned tile host (200, image/png, within the size cap, verified TLS), so
// neither a captive portal nor a disk-cache hit can produce it.
void SearchController::onTileHostAnswered()
{
    // (a) Only NoRoute and Dns claim that the host could not be reached. A
    // reachable tile host does not make any other class false.
    //
    // clearError() below zeroes m_retryAvailableAtUtc. That is harmless only
    // because QueryPolicy::backsOff() is false for these two classes, so no
    // fair-use deadline can be discarded here. tst_searchcontroller pins
    // that: for every class c, clears(c) => !backsOff(c).
    if (m_lastErrorClass != OverpassClient::NoRoute
        && m_lastErrorClass != OverpassClient::Dns) {
        return;
    }

    // (b) clearError(), never dismissError(): dismissError() carries a state
    // change meant for a user action. clearError() does not touch
    // m_consecutiveFailures, so a tile success cannot decay the Overpass
    // backoff ladder.
    clearError();

    // (c) The state decision, made here explicitly. `m_state == Error`
    // already implies no rows; the guard is defensive.
    if (m_state == Error && !(m_model && m_model->count() > 0)) {
        setState(stateAfterErrorCleared());
    }

    // (d) m_offlineResults is deliberately untouched: the rows on screen are
    // still saved rows. Nothing is issued and nothing is logged.
}

// ---- centre / radius ---------------------------------------------------

void SearchController::setCentre(double lat, double lon, CentreMode mode, bool persist)
{
    m_centreLat = lat;
    m_centreLon = lon;
    m_hasCentre = true;
    m_centreMode = mode;
    if (persist && m_settings) {
        m_settings->setLastCentre(lat, lon, mode == Manual);
    }
    if (m_model) {
        m_model->updateReference(lat, lon, true);
        // A map-centre search also carries the distance from the device, for
        // the detail page; following the device needs no second reference.
        if (mode == Manual && m_hasLastFix) {
            m_model->setDeviceReference(m_lastFixLat, m_lastFixLon, m_lastFixAccM);
        } else if (mode != Manual) {
            m_model->clearDeviceReference();
        }
    }
    m_hasSortRef = true;
    m_sortLat = lat;
    m_sortLon = lon;
    m_hasLabelRef = true;
    m_labelLat = lat;
    m_labelLon = lon;
    m_lastLabelMs = nowMonotonicMs();
    emit centreChanged();
}

void SearchController::setManualCentre(double lat, double lon)
{
    // A NaN or out-of-range value from QML (e.g. a map mid-animation) must
    // not reach GeoMath or the query builder.
    if (!std::isfinite(lat) || !std::isfinite(lon)
        || lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) {
        return;
    }

    // The centre snaps to a ~1.1 km grid, so a short pan followed by "Search
    // here" would otherwise re-send an identical query. Skip it when the
    // circle is already covered or the same key was answered recently.
    const GeoMath::Snapped s = QueryPolicy::snapCentre(lat, lon);
    const QueryKey key = QueryPolicy::keyFor(s, radiusMetres());
    const bool answeredRecently = (key == m_lastAnsweredKey)
            && m_lastAnsweredKeyMs >= 0
            && (nowMonotonicMs() - m_lastAnsweredKeyMs) < QueryPolicy::kSameKeyRepeatMs;
    const bool covered = QueryPolicy::circleCovered(lat, lon, radiusMetres(),
                                                    m_freshAreas, nowUtc());
    const bool wantQuery = !covered && !answeredRecently;

    // A tap that will be refused must change nothing the user cannot see:
    // startQuery() refuses before it reads the centre, so call it with the
    // centre unmoved and return before anything is persisted or repainted.
    if (wantQuery && QueryPolicy::decideManual(contextNow()) != QueryPolicy::Requery) {
        startQuery(true);
        return;                       // nothing persisted, no cache repaint
    }

    setCentre(lat, lon, Manual, true);
    loadFromCache();
    if (wantQuery) {
        startQuery(true);             // trigger point 5
    }

    // Latch the decision taken above so that it can be reported. When both
    // suppressors are true, `covered` wins: it is the broader, longer-lived
    // fact. The same-key window is QueryPolicy::kSameKeyRepeatMs.
    //
    // This runs last so that an observer woken by lastManualOutcomeChanged()
    // sees the new centre and state, not the old ones.
    if (!wantQuery) {
        noteManualOutcome(covered ? ManualDeclinedCovered
                                  : ManualDeclinedAnsweredRecently);
    }
    // A decline is not a refusal: the centre moved and the cache repainted,
    // no request was spent, no floor is stamped and no error is set.
}

void SearchController::followDevice()
{
    if (m_centreMode == FollowDevice) {
        return;
    }
    m_centreMode = FollowDevice;
    if (m_settings) {
        m_settings->setLastCentreManual(false);
    }
    if (m_model) {
        m_model->clearDeviceReference();
    }
    emit centreChanged();
    // Reuse the last fix received through onFixAccepted; with none, just
    // switch mode and wait for the next fix.
    if (m_hasLastFix) {
        setCentre(m_lastFixLat, m_lastFixLon, FollowDevice, true);
        loadFromCache();
        // An automatic query never cancels a manual one. While the client is
        // busy the coverage check is deferred, not skipped: the flag is armed
        // and it runs once after the in-flight reply completes. Everything
        // above this line is not deferred.
        if (m_client && m_client->busy()) {
            m_coverageCheckPending = true;
            return;
        }
        evaluateCoverage();
    }
}

void SearchController::widenRadius()
{
    if (!m_settings) {
        return;
    }
    // The next option up, clamped at the maximum.
    const int current = m_settings->radiusMetres();
    int next = current;
    if (current < 1000)      next = 1000;
    else if (current < 2000) next = 2000;
    else if (current < 5000) next = 5000;
    else                     next = QueryPolicy::kMaxRadiusMetres;
    if (next == current) {
        return;
    }
    m_settings->setRadiusMetres(next);   // -> onRadiusChanged()
}

void SearchController::onRadiusChanged()
{
    emit radiusChanged();
    if (!m_hasCentre) {
        return;
    }
    loadFromCache();
    // Via the coverage check: a radius the cache already holds fresh results
    // for must not cost an Overpass request, or flipping the radius back and
    // forth spends the fair-use allowance.
    evaluateCoverage();
}

// ---- lifecycle ---------------------------------------------------------

void SearchController::start()
{
    // Runs once per process, from the constructor's queued self-post. It
    // never starts a query itself; the first Overpass request comes from
    // onFreshAreasLoaded -> evaluateCoverage.
    if (m_started) {
        return;
    }
    m_started = true;
    m_coverageCheckPending = true;

    // First, before the cache load: the worker is FIFO per emitter, so
    // freshAreasLoaded arrives before candidatesLoaded and a zero-row cache
    // never flashes NotSearched before the coverage decision is made.
    emit requestFreshAreas();

    const bool hasCentre = m_settings && m_settings->hasLastCentre();
    // A boolean; never the restored coordinate.
    qDiag("diag: start hasCentre=%d", hasCentre ? 1 : 0);

    if (hasCentre) {
        setCentre(m_settings->lastCentreLat(), m_settings->lastCentreLon(),
                  m_settings->lastCentreManual() ? Manual : FollowDevice, false);
        setState(LoadingCache);
        loadFromCache();
    } else {
        setState(AcquiringPosition);
    }
}

void SearchController::setApplicationActive(bool activeNow)
{
    const bool wasActive = m_appActive;
    m_appActive = activeNow;
    if (activeNow && !wasActive) {
        // Resume refreshes the coverage picture; it never queries by itself.
        // If a NotAllowed/Busy refusal left m_coverageCheckPending set, the
        // resulting freshAreasLoaded is what retries it.
        emit requestFreshAreas();
    }
}

void SearchController::loadFromCache()
{
    if (!m_hasCentre) {
        return;
    }
    m_pendingLoadId = m_nextRequestId++;
    // LoadingCache is not entered when rows are already on screen: it would
    // only flash "Loading saved results" over a full list. The repaint itself
    // still happens (a load id is allocated and requestCandidates emitted).
    if (m_state != Querying && !rowsOnScreen()) {
        setState(LoadingCache);
    }
    emit requestCandidates(m_pendingLoadId, m_centreLat, m_centreLon, radiusMetres());
}

// The Context the manual path uses: setManualCentre() and startQuery() both
// consult decideManual() through this, so they cannot disagree about the
// same tap. onFixAccepted() builds a fuller Context for the automatic path;
// a field added here should be considered there too.
QueryPolicy::Context SearchController::contextNow() const
{
    QueryPolicy::Context ctx;
    ctx.nowMonotonicMs = nowMonotonicMs();
    ctx.lastAutoQueryMonotonicMs = m_lastAutoQueryMs;
    ctx.lastManualQueryMonotonicMs = m_lastManualQueryMs;
    ctx.nowUtc = nowUtc();
    ctx.retryAvailableAtUtc = m_retryAvailableAtUtc;
    ctx.radiusM = radiusMetres();
    ctx.busy = m_client && m_client->busy();
    return ctx;
}

// ---- the one call site of OverpassClient::request() --------------------

bool SearchController::startQuery(bool manual)
{
    if (!m_client || !m_hasCentre) {
        // Nothing was decided (no predicate ran, no policy refused), so a
        // manual request drops any stale note instead of latching a reason.
        if (manual) {
            withdrawManualOutcome();
        }
        return false;                 // nothing to name yet
    }

    // Local hold: a local ingest fault says nothing about the server, so it
    // charges no backoff and shows no countdown. But the area stays
    // uncovered, and automatic triggers would otherwise re-query on every
    // event while the fault lasts, so automatic queries are held for
    // kLocalFaultHoldSec. Manual refresh is not held; the manual floor still
    // applies. Nothing is said here: the error already set stays as it is.
    if (!manual && localHoldActiveAt(nowUtc())) {
        return false;
    }

    const QueryPolicy::Context ctx = contextNow();

    if (manual && QueryPolicy::decideManual(ctx) != QueryPolicy::Requery) {
        // The latch distinguishes all three refusal cases; the state ladder
        // below deliberately does not (busy, and the floor with rows on
        // screen, change no state). Order: backoff, then busy, then floor.
        if (QueryPolicy::inBackoff(ctx)) {
            noteManualOutcome(ManualDeclinedPause);
            // In backoff: surface the countdown instead of spending a
            // request.
            setError(OverpassClient::RateLimited, m_retryAvailableAtUtc);
            setState(Error);
        } else if (ctx.busy) {
            // A query is already in flight and the state is already
            // Querying — nothing to rename, and deliberately no setState().
            noteManualOutcome(ManualDeclinedBusy);
        } else {
            // The floor. With rows on screen nothing else changes, so the
            // latch is the only observable.
            noteManualOutcome(ManualDeclinedFloor);
            if (!rowsOnScreen()) {
                // Inside the manual floor with nothing on screen:
                // NotSearched, whose "Search now" action succeeds once the
                // floor passes.
                setState(NotSearched);
            }
        }
        return false;
    }
    if (!manual && QueryPolicy::inBackoff(ctx)) {
        // An automatic query suppressed by backoff: re-assert the countdown
        // (the text is restored even if the banner had been dismissed).
        setError(OverpassClient::RateLimited, m_retryAvailableAtUtc);
        setState(Error);
        return false;
    }

    const GeoMath::Snapped snapped = QueryPolicy::snapCentre(m_centreLat, m_centreLon);
    const BBox box = QueryPolicy::queryBox(snapped, ctx.radiusM);
    if (!box.isValid()) {
        // setError() already speaks here; a note beside the error banner
        // would say the same thing twice.
        if (manual) {
            withdrawManualOutcome();
        }
        setError(OverpassClient::Internal, m_retryAvailableAtUtc);
        setState(Error);
        return false;
    }
    const QueryKey key = QueryPolicy::keyFor(snapped, ctx.radiusM);

    if (m_client->busy()) {
        if (m_client->currentKey() == key) {
            // Same fact as the `busy` arm above, reached by another route,
            // so it reports the same value.
            if (manual) {
                noteManualOutcome(ManualDeclinedBusy);
            }
            return false;              // dedup: same key, already running
        }
        m_client->cancel();            // different key: the old one is stale
    }

    if (!m_client->request(key, box)) {
        // Refused before a QNetworkRequest existed. Every refusal lands in
        // Error with a class derived from the verdict; nothing else about
        // the verdict crosses to QML.
        const NetworkPolicy::Verdict verdict = m_client->lastRefusal();
        const int cls = errorClassForVerdict(int(verdict));
        qint64 retryAt = m_retryAvailableAtUtc;
        if (cls == OverpassClient::RateLimited) {
            // Circuit breaker: the countdown is the policy's.
            const int wait = m_policy ? m_policy->secondsUntilOverpassSlot() : 0;
            retryAt = nowUtc() + qint64(qMax(0, wait));
        } else if (cls == OverpassClient::NotAllowed || cls == OverpassClient::Busy) {
            // Retried without user action on the next freshAreasLoaded
            // (resume) or busyChanged(false).
            m_coverageCheckPending = true;
        }
        // Two enums.
        qDiag("diag: query refused verdict=%d class=%d", int(verdict), int(cls));
        // setError() already speaks, and the diag line names the verdict.
        if (manual) {
            withdrawManualOutcome();
        }
        setError(cls, retryAt);
        setState(Error);
        return false;
    }

    m_inFlightKey = key;
    m_inFlightBox = box;
    m_inFlightRadius = ctx.radiusM;
    m_hasQueryRef = true;
    m_queryLat = m_centreLat;
    m_queryLon = m_centreLon;
    if (manual) {
        m_lastManualQueryMs = ctx.nowMonotonicMs;
    } else {
        m_lastAutoQueryMs = ctx.nowMonotonicMs;
    }
    // No clearError() here: an error is withdrawn only on evidence, and
    // issuing a request is not evidence. The error is cleared by
    // onTileHostAnswered(), onIngested() and clearAllData() only.
    //
    // A manual request that was issued latches ManualIssued; an automatic
    // one withdraws any standing note, since it has been overtaken. The
    // automatic path never latches a value, so the manual-outcome diag line
    // stays one per explicit manual action.
    if (manual) {
        noteManualOutcome(ManualIssued);
    } else {
        withdrawManualOutcome();
    }
    setState(Querying);
    return true;
}

void SearchController::refresh()
{
    if (!m_hasCentre) {
        return;
    }
    startQuery(true);                 // trigger point 1
}

void SearchController::cancel()
{
    if (m_client) {
        m_client->cancel();
    }
    if (m_state == Querying) {
        // A cancelled query has established nothing: NotSearched, never
        // Empty. This asks candidateCount() (unfiltered cache), not count():
        // if filters hide every cached row, the server has still been asked,
        // so the state is Ready. Do not unify this with rowsOnScreen(), which
        // asks about the filtered screen.
        setState(m_model && m_model->candidateCount() > 0 ? Ready : NotSearched);
    }
}

void SearchController::evaluateCoverage()
{
    if (!m_hasCentre) {
        return;
    }
    const bool covered = QueryPolicy::circleCovered(m_centreLat, m_centreLon, radiusMetres(),
                                                    m_freshAreas, nowUtc());
    bool issued = false;
    if (covered) {
        m_offlineResults = false;
        emit offlineResultsChanged();
    } else {
        issued = startQuery(false);   // trigger point 2
    }
    // Two booleans; never the centre, radius or areas.
    qDiag("diag: coverage evaluated covered=%d issued=%d", covered ? 1 : 0, issued ? 1 : 0);
}

void SearchController::consumePendingCoverageCheck()
{
    // Reached from onFreshAreasLoaded and from onClientBusyChanged when the
    // client just went idle. The flag is cleared before evaluating so that a
    // refused retry, which sets it again, cannot re-fire until the next
    // event. No timer. Not while backgrounded: the foreground gate would
    // refuse it; the check stays armed for the resume reload.
    if (!m_coverageCheckPending || !m_hasCentre || !m_client || m_client->busy()
        || !m_appActive) {
        return;
    }
    m_coverageCheckPending = false;
    evaluateCoverage();
}

// ---- position ----------------------------------------------------------

void SearchController::onFixAccepted(double lat, double lon, double accM, qint64 utc)
{
    Q_UNUSED(utc)
    // Remembered regardless of mode so followDevice() can re-centre without
    // asking the position service.
    m_hasLastFix = true;
    m_lastFixLat = lat;
    m_lastFixLon = lon;
    m_lastFixAccM = accM;

    if (m_centreMode != FollowDevice) {
        // Manual centre: a fix moves nothing -- not the centre, the sort or
        // the search. It only updates the detail page's "from you" distance.
        if (m_model) {
            m_model->setDeviceReference(lat, lon, accM);
        }
        return;
    }

    PositionSample s;
    s.lat = lat;
    s.lon = lon;
    s.accuracyM = accM;
    s.utc = utc;
    s.valid = true;

    QueryPolicy::Context ctx;
    ctx.nowMonotonicMs = nowMonotonicMs();
    ctx.lastAutoQueryMonotonicMs = m_lastAutoQueryMs;
    ctx.lastManualQueryMonotonicMs = m_lastManualQueryMs;
    ctx.lastLabelMonotonicMs = m_lastLabelMs;
    ctx.nowUtc = nowUtc();
    ctx.retryAvailableAtUtc = m_retryAvailableAtUtc;
    ctx.radiusM = radiusMetres();
    ctx.busy = m_client && m_client->busy();
    ctx.hasSortReference = m_hasSortRef;
    ctx.sortLat = m_sortLat;
    ctx.sortLon = m_sortLon;
    ctx.hasQueryReference = m_hasQueryRef;
    ctx.queryLat = m_queryLat;
    ctx.queryLon = m_queryLon;
    ctx.hasLabelReference = m_hasLabelRef;
    ctx.labelLat = m_labelLat;
    ctx.labelLon = m_labelLon;
    ctx.freshAreas = m_freshAreas;

    const bool firstCentre = !m_hasCentre;
    m_centreLat = lat;
    m_centreLon = lon;
    m_hasCentre = true;
    if (m_model) {
        m_model->setReferenceAccuracy(accM);
    }
    if (m_settings) {
        m_settings->setLastCentre(lat, lon, false);
    }
    if (firstCentre) {
        emit centreChanged();
    }

    const QueryPolicy::Decision decision = QueryPolicy::decideAuto(s, ctx);

    if (QueryPolicy::labelsNeedUpdate(s, ctx) && decision != QueryPolicy::Resort) {
        if (m_model) {
            m_model->updateReference(lat, lon, false);
        }
        m_hasLabelRef = true;
        m_labelLat = lat;
        m_labelLon = lon;
        m_lastLabelMs = ctx.nowMonotonicMs;
    }

    if (decision == QueryPolicy::Resort || decision == QueryPolicy::Requery) {
        if (m_listFlicking) {
            m_pendingResort = true;   // never re-sort under a finger
        } else {
            if (m_model) {
                m_model->updateReference(lat, lon, true);
            }
            m_hasSortRef = true;
            m_sortLat = lat;
            m_sortLon = lon;
            m_hasLabelRef = true;
            m_labelLat = lat;
            m_labelLon = lon;
            m_lastLabelMs = ctx.nowMonotonicMs;
            emit resultsChanged();
        }
    }

    if (decision == QueryPolicy::Requery) {
        loadFromCache();              // instant view from the cache first
        startQuery(false);            // trigger point 3
    } else if (firstCentre) {
        loadFromCache();
        evaluateCoverage();
    }
}

void SearchController::onPositionStatus(int positionState, int demand)
{
    m_lastPositionState = positionState;
    m_lastPositionDemand = demand;
    if (m_hasCentre) {
        return;                       // a centre exists: position state renames nothing
    }
    // Without a centre the position state is the search state.
    if (positionState == kPosUnavailable || positionState == kPosDisabled) {
        setState(NoPosition);
    } else if (positionState == kPosAcquiring || positionState == kPosFixed) {
        setState(AcquiringPosition);
    }
}

void SearchController::setListFlicking(bool flicking)
{
    if (m_listFlicking == flicking) {
        return;
    }
    m_listFlicking = flicking;
    if (!flicking) {
        applyPendingResort();
    }
}

void SearchController::applyPendingResort()
{
    if (!m_pendingResort || !m_hasCentre) {
        return;
    }
    m_pendingResort = false;
    if (m_model) {
        m_model->updateReference(m_centreLat, m_centreLon, true);
    }
    m_hasSortRef = true;
    m_sortLat = m_centreLat;
    m_sortLon = m_centreLon;
    emit resultsChanged();
}

// ---- worker results ----------------------------------------------------

void SearchController::onCandidatesLoaded(quint32 requestId, QVector<ToiletRecord> records,
                                          QVector<OpeningHours::RuleSet> hours, CacheMeta meta)
{
    // A superseded load is dropped, never painted over a newer one.
    if (requestId != m_pendingLoadId) {
        return;
    }
    if (m_model) {
        m_model->setCandidates(records, hours, meta.truncated);
        if (m_hasCentre) {
            m_model->updateReference(m_centreLat, m_centreLon, true);
        }
    }
    if (m_dataFetchedAtUtc != meta.newestFetchUtc) {
        m_dataFetchedAtUtc = meta.newestFetchUtc;
        emit dataFetchedAtChanged();
    }
    if (m_state != Querying) {
        if (!records.isEmpty()) {
            setState(Ready);
        } else if (m_lastErrorClass >= 0) {
            // A current error owns the placeholder; the cache merely
            // confirmed there is nothing to show beside it.
            setState(Error);
        } else if (QueryPolicy::circleCovered(m_centreLat, m_centreLon, radiusMetres(),
                                              m_freshAreas, nowUtc())) {
            // The only place that enters Empty: zero rows and fresh
            // coverage for this centre and radius, which only a valid
            // ingest can have produced.
            setState(Empty);
        } else {
            setState(NotSearched);
        }
    }
    emit resultsChanged();
}

void SearchController::onIngested(QueryKey key, int count, int dropped)
{
    Q_UNUSED(count)
    Q_UNUSED(dropped)
    if (key != m_inFlightKey) {
        return;                       // superseded ingest
    }
    // A success does not reset the backoff ladder (it decays after a quiet
    // period, see chargeBackoff()), but clears what the user sees. It also
    // proves any local fault is over, so the local hold goes too.
    m_localHoldUntilUtc = 0;
    clearError();
    if (m_offlineResults) {
        m_offlineResults = false;
        emit offlineResultsChanged();
    }
    emit requestFreshAreas();
    if (!m_hasCentre) {
        return;                       // nothing to show rows around
    }
    loadFromCache();
    setState(LoadingCache);
}

void SearchController::onIngestFailed(QueryKey key, int reason)
{
    if (key != m_inFlightKey) {
        return;
    }
    qCWarning(lcData, "SearchController: ingest failed, reason=%d", reason);

    // IngestError carries two different kinds of event; they must not be
    // reported as one.
    if (ingestReasonIsServerProvoked(reason)) {
        // The server answered with a body we cannot use. The transaction
        // rolled back, so whatever was on screen stays. BadResponse backs
        // off so such a server is not hammered. No Retry-After applies.
        const int secs = chargeBackoff(0);
        setError(OverpassClient::BadResponse, nowUtc() + qint64(secs));
        setState(m_model && m_model->count() > 0 ? Ready : Error);
        return;
    }

    // Local: the server said nothing. The backoff state is deliberately not
    // touched (this branch never calls chargeBackoff()), so a local fault
    // can never produce the "Too many requests" countdown, and a later real
    // server failure starts at the first schedule step. The existing retry
    // deadline is passed through unchanged, so none is invented.
    m_localHoldUntilUtc = nowUtc() + qint64(QueryPolicy::kLocalFaultHoldSec);
    setError(errorClassForLocalIngestReason(reason), m_retryAvailableAtUtc);
    setState(m_model && m_model->count() > 0 ? Ready : Error);
}

void SearchController::onFreshAreasLoaded(QVector<FetchedArea> areas)
{
    m_freshAreas = areas;             // always stored first
    consumePendingCoverageCheck();
}

void SearchController::onCacheCleared()
{
    if (m_model) {
        m_model->clear();
    }
    m_freshAreas.clear();
    // The same-key window remembers an answer the app no longer has, so it
    // dies with the cache (onAllCleared() funnels here).
    m_lastAnsweredKey.clear();
    m_lastAnsweredKeyMs = -1;
    m_dataFetchedAtUtc = 0;
    m_hasQueryRef = false;
    emit dataFetchedAtChanged();
    emit resultsChanged();
    // Coverage was just wiped, so nothing is earned: NotSearched with a
    // centre; otherwise whatever the position state says.
    setState(m_hasCentre ? NotSearched : stateForNoCentre());
}

void SearchController::onAllCleared()
{
    onCacheCleared();
    m_hasCentre = false;
    m_centreMode = FollowDevice;
    if (m_model) {
        m_model->clearDeviceReference();
    }
    m_centreLat = 0.0;
    m_centreLon = 0.0;
    m_hasSortRef = false;
    m_hasLabelRef = false;
    emit centreChanged();
    setState(stateForNoCentre());
}

void SearchController::onStatsLoaded(int recordCount, qint64 dbBytes, qint64 newestFetchUtc)
{
    emit statsReady(recordCount, dbBytes, newestFetchUtc);
}

// Counts every reset event. The count keys the QML-side notice
// ("reset:<n>"), so a second reset in one session shows a new note rather
// than a repeat of the one already dismissed. No early return, deliberately.
void SearchController::onDatabaseWasReset()
{
    ++m_storageResetCount;
    emit storageResetCountChanged();
}

// ---- network results ---------------------------------------------------

void SearchController::onQuerySucceeded(const QueryKey &key, const QByteArray &body, qint64 fetchedAtUtc)
{
    if (key != m_inFlightKey) {
        return;
    }
    // Remember which key the host answered, and when (monotonic). Stamped
    // here rather than in onIngested() because a local storage failure must
    // not reopen the question to the server. After the in-flight guard, so a
    // superseded answer cannot open the window.
    m_lastAnsweredKey = key;
    m_lastAnsweredKeyMs = nowMonotonicMs();
    // Parsing and storage happen on the worker thread.
    emit requestIngest(key, m_inFlightBox, m_inFlightRadius, body, fetchedAtUtc);
}

void SearchController::onQueryFailed(const QueryKey &key, OverpassClient::ErrorClass cls, int retryAfterSec)
{
    if (key != m_inFlightKey) {
        return;
    }
    if (cls == OverpassClient::Cancelled) {
        // A cancellation is not a failure, so no error is set. This path is
        // reached when the request is aborted under us (e.g. the foreground
        // gate closing; a user cancel suppresses its own failure signal).
        // Leave Querying as cancel() does and re-arm the coverage check, or
        // the UI would show "Searching..." forever.
        m_coverageCheckPending = true;
        if (m_state == Querying) {
            setState(m_model && m_model->candidateCount() > 0 ? Ready : NotSearched);
        }
        return;
    }

    if (QueryPolicy::backsOff(int(cls))) {
        // The backoff rule lives in chargeBackoff().
        const int secs = chargeBackoff(retryAfterSec);
        setError(int(cls), nowUtc() + qint64(secs));
    } else {
        // NoRoute / Dns / Tls: no backoff, no auto-retry. The ladder is left
        // alone: going offline is not evidence the host stopped refusing.
        // Cached rows stay on screen and the banner offers Retry.
        setError(int(cls), 0);
    }

    if (!m_offlineResults) {
        m_offlineResults = true;
        emit offlineResultsChanged();
    }
    // An error never blanks results that are already displayed.
    setState(m_model && m_model->count() > 0 ? Ready : Error);
}

void SearchController::onClientBusyChanged()
{
    emit busyChanged();
    // The client has just become idle. Guarded on state != Querying because
    // OverpassClient emits busyChanged() before succeeded()/failed(), and
    // also from cancel() for a superseded key; re-evaluating then would issue
    // a second request. The flag survives to the next freshAreasLoaded.
    if (m_client && !m_client->busy() && m_state != Querying) {
        consumePendingCoverageCheck();
    }
}

// ---- clock / maintenance ----------------------------------------------

void SearchController::setNowUtc(qint64 utc)
{
    if (m_model) {
        m_model->setNow(utc);
    }
    // The retry text is computed on read, so this emit is the countdown:
    // one signal per minute while a pause is in force. The deadline is
    // zeroed once it passes, which inBackoff already treats the same way.
    if (m_retryAvailableAtUtc > 0) {
        if (utc >= m_retryAvailableAtUtc) {
            m_retryAvailableAtUtc = 0;
        }
        emit retryChanged();
    }
    // Waiting for a position while no page holds demand, so nothing will
    // arrive. Rides the existing minute tick and fires at most once.
    if (!m_diagNoDemandReported && m_state == AcquiringPosition && m_lastPositionDemand == 0) {
        m_diagNoDemandReported = true;
        qDiag("diag: acquiring position with no demand");
    }
}

void SearchController::clearCache()
{
    // The note was about saved data; wiping the cache withdraws it. No diag
    // line: this is not a manual search action.
    withdrawManualOutcome();
    emit requestClearCache();
}

void SearchController::clearAllData()
{
    // The settings half runs here on the GUI thread, because QSettings is
    // GUI-thread-owned; the database half is the worker's.
    //
    // Stop any search and drop the centre first: resetAll() emits
    // radiusMetresChanged, and with a centre still set onRadiusChanged()
    // would start a new query at the old location, whose reply could put
    // location data back into the cache. Clearing m_inFlightKey makes any
    // queued ingest a superseded one. onAllCleared() completes the reset.
    cancel();
    m_inFlightKey.clear();
    m_coverageCheckPending = false;
    m_hasCentre = false;
    emit requestClearAll();
    if (m_settings) {
        m_settings->resetAll();
        m_settings->sync();
    }
    if (m_model) {
        m_model->clearFilters();
    }
    // The user wiping their state resets the ladder outright, and the
    // pause's reference point and the local hold go with it.
    m_consecutiveFailures = 0;
    m_lastBackoffEndMonotonicMs = -1;
    m_localHoldUntilUtc = 0;
    // The deadline is zeroed by clearError(), not beside it: zeroing it here
    // too would let clearError()'s early-out swallow retryChanged() and leave
    // QML showing a countdown for a deadline that no longer exists.
    clearError();
    // Clearing everything withdraws the note too. No diag line.
    withdrawManualOutcome();
}

void SearchController::requestStats()
{
    emit requestStatsFromWorker();
}
