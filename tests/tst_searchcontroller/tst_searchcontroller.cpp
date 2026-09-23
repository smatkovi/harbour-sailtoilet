// SearchController: the startup handshake, terminal states, the QML-callable
// surface, error texts, the diagnostic log gate, and when a search is sent.
//
// Most tests connect no storage worker: its result signals are delivered by
// name through the controller's private slots, for deterministic ordering.
// The end-to-end tests at the bottom use the real StorageWorker on a thread.
//
// initTestCase() points the application HTTP proxy at a local server that
// accepts and never answers, so an admitted request stays pending and nothing
// leaves the machine. "Requests issued" is NetworkAccess::requestCount().

#include <QtTest>
#include <QCoreApplication>
#include <QHostAddress>
#include <QMetaEnum>
#include <QMetaMethod>
#include <QMetaObject>
#include <QNetworkProxy>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegExp>
#include <QSet>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>
#include <QUrl>

#include "app/AppSettings.h"
#include "app/Logging.h"
#include "data/StorageWorker.h"
#include "data/ToiletStore.h"
#include "net/Endpoints.h"
#include "net/NetworkAccess.h"
#include "net/NetworkPolicy.h"
#include "overpass/OverpassClient.h"
#include "overpass/OverpassQuery.h"
#include "search/QueryPolicy.h"
#include "search/SearchController.h"
#include "qmlsurface/QmlSurfaceAllowlist.h"
#include "search/ToiletListModel.h"
#include "support/BakedPaths.h"   // guards the baked source path
#include "support/TestWiring.h"

namespace {

const double kLat = 52.5200;   // Berlin
const double kLon = 13.4050;

// PositionService's State values. SearchController.cpp hardcodes them (it
// does not include PositionService.h); tst_positionservice checks this same
// table against the real enum.
struct PosState { const char *name; int value; };
const PosState kPositionStates[] = {
    { "Idle",        0 },
    { "Acquiring",   1 },
    { "Fixed",       2 },
    { "Unavailable", 3 },
    { "Disabled",    4 },
};
const int kPositionStateCount = int(sizeof(kPositionStates) / sizeof(kPositionStates[0]));

int posValue(const char *name)
{
    for (int i = 0; i < kPositionStateCount; ++i) {
        if (qstrcmp(kPositionStates[i].name, name) == 0) return kPositionStates[i].value;
    }
    return -1;
}

} // namespace

// A proxy that accepts every connection and never writes a byte. QNAM sends
// CONNECT for an https URL and then waits for a reply that never comes, so
// the request is admitted, real and abortable, and no traffic leaves.
class SilentProxy : public QObject
{
    Q_OBJECT
public:
    SilentProxy() {
        connect(&m_server, SIGNAL(newConnection()), this, SLOT(onNew()));
    }
    bool start() { return m_server.listen(QHostAddress::LocalHost, 0); }
    quint16 port() const { return m_server.serverPort(); }
    void dropAll() {
        for (int i = 0; i < m_socks.size(); ++i) {
            if (m_socks.at(i)) { m_socks.at(i)->abort(); m_socks.at(i)->deleteLater(); }
        }
        m_socks.clear();
    }
private slots:
    void onNew() {
        while (m_server.hasPendingConnections()) {
            m_socks.append(m_server.nextPendingConnection());
        }
    }
private:
    QTcpServer m_server;
    QList<QPointer<QTcpSocket> > m_socks;
};

namespace {

// ---- message capture for the diagnostic log category ----------------------
QtMessageHandler g_previousHandler = nullptr;
QStringList g_diagMessages;
QStringList g_otherSailtoiletMessages;

void captureHandler(QtMsgType type, const QMessageLogContext &ctx, const QString &msg)
{
    const QByteArray cat(ctx.category ? ctx.category : "");
    if (cat == "sailtoilet.diag") {
        g_diagMessages << msg;
    } else if (cat.startsWith("sailtoilet.")) {
        g_otherSailtoiletMessages << msg;
    }
    if (g_previousHandler) {
        g_previousHandler(type, ctx, msg);
    }
}

ToiletRecord recordAt(qint64 id, double lat, double lon)
{
    ToiletRecord r;
    r.osmType = QStringLiteral("node");
    r.osmId = id;
    r.lat = lat;
    r.lon = lon;
    r.fetchedAtUtc = QDateTime::currentMSecsSinceEpoch() / 1000;
    return r;
}

// A fresh fetched_area row whose box contains the radius circle around
// (lat, lon), as the transmitted query box for that centre does.
FetchedArea coveringArea(double lat, double lon, int radiusM)
{
    FetchedArea a;
    const GeoMath::Snapped s = QueryPolicy::snapCentre(lat, lon);
    a.areaKey = QueryPolicy::keyFor(s, radiusM);
    a.box = QueryPolicy::queryBox(s, radiusM);
    a.radiusM = radiusM;
    a.fetchedAtUtc = QDateTime::currentMSecsSinceEpoch() / 1000;
    a.elementCount = 0;
    return a;
}

QueryKey keyFor(double lat, double lon, int radiusM)
{
    return QueryPolicy::keyFor(QueryPolicy::snapCentre(lat, lon), radiusM);
}

// A well-formed Overpass answer with no elements, for tests that only care
// that the host answered.
const char kEmptyOverpassBody[] = "{\"version\":0.6,\"elements\":[]}";

// Ranks retryWaitText() so a countdown can be checked: "" -> 0, the
// sub-minute phrase -> 1, "Retry in N minute(s)" -> N + 1.
int waitRank(const QString &t)
{
    if (t.isEmpty()) {
        return 0;
    }
    QRegExp digits(QStringLiteral("(\\d+)"));
    if (digits.indexIn(t) < 0) {
        return 1;                     // the digit-free sub-minute phrase
    }
    return digits.cap(1).toInt() + 1;
}

// The object graph AppGraph builds, minus PositionService and minus the
// worker unless one is given.
struct Rig {
    QObject owner;
    AppSettings *settings;
    ToiletListModel *model;
    NetworkAccess *net;
    OverpassClient *client;
    SearchController *ctrl;
    QSignalSpy *freshSpy;
    QSignalSpy *candSpy;
    QSignalSpy *stateSpy;

    Rig(bool withCentre, bool gateOpen, bool autoStart, StorageWorker *worker = nullptr)
        : ctrl(nullptr), freshSpy(nullptr), candSpy(nullptr), stateSpy(nullptr)
    {
        settings = new AppSettings(&owner);
        settings->resetAll();                     // the settings file persists across tests
        if (withCentre) {
            settings->setLastCentre(kLat, kLon, false);
        }
        model = new ToiletListModel(&owner);
        net = new NetworkAccess(QStringLiteral("tst/1"), QString(), &owner);
        net->setNetworkAllowed(gateOpen);
        client = new OverpassClient(net, &owner);
        ctrl = new SearchController(settings, model, worker, client, net->policy(), autoStart, &owner);
        freshSpy = new QSignalSpy(ctrl, SIGNAL(requestFreshAreas()));
        TST_VERIFY_SPY_P(freshSpy);
        candSpy = new QSignalSpy(ctrl, SIGNAL(requestCandidates(quint32,double,double,int)));
        TST_VERIFY_SPY_P(candSpy);
        stateSpy = new QSignalSpy(ctrl, SIGNAL(stateChanged()));
        TST_VERIFY_SPY_P(stateSpy);
    }
    ~Rig() {
        // Abort any pending reply before the QNAM goes.
        client->cancel();
        net->abortAll();
        delete stateSpy;
        delete candSpy;
        delete freshSpy;
    }

    int radius() const { return settings->radiusMetres(); }
    quint32 pendingLoadId() const {
        return candSpy->isEmpty() ? 0u : candSpy->last().at(0).toUInt();
    }

    // ---- the private slots, reached as AppGraph / the worker do ------------
    bool start() { return QMetaObject::invokeMethod(ctrl, "start", Qt::DirectConnection); }
    bool freshAreas(const QVector<FetchedArea> &areas) {
        return QMetaObject::invokeMethod(ctrl, "onFreshAreasLoaded", Qt::DirectConnection,
                                         Q_ARG(QVector<FetchedArea>, areas));
    }
    bool candidates(quint32 id, const QVector<ToiletRecord> &rows) {
        QVector<OpeningHours::RuleSet> hours;
        for (int i = 0; i < rows.size(); ++i) hours.append(OpeningHours::RuleSet());
        CacheMeta meta;
        meta.candidateCount = rows.size();
        return QMetaObject::invokeMethod(ctrl, "onCandidatesLoaded", Qt::DirectConnection,
                                         Q_ARG(quint32, id),
                                         Q_ARG(QVector<ToiletRecord>, rows),
                                         Q_ARG(QVector<OpeningHours::RuleSet>, hours),
                                         Q_ARG(CacheMeta, meta));
    }
    bool positionStatus(int state, int demand) {
        return QMetaObject::invokeMethod(ctrl, "onPositionStatus", Qt::DirectConnection,
                                         Q_ARG(int, state), Q_ARG(int, demand));
    }
    bool queryFailed(const QueryKey &key, OverpassClient::ErrorClass cls, int retryAfter) {
        return QMetaObject::invokeMethod(ctrl, "onQueryFailed", Qt::DirectConnection,
                                         Q_ARG(QueryKey, key),
                                         Q_ARG(OverpassClient::ErrorClass, cls),
                                         Q_ARG(int, retryAfter));
    }
    bool ingested(const QueryKey &key, int count, int dropped) {
        return QMetaObject::invokeMethod(ctrl, "onIngested", Qt::DirectConnection,
                                         Q_ARG(QueryKey, key), Q_ARG(int, count),
                                         Q_ARG(int, dropped));
    }
    bool ingestFailed(const QueryKey &key, int reason) {
        return QMetaObject::invokeMethod(ctrl, "onIngestFailed", Qt::DirectConnection,
                                         Q_ARG(QueryKey, key), Q_ARG(int, reason));
    }
    bool querySucceeded(const QueryKey &key, const QByteArray &body) {
        return QMetaObject::invokeMethod(ctrl, "onQuerySucceeded", Qt::DirectConnection,
                                         Q_ARG(QueryKey, key), Q_ARG(QByteArray, body),
                                         Q_ARG(qint64, QDateTime::currentMSecsSinceEpoch() / 1000));
    }
    bool applicationActive(bool on) {
        return QMetaObject::invokeMethod(ctrl, "setApplicationActive", Qt::DirectConnection,
                                         Q_ARG(bool, on));
    }
};

} // namespace

class tst_searchcontroller : public QObject
{
    Q_OBJECT

private slots:
    void qmlSurfaceIsExactlyTheAllowlist();

    void initTestCase();
    void cleanup();

    // ---- startup handshake --------------------------------------------
    void autoStartRunsOnFirstLoopTurn();
    void noAutoStartStaysIdle();
    void persistedCentreOrdersFreshAreasBeforeCandidatesInsideStart();
    void noCentreIsAcquiringPositionAfterOneTurn();
    void startTwiceRunsOnce();
    void startOriginatesNoRequest();
    void gateClosedLaunchAdmitsZeroRequests();
    void pendingRetryFiresOncePerFreshAreasEvent();
    void pendingRetryFiresOncePerBusyChangedEvent();
    void freshCoverageAtLaunchIssuesNothing();
    void resumeRequestsFreshAreasAndNothingElse();

    // ---- QML-callable surface -------------------------------------------
    void qmlCallableSurfaceIsExactlyTheAllowlist();
    void startIsAPrivateSlotReachableByName();
    void appGraphStringSignaturesExist();
    void noVerdictNumberInAnyMetaObject();

    // ---- terminal states ------------------------------------------------
    void stateEnumHasExactlyNineNamedValues();
    void everyStateIsReachable();
    void emptyIsEarnedOnlyWithFreshCoverage();
    void cacheReadAloneNeverReachesEmpty();
    void allDroppedIngestLandsInErrorNeverEmpty();
    void cancelWithNoRowsIsNotSearched();
    void anAbortMidQueryLeavesQueryingAndRetriesOnResume();
    void backgroundingMidQueryLetsTheSearchFinish();
    void mapCentreSearchCarriesTheDeviceDistanceOnlyInManualMode();
    void dismissErrorWithNoRowsIsNotSearchedAndKeepsBackoff();

    // ---- clearing "No connection" when a tile is served -----------------
    void onTileHostAnsweredIsAPrivateSlotReachableByName();
    void appGraphConnectsTheTileHostEvidenceToThisSlot();
    void aNetworkServedTileWithdrawsTheNoConnectionClaim();
    void theClearedClassesAreExactlyTheNoConnectionSentence();
    void everyClassThisSlotClearsIsOneThatDoesNotBackOff();
    void aTileReplyCannotDiscardAnOverpassCountdown();
    void aTileReplyCannotDecayTheOverpassLadder();
    void dismissErrorIsByteIdenticalAfterTheStateHelperRefactor();
    void theNoConnectionSentenceIsOneSentence();

    // ---- when the error must persist ------------------------------------
    void theErrorSurvivesIssuingAQuery();
    void theQueryPathNeverZeroesARetryDeadline();
    void refusalLandsInErrorWithMappedClass();
    void circuitOpenLandsInRateLimitedWithCountdown();
    void autoQueryInBackoffReassertsCountdown();
    void manualInsideFloorWithNoRowsIsNotSearched();
    void invalidBoxExitIsDefenceInDepth();
    void positionStatusWithoutCentreDrivesState();
    void positionStatusWithCentreChangesNothing();
    void positionStateNumbersArePinned();

    // ---- ingest-failure scope -------------------------------------------
    void ingestReasonNumbersArePinned();
    void localIngestFaultClassAndText_data();
    void localIngestFaultClassAndText();
    void serverIngestFaultsStillBackOffAndRefuseBothPaths_data();
    void serverIngestFaultsStillBackOffAndRefuseBothPaths();
    void manualRefreshIsNotHeldByALocalFault();
    void automaticQueriesAreHeldForTheLocalHold();
    void pendingCoverageRetryIsHeldByTheLocalHold();
    void localFaultLeavesTheFirstScheduleStepForARealServerFailure();
    void successfulIngestClearsTheLocalHold();
    void clearAllDataClearsTheLocalHold();

    // ---- the manual refresh bound ---------------------------------------
    void manualFloorStampsOnlyIssuedRequests();
    void manualTapWhileBusyNeitherIssuesNorCancels();
    void refreshAtTheManualFloorBoundary();
    void sixtyFirstManualQueryInAnHourIsRateLimited();

    void cancelWithAllRowsFilteredOutIsReadyNotNotSearched();

    // ---- an automatic query never cancels a manual one ------------------
    void followDeviceWhileBusyDefersCoverageUntilReplyCompletes();
    void followDeviceWhileBusyIssuesNothingWhenFixIsCovered();
    void followDeviceWhenIdleEvaluatesImmediately();
    void followDeviceWithoutFixOnlySwitchesMode();
    void followDeviceTwiceIsANoOp();
    // the same, when the manual reply then fails or is cancelled
    void followDeviceWhileBusySurvivesAFailedReplyAndRetriesOnce();
    void followDeviceWhileBusySurvivesAUserCancelAndRetriesOnce();
    void followDeviceWhileBusyIsVisiblyRefusedWhenTheRetryLandsInBackoff();

    // ---- error texts ----------------------------------------------------
    void everyErrorTextIsAuditedNotEyeballed();

    // ---- the retry countdown --------------------------------------------
    void theRetryDeadlineIsCppOnlyAndTheTwoFiguresAreProperties();
    void retryWaitTextIsAuditedInItsOwnRight();
    void theMinuteTickIsTheCountdownAndTheDeadlineIsSpent();
    void dismissingTheBannerKeepsTheFairUseCommitment();

    // ---- the backoff ladder ---------------------------------------------
    void successThenRefusalRepeatedChargesSixtyOneTwentyThreeHundred();
    void theLadderDecaysOnlyAfterAQuietPeriodOnTheMonotonicClock();
    void theServerProvokedIngestChargeRunsTheDecayAndRecordsItsPauseEnd();

    // ---- "Search here" is a centre change -------------------------------
    void aPanAndTapSessionIsBoundedByTheGridNotByTheFloor();
    void coverageAloneDeclinesARepeatTap();
    void theSameKeyWindowCoversAFailedIngest();
    void theSameKeyWindowCoversWhatCoverageCannot();
    void theSameKeyWindowIsMonotonicNotWallClock();
    void refreshIsUntouchedByBothConsults();
    void aTapRefusedInBackoffPersistsNothing();
    void aDeclinedTapStampsNoFloor();

    // ---- the manual-outcome latch ---------------------------------------
    void theManualOutcomeSurfaceIsPinnedAgainstTheMetaObject();
    void aCoverageDeclineLatchesItsReasonAndSaysItEveryTime();
    void aDeclinedTapNotifiesItsOutcomeLastOfAll();
    void aSameKeyDeclineLatchesAnsweredRecentlyAndCoveredWinsATie();
    void theFloorWithRowsLatchesItsReasonAndStillRenamesNothing();
    void anIssuedRequestLatchesOrWithdrawsByWhoAskedForIt();
    void theWithdrawalSetIsClosedAtSix();
    void aDeclinedTapLatchesItsReasonAndSTILLStampsNoFloor();
    void noAutomaticPathEverLatchesAManualOutcome();

    // ---- LoadingCache is not entered over rows ---------------------------
    void aCacheRepaintUnderRowsDoesNotEnterLoadingCache();
    void aCacheRepaintOnABareScreenStillEntersLoadingCache();

    // ---- storage-reset notice -------------------------------------------
    void freshControllerClaimsNoStorageReset();              // no over-claiming
    void everyDatabaseResetIsCountedAndNotified();           // no under-claiming

    // ---- diagnostic log gate --------------------------------------------
    void diagGateIsAcppBooleanNotALoggingRule();
    void diagChildScenario();                             // run by the re-exec below
    void diagGateEnabledInReexecutedChild();

    // ---- end to end through the real worker ----------------------------
    void endToEndEmptyIsEarnedByAGenuineEmptyAnswer();
    void endToEndAllDroppedAnswerIsAnErrorNotEmpty();

private:
    // Drives a rig to an admitted request and returns the in-flight key.
    QueryKey admitOne(Rig &rig);

    SilentProxy m_proxy;
};

void tst_searchcontroller::initTestCase()
{
    TST_INSTALL_WIRING_MESSAGE_HANDLER();
    // One test reads src/app/AppGraph.cpp via SAILTOILET_SRC_ROOT; it must
    // be this tree's root.
    TST_VERIFY_BAKED_DIR(SAILTOILET_SRC_ROOT, "");
    QVERIFY2(m_proxy.start(), "could not listen on 127.0.0.1 -- the silent proxy is required");
    QNetworkProxy::setApplicationProxy(
        QNetworkProxy(QNetworkProxy::HttpProxy, QStringLiteral("127.0.0.1"), m_proxy.port()));
    StorageWorker::registerMetaTypes();
    qRegisterMetaType<OverpassClient::ErrorClass>("OverpassClient::ErrorClass");
}

void tst_searchcontroller::cleanup()
{
    m_proxy.dropAll();
}

QueryKey tst_searchcontroller::admitOne(Rig &rig)
{
    // Gate open, no coverage: the first freshAreasLoaded after start()
    // issues the first request.
    const int before = rig.net->requestCount();
    rig.start();
    rig.freshAreas(QVector<FetchedArea>());
    if (rig.net->requestCount() != before + 1 || rig.ctrl->state() != SearchController::Querying) {
        return QueryKey();
    }
    return keyFor(kLat, kLon, rig.radius());
}

// Startup handshake

// Constructs the controller as AppGraph does (autoStart = true), spins the
// event loop one turn, and requires the handshake to have run: start() must
// never be left without a caller.
void tst_searchcontroller::autoStartRunsOnFirstLoopTurn()
{
    Rig rig(/*withCentre*/ false, /*gateOpen*/ false, /*autoStart*/ true);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Idle));   // t0: nothing yet
    QCOMPARE(rig.freshSpy->count(), 0);

    QCoreApplication::processEvents();                          // first loop turn

    QVERIFY2(rig.ctrl->state() != int(SearchController::Idle),
             "AC-9.4: SearchController::start() did not run on the first event-loop turn "
             "-- the constructor's self-post is missing (this is BUG-01 of 1.0.0)");
    QCOMPARE(rig.ctrl->state(), int(SearchController::AcquiringPosition));
    QCOMPARE(rig.freshSpy->count(), 1);
}

void tst_searchcontroller::noAutoStartStaysIdle()
{
    Rig rig(true, true, /*autoStart*/ false);
    QCoreApplication::processEvents();
    QTest::qWait(0);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Idle));
    QCOMPARE(rig.freshSpy->count(), 0);
    QCOMPARE(rig.candSpy->count(), 0);
    QCOMPARE(rig.net->requestCount(), 0);
}

// Both worker requests happen synchronously inside start(), fresh areas
// first, before any positioning or network event, and the restored centre
// is not re-persisted.
void tst_searchcontroller::persistedCentreOrdersFreshAreasBeforeCandidatesInsideStart()
{
    Rig rig(true, false, false);
    QSignalSpy centreSpy(rig.settings, SIGNAL(lastCentreChanged()));
    TST_VERIFY_SPY(centreSpy);

    // Record the order in which the two requests are emitted.
    QStringList order;
    connect(rig.ctrl, &SearchController::requestFreshAreas, rig.ctrl, [&order]() { order << QStringLiteral("fresh"); });
    connect(rig.ctrl, &SearchController::requestCandidates, rig.ctrl,
            [&order](quint32, double, double, int) { order << QStringLiteral("cand"); });

    QVERIFY(rig.start());                                       // synchronous: no loop turn yet

    QCOMPARE(order, QStringList() << QStringLiteral("fresh") << QStringLiteral("cand"));
    QCOMPARE(rig.freshSpy->count(), 1);
    QCOMPARE(rig.candSpy->count(), 1);
    QCOMPARE(rig.ctrl->state(), int(SearchController::LoadingCache));
    QVERIFY(rig.ctrl->hasCentre());
    QCOMPARE(rig.ctrl->centreLat(), rig.settings->lastCentreLat());
    QCOMPARE(rig.ctrl->centreLon(), rig.settings->lastCentreLon());
    QCOMPARE(rig.candSpy->last().at(1).toDouble(), rig.ctrl->centreLat());
    QCOMPARE(rig.candSpy->last().at(2).toDouble(), rig.ctrl->centreLon());
    QCOMPARE(rig.candSpy->last().at(3).toInt(), rig.radius());
    // persist = false: restoring the centre wrote nothing back.
    QCOMPARE(centreSpy.count(), 0);
    QCOMPARE(rig.net->requestCount(), 0);
}

void tst_searchcontroller::noCentreIsAcquiringPositionAfterOneTurn()
{
    Rig rig(false, true, true);
    QCoreApplication::processEvents();
    QCOMPARE(rig.ctrl->state(), int(SearchController::AcquiringPosition));
    QVERIFY(!rig.ctrl->hasCentre());
    QCOMPARE(rig.candSpy->count(), 0);          // nothing to load without a centre
    QCOMPARE(rig.freshSpy->count(), 1);         // coverage picture still requested
    QCOMPARE(rig.net->requestCount(), 0);
}

void tst_searchcontroller::startTwiceRunsOnce()
{
    Rig rig(true, true, false);
    QVERIFY(rig.start());
    QVERIFY(rig.start());                       // resolves, but is a no-op
    QCOMPARE(rig.freshSpy->count(), 1);
    QCOMPARE(rig.candSpy->count(), 1);
    QCOMPARE(rig.stateSpy->count(), 1);         // Idle -> LoadingCache, once

    // And the queued self-post on top of a manual start() is still one run.
    Rig rig2(true, true, true);
    QVERIFY(rig2.start());
    QCoreApplication::processEvents();
    QCOMPARE(rig2.freshSpy->count(), 1);
    QCOMPARE(rig2.candSpy->count(), 1);
}

// start() issues no request, gate open or closed. The first request of a
// process comes from evaluateCoverage() after freshAreasLoaded, and only
// then.
void tst_searchcontroller::startOriginatesNoRequest()
{
    {
        Rig closed(true, false, false);
        QVERIFY(closed.start());
        QCOMPARE(closed.net->requestCount(), 0);
        QCOMPARE(closed.net->lastVerdict(), NetworkPolicy::Admitted);   // admit() never even ran
    }
    {
        Rig open(true, true, false);
        QVERIFY(open.start());
        QCOMPARE(open.net->requestCount(), 0);
        QCOMPARE(open.net->lastVerdict(), NetworkPolicy::Admitted);
        QVERIFY(!open.client->busy());
        QCOMPARE(open.ctrl->state(), int(SearchController::LoadingCache));

        // ...and the one event that does issue it.
        QVERIFY(open.freshAreas(QVector<FetchedArea>()));
        QCOMPARE(open.net->requestCount(), 1);
        QCOMPARE(open.ctrl->state(), int(SearchController::Querying));
        QVERIFY(open.client->busy());
        QCOMPARE(open.client->currentKey(), keyFor(kLat, kLon, open.radius()));
    }
}

// A gate-closed launch admits nothing and lands in Error/NotAllowed, with a
// coverage retry pending (observed through the retry in the next test).
void tst_searchcontroller::gateClosedLaunchAdmitsZeroRequests()
{
    Rig rig(true, false, true);
    QCoreApplication::processEvents();                          // start()
    QCOMPARE(rig.ctrl->state(), int(SearchController::LoadingCache));
    QVERIFY(rig.candidates(rig.pendingLoadId(), QVector<ToiletRecord>()));   // cache: 0 rows
    QCOMPARE(rig.ctrl->state(), int(SearchController::NotSearched));         // honest interim
    QVERIFY(rig.freshAreas(QVector<FetchedArea>()));                         // coverage: none

    QCOMPARE(rig.net->requestCount(), 0);
    QCOMPARE(rig.net->lastVerdict(), NetworkPolicy::GateClosed);
    QCOMPARE(rig.client->lastRefusal(), NetworkPolicy::GateClosed);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::NotAllowed));
    QVERIFY(!rig.ctrl->lastErrorText().isEmpty());
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));      // not a backoff
    QVERIFY(!rig.client->busy());

    // A cache answer arriving after the refusal keeps the Error placeholder,
    // never Empty.
    QVERIFY(rig.candidates(rig.pendingLoadId(), QVector<ToiletRecord>()));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
}

// A NotAllowed refusal, then the gate opens and a freshAreasLoaded (what
// resume produces) retries exactly once.
void tst_searchcontroller::pendingRetryFiresOncePerFreshAreasEvent()
{
    Rig rig(true, false, false);
    QVERIFY(rig.start());
    QVERIFY(rig.freshAreas(QVector<FetchedArea>()));
    QCOMPARE(rig.net->requestCount(), 0);
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::NotAllowed));

    // Gate still closed: another event re-refuses (0 admitted) and re-arms.
    QVERIFY(rig.freshAreas(QVector<FetchedArea>()));
    QCOMPARE(rig.net->requestCount(), 0);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));

    // The gate opens (AppGraph mirrors the application state into it) and
    // resume requests the coverage picture: the retry fires, once.
    rig.net->setNetworkAllowed(true);
    QVERIFY(rig.applicationActive(false));
    const int freshBefore = rig.freshSpy->count();
    QVERIFY(rig.applicationActive(true));
    QCOMPARE(rig.freshSpy->count(), freshBefore + 1);           // resume asks, nothing else
    QCOMPARE(rig.net->requestCount(), 0);                       // ...and issues nothing itself
    QVERIFY(rig.freshAreas(QVector<FetchedArea>()));
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    // The refusal survives the re-issue: it is withdrawn only by evidence
    // (onTileHostAnswered(), onIngested()) or by clearAllData(), not by
    // issuing a query.
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::NotAllowed));
    QVERIFY(!rig.ctrl->lastErrorText().isEmpty());

    // Further events with no new refusal: nothing more.
    QVERIFY(rig.freshAreas(QVector<FetchedArea>()));
    QCOMPARE(rig.net->requestCount(), 1);
    rig.ctrl->cancel();                                         // client idle, state NotSearched
    QVERIFY(!rig.client->busy());
    QCOMPARE(rig.ctrl->state(), int(SearchController::NotSearched));
    QVERIFY(rig.freshAreas(QVector<FetchedArea>()));
    QCOMPARE(rig.net->requestCount(), 1);
}

// A Busy refusal, then busyChanged(false) while the controller sits in Error
// retries once. (The consumer ignores busy->idle while still Querying, where
// a retry would double-issue.)
void tst_searchcontroller::pendingRetryFiresOncePerBusyChangedEvent()
{
    Rig rig(true, true, false);

    // Occupy the single Overpass slot with a reply the controller does not
    // own, so the controller's own request is refused ChannelBusy.
    QNetworkReply *occupant = rig.net->post(QUrl(QString::fromLatin1(Endpoints::kOverpassUrl)),
                                            NetworkPolicy::OverpassChannel, QByteArray("x"),
                                            OverpassQuery::maxResponseBytes(), OverpassQuery::timeoutMs());
    QVERIFY(occupant);
    QCOMPARE(rig.net->requestCount(), 1);

    QVERIFY(rig.start());
    QVERIFY(rig.freshAreas(QVector<FetchedArea>()));
    QCOMPARE(rig.net->requestCount(), 1);                       // refused, not admitted
    QCOMPARE(rig.client->lastRefusal(), NetworkPolicy::ChannelBusy);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::Busy));

    // Free the slot.
    occupant->abort();
    QCOMPARE(rig.net->policy()->inFlight(NetworkPolicy::OverpassChannel), 0);

    // Client busy -> idle while the controller is in Error: the retry fires.
    QVERIFY(rig.client->request(QStringLiteral("g:1:1:r500"), BBox(52.51, 13.39, 52.53, 13.41)));
    QCOMPARE(rig.net->requestCount(), 2);                       // the direct one
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error)); // busy=true consumed nothing
    rig.client->cancel();                                       // busyChanged(false)
    QCOMPARE(rig.net->requestCount(), 3);                       // exactly one controller retry
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    QCOMPARE(rig.client->currentKey(), keyFor(kLat, kLon, rig.radius()));

    // A further busy->idle with no new refusal: nothing more.
    rig.ctrl->cancel();                                         // emits while Querying: guarded
    QCOMPARE(rig.net->requestCount(), 3);
    QCOMPARE(rig.ctrl->state(), int(SearchController::NotSearched));
    QVERIFY(rig.client->request(QStringLiteral("g:1:1:r500"), BBox(52.51, 13.39, 52.53, 13.41)));
    rig.client->cancel();
    QCOMPARE(rig.net->requestCount(), 4);                       // only the direct one
    QCOMPARE(rig.ctrl->state(), int(SearchController::NotSearched));
}

void tst_searchcontroller::freshCoverageAtLaunchIssuesNothing()
{
    Rig rig(true, true, false);
    QVERIFY(rig.start());
    QVector<FetchedArea> areas;
    areas << coveringArea(kLat, kLon, rig.radius());
    QVERIFY(rig.freshAreas(areas));
    QCOMPARE(rig.net->requestCount(), 0);
    QVERIFY(!rig.ctrl->offlineResults());
    QCOMPARE(rig.ctrl->state(), int(SearchController::LoadingCache));   // still waiting for rows
    // Nothing later re-fires it either.
    QVERIFY(rig.freshAreas(areas));
    QCOMPARE(rig.net->requestCount(), 0);
}

// Resume re-requests the coverage picture and nothing else.
void tst_searchcontroller::resumeRequestsFreshAreasAndNothingElse()
{
    Rig rig(true, true, false);
    QVERIFY(rig.start());
    QVector<FetchedArea> areas;
    areas << coveringArea(kLat, kLon, rig.radius());
    QVERIFY(rig.freshAreas(areas));
    const int fresh = rig.freshSpy->count();
    const int cand = rig.candSpy->count();

    QVERIFY(rig.applicationActive(true));                       // already active: no-op
    QCOMPARE(rig.freshSpy->count(), fresh);
    QVERIFY(rig.applicationActive(false));
    QCOMPARE(rig.freshSpy->count(), fresh);
    QVERIFY(rig.applicationActive(true));
    QCOMPARE(rig.freshSpy->count(), fresh + 1);
    QCOMPARE(rig.candSpy->count(), cand);
    QCOMPARE(rig.net->requestCount(), 0);
    QVERIFY(rig.freshAreas(areas));                             // still covered: still nothing
    QCOMPARE(rig.net->requestCount(), 0);
}

// QML-callable surface

void tst_searchcontroller::qmlCallableSurfaceIsExactlyTheAllowlist()
{
    QSet<QByteArray> expected;
    expected << "refresh" << "cancel" << "setManualCentre" << "followDevice" << "widenRadius"
             << "dismissError" << "clearCache" << "clearAllData" << "requestStats" << "setListFlicking";

    const QMetaObject &mo = SearchController::staticMetaObject;
    QSet<QByteArray> actual;
    for (int i = mo.methodOffset(); i < mo.methodCount(); ++i) {
        const QMetaMethod m = mo.method(i);
        if (m.access() != QMetaMethod::Public) continue;
        if (m.methodType() != QMetaMethod::Slot && m.methodType() != QMetaMethod::Method) continue;
        actual.insert(m.name());
    }
    const QSet<QByteArray> extra = actual - expected;
    const QSet<QByteArray> missing = expected - actual;
    QStringList extraNames, missingNames;
    foreach (const QByteArray &n, extra) extraNames << QString::fromLatin1(n);
    foreach (const QByteArray &n, missing) missingNames << QString::fromLatin1(n);
    QVERIFY2(extra.isEmpty(),
             qPrintable(QStringLiteral("MIT-INP-09: QML can call method(s) not on the allowlist: ")
                        + extraNames.join(QStringLiteral(", "))));
    QVERIFY2(missing.isEmpty(),
             qPrintable(QStringLiteral("allowlisted method(s) missing from the meta-object: ")
                        + missingNames.join(QStringLiteral(", "))));
    QCOMPARE(actual.size(), expected.size());
}

void tst_searchcontroller::startIsAPrivateSlotReachableByName()
{
    const QMetaObject &mo = SearchController::staticMetaObject;
    const int idx = mo.indexOfSlot("start()");
    QVERIFY2(idx >= 0, "start() must remain a slot: the constructor's self-post resolves it BY NAME");
    QCOMPARE(mo.method(idx).access(), QMetaMethod::Private);
    QCOMPARE(mo.method(idx).methodType(), QMetaMethod::Slot);

    // The other by-name entry points are private too.
    const char *privateSlots[] = {
        "setNowUtc(qint64)", "setApplicationActive(bool)",
        "onFixAccepted(double,double,double,qint64)", "onPositionStatus(int,int)",
    };
    for (unsigned i = 0; i < sizeof(privateSlots) / sizeof(privateSlots[0]); ++i) {
        const int j = mo.indexOfSlot(privateSlots[i]);
        QVERIFY2(j >= 0, privateSlots[i]);
        QVERIFY2(mo.method(j).access() == QMetaMethod::Private, privateSlots[i]);
    }
    // And "start" is not a Q_INVOKABLE (methodType Method) under any signature.
    for (int i = mo.methodOffset(); i < mo.methodCount(); ++i) {
        if (mo.method(i).name() == "start") {
            QCOMPARE(mo.method(i).methodType(), QMetaMethod::Slot);
        }
    }
}

// AppGraph connects PositionService to the controller with string-based
// SIGNAL()/SLOT() forms. A signature typo there fails silently at runtime,
// so the exact normalised signatures are pinned here.
void tst_searchcontroller::appGraphStringSignaturesExist()
{
    const QMetaObject &mo = SearchController::staticMetaObject;
    QVERIFY(mo.indexOfMethod("onFixAccepted(double,double,double,qint64)") >= 0);
    QVERIFY(mo.indexOfMethod("onPositionStatus(int,int)") >= 0);
    QVERIFY(mo.indexOfMethod("setNowUtc(qint64)") >= 0);
    QVERIFY(mo.indexOfMethod("setApplicationActive(bool)") >= 0);

    // Test seams must be absent from the meta-object, not merely non-public:
    // a private slot would still be invokable by name.
    QVERIFY(mo.indexOfMethod("advanceTestClockSeconds(qint64)") < 0);
    // advanceTestMonotonicMs moves the clock the 10 s manual floor is
    // measured on.
    QVERIFY(mo.indexOfMethod("advanceTestMonotonicMs(qint64)") < 0);
    // localHoldActiveAt is a production predicate (used by startQuery()),
    // not a test seam; it is pinned here only so it never becomes a
    // QML-reachable meta-method.
    QVERIFY(mo.indexOfMethod("localHoldActiveAt(qint64)") < 0);

    // And they really are reachable by name with value arguments.
    Rig rig(false, false, false);
    QVERIFY(rig.start());
    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "onFixAccepted", Qt::DirectConnection,
                                      Q_ARG(double, kLat), Q_ARG(double, kLon), Q_ARG(double, 10.0),
                                      Q_ARG(qint64, QDateTime::currentMSecsSinceEpoch() / 1000)));
    QVERIFY(rig.ctrl->hasCentre());
    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "setNowUtc", Qt::DirectConnection,
                                      Q_ARG(qint64, QDateTime::currentMSecsSinceEpoch() / 1000)));
}

void tst_searchcontroller::noVerdictNumberInAnyMetaObject()
{
    const QMetaObject *mos[] = { &NetworkAccess::staticMetaObject, &OverpassClient::staticMetaObject,
                                 &SearchController::staticMetaObject };
    for (unsigned k = 0; k < sizeof(mos) / sizeof(mos[0]); ++k) {
        const QMetaObject &mo = *mos[k];
        QCOMPARE(mo.indexOfProperty("lastVerdict"), -1);
        QCOMPARE(mo.indexOfProperty("lastRefusal"), -1);
        QCOMPARE(mo.indexOfMethod("lastVerdict()"), -1);
        QCOMPARE(mo.indexOfMethod("lastRefusal()"), -1);
        for (int i = 0; i < mo.methodCount(); ++i) {
            const QByteArray n = mo.method(i).name();
            QVERIFY2(n != "lastVerdict" && n != "lastRefusal", mo.className());
        }
    }
    // The verdict enum itself is not a Q_ENUM anywhere either.
    QCOMPARE(NetworkAccess::staticMetaObject.indexOfEnumerator("Verdict"), -1);
    QCOMPARE(OverpassClient::staticMetaObject.indexOfEnumerator("Verdict"), -1);
}

// Terminal states

// Nine values, fixed names and numbers. Adding one must force someone to add
// its MainPage placeholder and CoverPage string.
void tst_searchcontroller::stateEnumHasExactlyNineNamedValues()
{
    const QMetaObject &mo = SearchController::staticMetaObject;
    const int idx = mo.indexOfEnumerator("State");
    QVERIFY(idx >= 0);
    const QMetaEnum e = mo.enumerator(idx);
    QCOMPARE(e.keyCount(), 9);
    struct Row { const char *name; int value; };
    const Row rows[] = {
        { "Idle", 0 }, { "AcquiringPosition", 1 }, { "LoadingCache", 2 }, { "Querying", 3 },
        { "Ready", 4 }, { "Empty", 5 }, { "Error", 6 }, { "NoPosition", 7 }, { "NotSearched", 8 },
    };
    for (int i = 0; i < 9; ++i) {
        QCOMPARE(QByteArray(e.key(i)), QByteArray(rows[i].name));
        QCOMPARE(e.value(i), rows[i].value);
        QCOMPARE(e.keyToValue(rows[i].name), rows[i].value);
    }
}

// Every value is produced by a reachable scenario. Idle is entry-only
// (before start(); never re-entered) and is counted from construction.
void tst_searchcontroller::everyStateIsReachable()
{
    QSet<int> seen;
    {
        Rig rig(false, false, false);
        seen << rig.ctrl->state();                              // Idle (entry-only)
        QVERIFY(rig.start());
        seen << rig.ctrl->state();                              // AcquiringPosition
        QVERIFY(rig.positionStatus(posValue("Unavailable"), 0));
        seen << rig.ctrl->state();                              // NoPosition
    }
    {
        Rig rig(true, true, false);
        QVERIFY(rig.start());
        seen << rig.ctrl->state();                              // LoadingCache
        QVERIFY(rig.candidates(rig.pendingLoadId(), QVector<ToiletRecord>()));
        seen << rig.ctrl->state();                              // NotSearched
        QVector<ToiletRecord> rows;
        rows << recordAt(1, kLat, kLon);
        QVERIFY(rig.candidates(rig.pendingLoadId(), rows));
        seen << rig.ctrl->state();                              // Ready
        QVERIFY(rig.freshAreas(QVector<FetchedArea>()));
        seen << rig.ctrl->state();                              // Querying
    }
    {
        Rig rig(true, true, false);
        QVERIFY(rig.start());
        QVector<FetchedArea> areas;
        areas << coveringArea(kLat, kLon, rig.radius());
        QVERIFY(rig.freshAreas(areas));
        QVERIFY(rig.candidates(rig.pendingLoadId(), QVector<ToiletRecord>()));
        seen << rig.ctrl->state();                              // Empty (earned)
    }
    {
        Rig rig(true, false, false);
        QVERIFY(rig.start());
        QVERIFY(rig.freshAreas(QVector<FetchedArea>()));
        seen << rig.ctrl->state();                              // Error
    }
    const QMetaEnum e = SearchController::staticMetaObject.enumerator(
                SearchController::staticMetaObject.indexOfEnumerator("State"));
    for (int i = 0; i < e.keyCount(); ++i) {
        QVERIFY2(seen.contains(e.value(i)), e.key(i));
    }
    QCOMPARE(seen.size(), 9);
}

// Zero rows with fresh coverage for (centre, radius) -> Empty; the same rows
// with coverage that is stale, elsewhere, or for a smaller radius ->
// NotSearched.
void tst_searchcontroller::emptyIsEarnedOnlyWithFreshCoverage()
{
    Rig rig(true, true, false);
    QVERIFY(rig.start());
    const int r = rig.radius();

    // Stale coverage (25 h old) does not count.
    QVector<FetchedArea> stale;
    stale << coveringArea(kLat, kLon, r);
    stale[0].fetchedAtUtc -= QueryPolicy::kFreshnessSeconds + 3600;
    QVERIFY(rig.freshAreas(stale));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));   // not covered -> asked
    rig.ctrl->cancel();
    QVERIFY(rig.candidates(rig.pendingLoadId(), QVector<ToiletRecord>()));
    QCOMPARE(rig.ctrl->state(), int(SearchController::NotSearched));

    // Fresh coverage somewhere else does not count.
    QVector<FetchedArea> elsewhere;
    elsewhere << coveringArea(48.85, 2.35, r);                  // Paris
    QVERIFY(rig.freshAreas(elsewhere));                         // flag consumed: no re-query
    QVERIFY(rig.candidates(rig.pendingLoadId(), QVector<ToiletRecord>()));
    QCOMPARE(rig.ctrl->state(), int(SearchController::NotSearched));

    // Fresh coverage for a smaller radius than the current one does not
    // count (the predicate is containment of the current circle).
    if (r > 500) {
        QVector<FetchedArea> smaller;
        smaller << coveringArea(kLat, kLon, 500);
        QVERIFY(rig.freshAreas(smaller));
        QVERIFY(rig.candidates(rig.pendingLoadId(), QVector<ToiletRecord>()));
        QCOMPARE(rig.ctrl->state(), int(SearchController::NotSearched));
    }

    // Fresh coverage for exactly this circle: earned.
    QVector<FetchedArea> here;
    here << coveringArea(kLat, kLon, r);
    QVERIFY(rig.freshAreas(here));
    QVERIFY(rig.candidates(rig.pendingLoadId(), QVector<ToiletRecord>()));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Empty));
    QCOMPARE(rig.net->requestCount(), 1);                       // only the very first one
}

// A cache read on its own, with no freshAreasLoaded, can never say "there is
// nothing here".
void tst_searchcontroller::cacheReadAloneNeverReachesEmpty()
{
    Rig rig(true, false, false);
    QVERIFY(rig.start());
    for (int i = 0; i < 3; ++i) {
        QVERIFY(rig.candidates(rig.pendingLoadId(), QVector<ToiletRecord>()));
        QVERIFY2(rig.ctrl->state() != int(SearchController::Empty),
                 "MIT-INP-10: Empty reached from a cache read with no fresh coverage");
        QCOMPARE(rig.ctrl->state(), int(SearchController::NotSearched));
    }
    // A stale request id is dropped outright, with no state change.
    const int before = rig.stateSpy->count();
    QVERIFY(rig.candidates(rig.pendingLoadId() + 1000, QVector<ToiletRecord>()));
    QCOMPARE(rig.stateSpy->count(), before);
}

// An all-dropped ingest is an Error with BadResponse (and its backoff), and
// the cache read that follows keeps it there.
void tst_searchcontroller::allDroppedIngestLandsInErrorNeverEmpty()
{
    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());

    const qint64 now = QDateTime::currentMSecsSinceEpoch() / 1000;
    QVERIFY(rig.ingestFailed(key, int(ToiletStore::AllElementsRejected)));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::BadResponse));
    QVERIFY(rig.ctrl->retryAvailableAtUtc() > now);             // backoff charged

    QVERIFY(rig.candidates(rig.pendingLoadId(), QVector<ToiletRecord>()));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));

    // A superseded key is ignored.
    const int before = rig.stateSpy->count();
    QVERIFY(rig.ingestFailed(QStringLiteral("g:0:0:r500"), int(ToiletStore::AllElementsRejected)));
    QCOMPARE(rig.stateSpy->count(), before);
}

void tst_searchcontroller::cancelWithNoRowsIsNotSearched()
{
    Rig rig(true, true, false);
    QVERIFY(!admitOne(rig).isEmpty());
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    rig.ctrl->cancel();
    QVERIFY(!rig.client->busy());
    QCOMPARE(rig.ctrl->state(), int(SearchController::NotSearched));

    // With rows on screen a cancel keeps them (Ready).
    Rig rig2(true, true, false);
    QVERIFY(rig2.start());
    QVector<ToiletRecord> rows;
    rows << recordAt(7, kLat, kLon);
    QVERIFY(rig2.candidates(rig2.pendingLoadId(), rows));
    QVERIFY(rig2.freshAreas(QVector<FetchedArea>()));
    QCOMPARE(rig2.ctrl->state(), int(SearchController::Querying));
    rig2.ctrl->cancel();
    QCOMPARE(rig2.ctrl->state(), int(SearchController::Ready));
}

void tst_searchcontroller::anAbortMidQueryLeavesQueryingAndRetriesOnResume()
{
    // A NetworkAccess abort (Cancelled) must not leave the page on
    // "Searching..." forever with nothing re-issuing the search. abortAll()
    // is used for shutdown and a proxy-auth challenge.
    Rig rig(true, true, false);
    QVERIFY(!admitOne(rig).isEmpty());
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    const int before = rig.net->requestCount();

    QVERIFY(rig.applicationActive(false));
    rig.net->setNetworkAllowed(false);
    QVERIFY(rig.client->busy());                  // the gate alone aborts nothing
    rig.net->abortAll();                          // aborts synchronously
    QCoreApplication::processEvents();
    QVERIFY(!rig.client->busy());
    QCOMPARE(rig.ctrl->state(), int(SearchController::NotSearched));
    QCOMPARE(rig.net->requestCount(), before);    // nothing while backgrounded

    // Back to the foreground: the resume's freshAreasLoaded retries it once.
    rig.net->setNetworkAllowed(true);
    const int freshBefore = rig.freshSpy->count();
    QVERIFY(rig.applicationActive(true));
    QCOMPARE(rig.freshSpy->count(), freshBefore + 1);
    QVERIFY(rig.freshAreas(QVector<FetchedArea>()));
    QCOMPARE(rig.net->requestCount(), before + 1);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
}

void tst_searchcontroller::mapCentreSearchCarriesTheDeviceDistanceOnlyInManualMode()
{
    // In a map-centre search the model gets the device reference only in
    // Manual mode, updates it with each fix, and drops it on followDevice().
    Rig rig(false, false, false);                   // gate closed: nothing issues
    QVERIFY(rig.start());
    const qint64 now = QDateTime::currentMSecsSinceEpoch() / 1000;
    auto fix = [&](double lat, double lon) {
        return QMetaObject::invokeMethod(rig.ctrl, "onFixAccepted", Qt::DirectConnection,
                                         Q_ARG(double, lat), Q_ARG(double, lon),
                                         Q_ARG(double, 10.0), Q_ARG(qint64, now));
    };
    QVERIFY(fix(kLat, kLon));
    QVector<ToiletRecord> rows;
    rows << recordAt(7, kLat + 0.005, kLon);
    QVERIFY(rig.candidates(rig.pendingLoadId(), rows));
    QCOMPARE(rig.model->count(), 1);
    // Following the device: one reference, no second distance.
    QCOMPARE(rig.model->get(0).value(QStringLiteral("hasDeviceDistance")).toBool(), false);

    rig.ctrl->setManualCentre(kLat + 0.01, kLon);
    QVERIFY(rig.ctrl->distancesFromMapCentre());
    QVariantMap m = rig.model->get(0);
    QCOMPARE(m.value(QStringLiteral("hasDeviceDistance")).toBool(), true);
    const double fromYou = m.value(QStringLiteral("deviceDistanceM")).toDouble();
    const double fromCentre = m.value(QStringLiteral("distanceM")).toDouble();
    QVERIFY2(qAbs(fromYou - fromCentre) < 5.0, "toilet is midway: both ~556 m");
    QVERIFY(fromYou > 500.0);

    // A fix in Manual mode moves only the "from you" distance.
    QVERIFY(fix(kLat + 0.005, kLon));
    m = rig.model->get(0);
    QVERIFY(m.value(QStringLiteral("deviceDistanceM")).toDouble() < 5.0);
    QVERIFY(qAbs(m.value(QStringLiteral("distanceM")).toDouble() - fromCentre) < 0.5);
    QVERIFY(rig.ctrl->distancesFromMapCentre());

    rig.ctrl->followDevice();
    QVERIFY(!rig.ctrl->distancesFromMapCentre());
    QCOMPARE(rig.model->get(0).value(QStringLiteral("hasDeviceDistance")).toBool(), false);
}

void tst_searchcontroller::dismissErrorWithNoRowsIsNotSearchedAndKeepsBackoff()
{
    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());
    QVERIFY(rig.queryFailed(key, OverpassClient::ServerError, 0));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
    const qint64 deadline = rig.ctrl->retryAvailableAtUtc();
    QVERIFY(deadline > 0);

    QSignalSpy errSpy(rig.ctrl, SIGNAL(errorChanged()));
    TST_VERIFY_SPY(errSpy);
    rig.ctrl->dismissError();
    QCOMPARE(errSpy.count(), 1);
    QCOMPARE(rig.ctrl->lastErrorClass(), -1);
    QVERIFY(rig.ctrl->lastErrorText().isEmpty());
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), deadline);        // fair-use commitment kept
    QCOMPARE(rig.ctrl->state(), int(SearchController::NotSearched));

    rig.ctrl->dismissError();                                   // idempotent
    QCOMPARE(errSpy.count(), 1);
}

// Each refusal verdict a real NetworkAccess can produce maps to the right
// error class.
void tst_searchcontroller::refusalLandsInErrorWithMappedClass()
{
    {   // GateClosed -> NotAllowed
        Rig rig(true, false, false);
        QVERIFY(rig.start());
        QVERIFY(rig.freshAreas(QVector<FetchedArea>()));
        QCOMPARE(rig.client->lastRefusal(), NetworkPolicy::GateClosed);
        QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
        QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::NotAllowed));
        QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));
    }
    {   // ChannelBusy -> Busy
        Rig rig(true, true, false);
        QNetworkReply *occupant = rig.net->post(QUrl(QString::fromLatin1(Endpoints::kOverpassUrl)),
                                                NetworkPolicy::OverpassChannel, QByteArray("x"),
                                                OverpassQuery::maxResponseBytes(), OverpassQuery::timeoutMs());
        QVERIFY(occupant);
        QVERIFY(rig.start());
        QVERIFY(rig.freshAreas(QVector<FetchedArea>()));
        QCOMPARE(rig.client->lastRefusal(), NetworkPolicy::ChannelBusy);
        QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
        QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::Busy));
        QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));
        occupant->abort();
    }
}

void tst_searchcontroller::circuitOpenLandsInRateLimitedWithCountdown()
{
    Rig rig(true, true, false);
    for (int i = 0; i < NetworkPolicy::overpassWindowLimit(); ++i) {
        rig.net->policy()->noteStarted(NetworkPolicy::OverpassChannel);
        rig.net->policy()->noteFinished(NetworkPolicy::OverpassChannel);
    }
    QVERIFY(rig.net->policy()->secondsUntilOverpassSlot() > 0);
    QVERIFY(rig.start());
    const qint64 now = QDateTime::currentMSecsSinceEpoch() / 1000;
    QVERIFY(rig.freshAreas(QVector<FetchedArea>()));
    QCOMPARE(rig.net->requestCount(), 0);
    QCOMPARE(rig.client->lastRefusal(), NetworkPolicy::CircuitOpen);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::RateLimited));
    QVERIFY(rig.ctrl->retryAvailableAtUtc() >= now + rig.net->policy()->secondsUntilOverpassSlot() - 1);
    // The countdown is retryWaitText(), not lastErrorText(); the error
    // sentence has no digits.
    QVERIFY2(!rig.ctrl->lastErrorText().contains(QRegExp(QStringLiteral("[0-9]"))),
             qPrintable(rig.ctrl->lastErrorText()));
    QVERIFY(rig.ctrl->retryPending());
    QVERIFY(!rig.ctrl->retryWaitText().isEmpty());
    QVERIFY(rig.ctrl->retryWaitText().contains(QRegExp(QStringLiteral("[0-9]+"))));
}

void tst_searchcontroller::autoQueryInBackoffReassertsCountdown()
{
    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());
    QVERIFY(rig.queryFailed(key, OverpassClient::ServerError, 0));
    const qint64 deadline = rig.ctrl->retryAvailableAtUtc();
    QVERIFY(deadline > 0);
    rig.ctrl->dismissError();                                   // text gone, deadline kept
    QVERIFY(rig.ctrl->lastErrorText().isEmpty());
    QCOMPARE(rig.ctrl->state(), int(SearchController::NotSearched));

    // A radius change is an automatic query: suppressed by the backoff, and
    // the countdown is re-asserted rather than staying silent.
    const int requests = rig.net->requestCount();
    rig.settings->setRadiusMetres(rig.radius() == 2000 ? 1000 : 2000);
    QCOMPARE(rig.net->requestCount(), requests);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::RateLimited));
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), deadline);
    QVERIFY(!rig.ctrl->lastErrorText().isEmpty());
}

void tst_searchcontroller::manualInsideFloorWithNoRowsIsNotSearched()
{
    Rig rig(true, true, false);
    QVERIFY(rig.start());
    QVERIFY(rig.freshAreas(QVector<FetchedArea>()));            // auto query admitted (1)
    rig.ctrl->cancel();
    rig.ctrl->setManualCentre(kLat + 0.05, kLon);               // manual query admitted (2)
    QCOMPARE(rig.net->requestCount(), 2);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    const QueryKey key = keyFor(kLat + 0.05, kLon, rig.radius());
    QCOMPARE(rig.client->currentKey(), key);

    // It fails without backoff (NoRoute): Error, and the client still holds
    // the reply until the controller drops it.
    QVERIFY(rig.queryFailed(key, OverpassClient::NoRoute, 0));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));
    rig.ctrl->cancel();                                         // state Error is not Querying: stays
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));

    // A manual refresh inside the 10 s floor, no rows, no backoff: the
    // honest state is NotSearched, not a silent nothing.
    rig.ctrl->refresh();
    QCOMPARE(rig.net->requestCount(), 2);
    QCOMPARE(rig.ctrl->state(), int(SearchController::NotSearched));

    // With rows on screen the same call changes nothing.
    QVector<ToiletRecord> rows;
    rows << recordAt(3, kLat + 0.05, kLon);
    QVERIFY(rig.candidates(rig.pendingLoadId(), rows));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Ready));
    rig.ctrl->refresh();
    QCOMPARE(rig.net->requestCount(), 2);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Ready));
}

// The manual refresh bound. The floor is on the monotonic clock, moved here
// by advanceTestMonotonicMs().

// Only an issued request stamps the manual floor. A tap the floor refuses
// changes nothing the user can see: no centre move, no persist, no repaint.
void tst_searchcontroller::manualFloorStampsOnlyIssuedRequests()
{
    // Points exact at 3 dp (AppSettings quantises what it persists), and
    // far enough apart to be distinct area keys.
    const double latA = 52.570, lonA = 13.605;
    const double latB = 52.610, lonB = 13.705;
    const double latC = 52.650, lonC = 13.805;

    Rig rig(true, true, false);
    QVERIFY(keyFor(latA, lonA, rig.radius()) != keyFor(latB, lonB, rig.radius()));
    // Pointer-to-member form, which cannot silently spy on a missing signal.
    QSignalSpy centreSpy(rig.ctrl, &SearchController::centreChanged);

    // Tap 1. No manual query has run in this process, so the floor is open:
    // the request is issued, and only then is the floor stamped.
    rig.ctrl->setManualCentre(latA, lonA);
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));

    // Settle the query and put rows on screen, so "state unchanged" below is
    // a real assertion. NoRoute fails without backoff, so only the floor can
    // refuse tap 2.
    QVERIFY(rig.queryFailed(keyFor(latA, lonA, rig.radius()), OverpassClient::NoRoute, 0));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));
    QVector<ToiletRecord> rows;
    rows << recordAt(11, latA, lonA);
    QVERIFY(rig.candidates(rig.pendingLoadId(), rows));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Ready));
    QVERIFY(rig.model->count() > 0);

    // Drop any reply the client still holds, so the floor, not `busy`,
    // refuses tap 2.
    rig.client->cancel();
    QVERIFY(!rig.client->busy());

    const int centreSignalsBefore = centreSpy.count();
    const int candSignalsBefore = rig.candSpy->count();
    const int stateBefore = rig.ctrl->state();
    const int errorClassBefore = rig.ctrl->lastErrorClass();
    const QString errorTextBefore = rig.ctrl->lastErrorText();
    QSignalSpy resultsSpy(rig.ctrl, &SearchController::resultsChanged);
    TST_VERIFY_SPY(resultsSpy);

    // Tap 2, at t0 + 9 s: inside the 10 s floor.
    rig.ctrl->advanceTestMonotonicMs(QueryPolicy::kManualQueryFloorMs - 1000);
    rig.ctrl->setManualCentre(latB, lonB);

    // Exactly one request for the two taps.
    QCOMPARE(rig.net->requestCount(), 1);
    QVERIFY(!rig.client->busy());

    // Nothing else moved either: the centre is still A, settings.conf still
    // holds A, no centreChanged, no cache load, no results repaint.
    QCOMPARE(rig.ctrl->centreLat(), latA);
    QCOMPARE(rig.ctrl->centreLon(), lonA);
    QCOMPARE(centreSpy.count(), centreSignalsBefore);
    QCOMPARE(rig.candSpy->count(), candSignalsBefore);
    QCOMPARE(resultsSpy.count(), 0);
    QVERIFY(rig.settings->hasLastCentre());
    QCOMPARE(rig.settings->lastCentreLat(), latA);
    QCOMPARE(rig.settings->lastCentreLon(), lonA);

    // With rows on screen the refusal renames nothing: no NotSearched, no
    // Error, no countdown.
    QCOMPARE(rig.ctrl->state(), stateBefore);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Ready));
    QVERIFY(rig.model->count() > 0);
    QCOMPARE(rig.ctrl->lastErrorClass(), errorClassBefore);
    QCOMPARE(rig.ctrl->lastErrorText(), errorTextBefore);
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));   // no countdown invented
    QCOMPARE(rig.ctrl->retryPending(), false);
    QCOMPARE(rig.ctrl->retryWaitText(), QString());

    // The boundary this function is named for: only 1001 ms more. The floor
    // is measured from tap 1 because the refused tap 2 never stamped it;
    // otherwise this tap would be refused too.
    rig.ctrl->advanceTestMonotonicMs(1001);
    rig.ctrl->setManualCentre(latC, lonC);
    QCOMPARE(rig.net->requestCount(), 2);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    QCOMPARE(rig.client->currentKey(), keyFor(latC, lonC, rig.radius()));
    // ...and this accepted tap did move and persist the centre.
    QCOMPARE(rig.ctrl->centreLat(), latC);
    QCOMPARE(rig.settings->lastCentreLat(), latC);
    QCOMPARE(rig.settings->lastCentreManual(), true);
}

// A manual tap while a query is in flight neither issues nor cancels it:
// QueryPolicy::decideManual returns None whenever ctx.busy, before the
// cancel-and-reissue branch is reachable.
void tst_searchcontroller::manualTapWhileBusyNeitherIssuesNorCancels()
{
    const double latA = 52.570, lonA = 13.605;
    const double latB = 52.650, lonB = 13.805;

    Rig rig(true, true, false);
    rig.ctrl->setManualCentre(latA, lonA);
    QCOMPARE(rig.net->requestCount(), 1);
    QVERIFY(rig.client->busy());
    const QueryKey inFlight = rig.client->currentKey();
    QCOMPARE(inFlight, keyFor(latA, lonA, rig.radius()));

    // Well past the floor, so `busy` is the only thing that can refuse.
    rig.ctrl->advanceTestMonotonicMs(QueryPolicy::kManualQueryFloorMs * 10);
    const int stateBefore = rig.ctrl->state();

    // A different area key: the exact input the cancel-and-reissue branch
    // would act on if it were reachable.
    const QueryKey other = keyFor(latB, lonB, rig.radius());
    QVERIFY(other != inFlight);
    rig.ctrl->setManualCentre(latB, lonB);

    QCOMPARE(rig.net->requestCount(), 1);              // zero new requests
    QVERIFY(rig.client->busy());                       // zero cancels
    QCOMPARE(rig.client->currentKey(), inFlight);      // the original is still in flight
    QCOMPARE(rig.ctrl->state(), stateBefore);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
}

// The floor boundary through refresh(), the other manual entry point
// ("Search now", the pulley "Refresh"): +9 s issues nothing, +10 s one.
void tst_searchcontroller::refreshAtTheManualFloorBoundary()
{
    Rig rig(true, true, false);
    rig.ctrl->setManualCentre(52.570, 13.605);
    QCOMPARE(rig.net->requestCount(), 1);
    rig.client->cancel();                    // not busy: the floor is the only guard

    // +9 s — inside.
    rig.ctrl->advanceTestMonotonicMs(QueryPolicy::kManualQueryFloorMs - 1000);
    rig.ctrl->refresh();
    QCOMPARE(rig.net->requestCount(), 1);
    QVERIFY(!rig.client->busy());

    // +10 s: the floor is `< kManualQueryFloorMs`, so exactly ten seconds is
    // already outside it.
    rig.ctrl->advanceTestMonotonicMs(1000);
    rig.ctrl->refresh();
    QCOMPARE(rig.net->requestCount(), 2);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
}

// The 60-per-hour breaker stops the 61st manual query even with the floor
// cleared each time and a distinct key per query.
void tst_searchcontroller::sixtyFirstManualQueryInAnHourIsRateLimited()
{
    QCOMPARE(NetworkPolicy::overpassWindowLimit(), 60);

    Rig rig(true, true, false);
    for (int i = 0; i < 60; ++i) {
        rig.client->cancel();                                  // never `busy`
        rig.ctrl->advanceTestMonotonicMs(QueryPolicy::kManualQueryFloorMs + 1);
        rig.ctrl->setManualCentre(52.0 + 0.05 * i, 13.0);      // distinct keys
        QCOMPARE(rig.net->requestCount(), i + 1);
        QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    }

    const qint64 before = QDateTime::currentMSecsSinceEpoch() / 1000;
    rig.client->cancel();
    rig.ctrl->advanceTestMonotonicMs(QueryPolicy::kManualQueryFloorMs + 1);
    rig.ctrl->setManualCentre(56.0, 13.0);

    // Refused inside NetworkAccess::issue before a QNetworkRequest existed:
    // the count does not move.
    QCOMPARE(rig.net->requestCount(), 60);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::RateLimited));

    // A countdown, and it is bounded by the window it comes from.
    const qint64 retryAt = rig.ctrl->retryAvailableAtUtc();
    QVERIFY(retryAt > 0);
    QVERIFY2(retryAt - before <= 3600,
             qPrintable(QStringLiteral("countdown %1 s exceeds the rolling hour")
                            .arg(retryAt - before)));
    QVERIFY(!rig.ctrl->lastErrorText().isEmpty());
}

// startQuery()'s invalid-box exit (Error/Internal) is unreachable through the
// public surface: out-of-range centres are rejected and poles are clamped.
void tst_searchcontroller::invalidBoxExitIsDefenceInDepth()
{
    const double lats[] = { 90.0, -90.0, 89.999, -89.999, 0.0 };
    const double lons[] = { 180.0, -180.0, 179.999, 0.0 };
    const int radii[] = { 500, 1000, 2000, 5000 };
    for (unsigned i = 0; i < sizeof(lats) / sizeof(lats[0]); ++i) {
        for (unsigned j = 0; j < sizeof(lons) / sizeof(lons[0]); ++j) {
            for (unsigned k = 0; k < sizeof(radii) / sizeof(radii[0]); ++k) {
                QVERIFY(QueryPolicy::queryBox(QueryPolicy::snapCentre(lats[i], lons[j]), radii[k]).isValid());
            }
        }
    }
    Rig rig(false, true, false);
    QVERIFY(rig.start());
    rig.ctrl->setManualCentre(90.0001, 0.0);                    // rejected: nothing happens
    QVERIFY(!rig.ctrl->hasCentre());
    rig.ctrl->setManualCentre(qQNaN(), 0.0);
    QVERIFY(!rig.ctrl->hasCentre());
    QCOMPARE(rig.net->requestCount(), 0);
    QCOMPARE(rig.ctrl->state(), int(SearchController::AcquiringPosition));
}

void tst_searchcontroller::positionStatusWithoutCentreDrivesState()
{
    Rig rig(false, false, false);
    QVERIFY(rig.start());
    QCOMPARE(rig.ctrl->state(), int(SearchController::AcquiringPosition));

    QVERIFY(rig.positionStatus(posValue("Unavailable"), 1));
    QCOMPARE(rig.ctrl->state(), int(SearchController::NoPosition));
    QVERIFY(rig.positionStatus(posValue("Acquiring"), 1));
    QCOMPARE(rig.ctrl->state(), int(SearchController::AcquiringPosition));
    QVERIFY(rig.positionStatus(posValue("Disabled"), 1));
    QCOMPARE(rig.ctrl->state(), int(SearchController::NoPosition));
    QVERIFY(rig.positionStatus(posValue("Fixed"), 1));
    QCOMPARE(rig.ctrl->state(), int(SearchController::AcquiringPosition));
    // Idle (source not created yet) renames nothing.
    QVERIFY(rig.positionStatus(posValue("Disabled"), 0));
    QVERIFY(rig.positionStatus(posValue("Idle"), 0));
    QCOMPARE(rig.ctrl->state(), int(SearchController::NoPosition));
    // Out-of-table values rename nothing either.
    QVERIFY(rig.positionStatus(99, 0));
    QVERIFY(rig.positionStatus(-1, 0));
    QCOMPARE(rig.ctrl->state(), int(SearchController::NoPosition));

    // A centre arriving later ends the position-driven naming: the fix path
    // takes over (LoadingCache then coverage).
    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "onFixAccepted", Qt::DirectConnection,
                                      Q_ARG(double, kLat), Q_ARG(double, kLon), Q_ARG(double, 10.0),
                                      Q_ARG(qint64, QDateTime::currentMSecsSinceEpoch() / 1000)));
    QVERIFY(rig.ctrl->hasCentre());
    QVERIFY(rig.ctrl->state() != int(SearchController::NoPosition));
}

void tst_searchcontroller::positionStatusWithCentreChangesNothing()
{
    Rig rig(true, false, false);
    QVERIFY(rig.start());
    const int before = rig.stateSpy->count();
    for (int i = 0; i < kPositionStateCount; ++i) {
        QVERIFY(rig.positionStatus(kPositionStates[i].value, 1));
        QCOMPARE(rig.ctrl->state(), int(SearchController::LoadingCache));
    }
    QCOMPARE(rig.stateSpy->count(), before);
}

// Half of the split pin (see the table at the top of this file).
void tst_searchcontroller::positionStateNumbersArePinned()
{
    QCOMPARE(kPositionStateCount, 5);
    QCOMPARE(posValue("Idle"), 0);
    QCOMPARE(posValue("Acquiring"), 1);
    QCOMPARE(posValue("Fixed"), 2);
    QCOMPARE(posValue("Unavailable"), 3);
    QCOMPARE(posValue("Disabled"), 4);

    // The controller agrees with the table: exactly {Unavailable, Disabled}
    // mean NoPosition and exactly {Acquiring, Fixed} mean AcquiringPosition.
    for (int i = 0; i < kPositionStateCount; ++i) {
        Rig rig(false, false, false);
        QVERIFY(rig.start());
        // Park it in the opposite state first so a no-op is distinguishable.
        const QByteArray name(kPositionStates[i].name);
        const bool expectNoPosition = (name == "Unavailable" || name == "Disabled");
        const bool expectAcquiring = (name == "Acquiring" || name == "Fixed");
        QVERIFY(rig.positionStatus(expectNoPosition ? posValue("Acquiring") : posValue("Unavailable"), 0));
        QVERIFY(rig.positionStatus(kPositionStates[i].value, 0));
        if (expectNoPosition) {
            QVERIFY2(rig.ctrl->state() == int(SearchController::NoPosition), kPositionStates[i].name);
        } else if (expectAcquiring) {
            QVERIFY2(rig.ctrl->state() == int(SearchController::AcquiringPosition), kPositionStates[i].name);
        } else {
            QVERIFY2(rig.ctrl->state() == int(SearchController::NoPosition), kPositionStates[i].name); // untouched
        }
    }
}

// Ingest-failure scope: a local storage fault must not be reported as a
// server problem with a backoff countdown. The 300 s local-fault hold is on
// the wall clock, moved by advanceTestClockSeconds().

// The partition is written against IngestError values (the reason crosses
// the worker boundary as an int), so the numbers are pinned.
void tst_searchcontroller::ingestReasonNumbersArePinned()
{
    QCOMPARE(int(ToiletStore::IngestOk), 0);
    QCOMPARE(int(ToiletStore::StorageUnavailable), 1);
    QCOMPARE(int(ToiletStore::ResponseRejected), 2);
    QCOMPARE(int(ToiletStore::TransactionFailed), 3);
    QCOMPARE(int(ToiletStore::InvalidRequest), 4);
    QCOMPARE(int(ToiletStore::AllElementsRejected), 5);
}

void tst_searchcontroller::localIngestFaultClassAndText_data()
{
    QTest::addColumn<int>("reason");
    QTest::addColumn<int>("expectedClass");
    QTest::newRow("StorageUnavailable=1")
            << int(ToiletStore::StorageUnavailable) << int(OverpassClient::StorageError);
    QTest::newRow("TransactionFailed=3")
            << int(ToiletStore::TransactionFailed) << int(OverpassClient::StorageError);
    QTest::newRow("InvalidRequest=4")
            << int(ToiletStore::InvalidRequest) << int(OverpassClient::Internal);
    QTest::newRow("unknown=99") << 99 << int(OverpassClient::Internal);
    QTest::newRow("IngestOk=0 (defensive)")
            << int(ToiletStore::IngestOk) << int(OverpassClient::Internal);
}

// A local fault: the right class, no countdown, not the RateLimited
// sentence, and no digit at all.
void tst_searchcontroller::localIngestFaultClassAndText()
{
    QFETCH(int, reason);
    QFETCH(int, expectedClass);

    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());

    const int requests = rig.net->requestCount();
    QVERIFY(rig.ingestFailed(key, reason));

    QCOMPARE(rig.ctrl->lastErrorClass(), expectedClass);
    // No countdown was invented, on all three quantities a surface can read:
    // the deadline, retryPending and retryWaitText.
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));
    QCOMPARE(rig.ctrl->retryPending(), false);
    QCOMPARE(rig.ctrl->retryWaitText(), QString());
    const QString text = rig.ctrl->lastErrorText();
    QVERIFY(!text.isEmpty());
    QVERIFY2(!text.contains(QRegExp(QStringLiteral("[0-9]"))), qPrintable(text));
    QVERIFY(rig.ctrl->lastErrorClass() != int(OverpassClient::RateLimited));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));   // no rows on screen
    // A local fault issues nothing by itself.
    QCOMPARE(rig.net->requestCount(), requests);
    // And the automatic path is now held; the manual one is not. Both are
    // exercised in full below.
    const qint64 now = QDateTime::currentMSecsSinceEpoch() / 1000;
    QVERIFY(rig.ctrl->localHoldActiveAt(now));
    QVERIFY(rig.ctrl->localHoldActiveAt(now + QueryPolicy::kLocalFaultHoldSec - 1));
    QVERIFY(!rig.ctrl->localHoldActiveAt(now + QueryPolicy::kLocalFaultHoldSec + 1));

    // The RateLimited sentence comes from a private helper, so compare with
    // the real one produced in a second rig.
    Rig rateLimited(true, true, false);
    const QueryKey rlKey = admitOne(rateLimited);
    QVERIFY(!rlKey.isEmpty());
    QVERIFY(rateLimited.queryFailed(rlKey, OverpassClient::RateLimited, 0));
    QVERIFY(!rateLimited.ctrl->lastErrorText().isEmpty());
    QVERIFY2(text != rateLimited.ctrl->lastErrorText(), qPrintable(text));
}

void tst_searchcontroller::serverIngestFaultsStillBackOffAndRefuseBothPaths_data()
{
    QTest::addColumn<int>("reason");
    QTest::newRow("ResponseRejected=2") << int(ToiletStore::ResponseRejected);
    QTest::newRow("AllElementsRejected=5") << int(ToiletStore::AllElementsRejected);
}

// The two server-provoked reasons still charge the backoff, and both the
// manual and the automatic path are then refused with the countdown.
void tst_searchcontroller::serverIngestFaultsStillBackOffAndRefuseBothPaths()
{
    QFETCH(int, reason);

    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());

    const qint64 now = QDateTime::currentMSecsSinceEpoch() / 1000;
    QVERIFY(rig.ingestFailed(key, reason));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::BadResponse));
    // The ladder is {60, 120, 300}, so the first step is 60 s.
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), now + 60);         // first schedule step
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
    QVERIFY(!rig.ctrl->localHoldActiveAt(now));                  // no local hold

    // The automatic path: refused, and the countdown is re-asserted.
    const int requests = rig.net->requestCount();
    rig.settings->setRadiusMetres(rig.radius() == 2000 ? 1000 : 2000);   // automatic trigger
    QCOMPARE(rig.net->requestCount(), requests);
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::RateLimited));
    // The countdown is the retry figure, not the sentence.
    QVERIFY(rig.ctrl->retryPending());
    QVERIFY(rig.ctrl->retryWaitText().contains(QRegExp(QStringLiteral("[0-9]+"))));

    // The manual path: also refused, also with the countdown.
    rig.client->cancel();
    rig.ctrl->refresh();
    QCOMPARE(rig.net->requestCount(), requests);
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::RateLimited));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
}

// The user chose, so the local-fault hold does not apply. The 10 s manual
// floor still does, and is satisfied because no manual query has run in this
// rig.
void tst_searchcontroller::manualRefreshIsNotHeldByALocalFault()
{
    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());
    QVERIFY(rig.ingestFailed(key, int(ToiletStore::StorageUnavailable)));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::StorageError));

    const int requests = rig.net->requestCount();
    rig.client->cancel();                       // drop the pending reply
    rig.ctrl->refresh();

    QCOMPARE(rig.net->requestCount(), requests + 1);          // exactly one
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    QVERIFY(rig.ctrl->lastErrorClass() != int(OverpassClient::RateLimited));
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));

    // A manual refresh that fails locally again re-arms the hold.
    const QueryKey key2 = keyFor(kLat, kLon, rig.radius());
    QVERIFY(rig.ingestFailed(key2, int(ToiletStore::TransactionFailed)));
    QVERIFY(rig.ctrl->localHoldActiveAt(QDateTime::currentMSecsSinceEpoch() / 1000
                                        + QueryPolicy::kLocalFaultHoldSec - 2));
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));
}

// An automatic trigger at +61 s issues nothing; at +301 s exactly one. A
// radius change stands in for the fix, because it reaches the same
// startQuery(manual = false) the hold guards.
void tst_searchcontroller::automaticQueriesAreHeldForTheLocalHold()
{
    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());
    QVERIFY(rig.ingestFailed(key, int(ToiletStore::StorageUnavailable)));
    const int requests = rig.net->requestCount();
    const int errorClassAfterFault = rig.ctrl->lastErrorClass();
    const QString textAfterFault = rig.ctrl->lastErrorText();

    // +61 s: inside the hold. Nothing issued and nothing said: the storage
    // error stands as it was, and no countdown appears.
    rig.ctrl->advanceTestClockSeconds(61);
    rig.settings->setRadiusMetres(rig.radius() == 2000 ? 1000 : 2000);
    QCOMPARE(rig.net->requestCount(), requests);
    QCOMPARE(rig.ctrl->lastErrorClass(), errorClassAfterFault);
    QCOMPARE(rig.ctrl->lastErrorText(), textAfterFault);
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));

    // +301 s: the hold has expired and the next automatic trigger issues.
    // (The reply admitOne() left in flight is dropped first, or the dedup
    // rule would refuse the toggle back to the original radius.)
    rig.ctrl->advanceTestClockSeconds(240);
    rig.client->cancel();
    rig.settings->setRadiusMetres(rig.radius() == 2000 ? 1000 : 2000);
    QCOMPARE(rig.net->requestCount(), requests + 1);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
}

// Local faults do not touch the failure counter: after two of them a real
// ServerError still gets the first ladder step (60 s).
void tst_searchcontroller::localFaultLeavesTheFirstScheduleStepForARealServerFailure()
{
    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());

    QVERIFY(rig.ingestFailed(key, int(ToiletStore::StorageUnavailable)));
    QVERIFY(rig.ingestFailed(key, int(ToiletStore::TransactionFailed)));
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));

    const qint64 now = QDateTime::currentMSecsSinceEpoch() / 1000;
    QVERIFY(rig.queryFailed(key, OverpassClient::ServerError, 0));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::ServerError));
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), now + 60);
    QCOMPARE(QueryPolicy::backoffSeconds(1, 0), 60);
    QVERIFY(QueryPolicy::backoffSeconds(2, 0) != 60);   // the step is discriminating
    QVERIFY(QueryPolicy::backoffSeconds(3, 0) != 60);
}

// The local-fault hold also covers the pending-coverage retry, or a resume
// under a persistent local fault would re-query on every freshAreasLoaded.
void tst_searchcontroller::pendingCoverageRetryIsHeldByTheLocalHold()
{
    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());
    QVERIFY(rig.ingestFailed(key, int(ToiletStore::StorageUnavailable)));
    QVERIFY(rig.ctrl->localHoldActiveAt(QDateTime::currentMSecsSinceEpoch() / 1000));

    // A manual refresh is not held, so with the gate shut it reaches the
    // refusal that sets m_coverageCheckPending.
    rig.client->cancel();
    rig.net->setNetworkAllowed(false);
    rig.ctrl->refresh();
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::NotAllowed));
    rig.net->setNetworkAllowed(true);

    // The retry event: freshAreasLoaded -> consumePendingCoverageCheck ->
    // evaluateCoverage -> startQuery(false). Held: zero requests.
    const int requests = rig.net->requestCount();
    QVERIFY(rig.freshAreas(QVector<FetchedArea>()));
    QCOMPARE(rig.net->requestCount(), requests);

    // The retry consumed the flag (cleared before evaluating), so nothing
    // re-fires by itself: at most once per event.
    QVERIFY(rig.freshAreas(QVector<FetchedArea>()));
    QCOMPARE(rig.net->requestCount(), requests);

    // Past the hold, an automatic trigger issues again, so it was the hold
    // that refused the retry.
    rig.ctrl->advanceTestClockSeconds(QueryPolicy::kLocalFaultHoldSec + 1);
    rig.settings->setRadiusMetres(rig.radius() == 2000 ? 1000 : 2000);
    QCOMPARE(rig.net->requestCount(), requests + 1);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
}

void tst_searchcontroller::successfulIngestClearsTheLocalHold()
{
    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());
    QVERIFY(rig.ingestFailed(key, int(ToiletStore::StorageUnavailable)));
    QVERIFY(rig.ctrl->localHoldActiveAt(QDateTime::currentMSecsSinceEpoch() / 1000));

    const int requests = rig.net->requestCount();
    rig.settings->setRadiusMetres(rig.radius() == 2000 ? 1000 : 2000);
    QCOMPARE(rig.net->requestCount(), requests);          // held

    QVERIFY(rig.ingested(key, 3, 0));                     // the fault is over
    QVERIFY(!rig.ctrl->localHoldActiveAt(QDateTime::currentMSecsSinceEpoch() / 1000));
    QCOMPARE(rig.ctrl->lastErrorClass(), -1);             // and the error is gone
    QVERIFY(rig.ctrl->lastErrorText().isEmpty());

    rig.client->cancel();                                 // drop the stale reply (dedup)
    rig.settings->setRadiusMetres(rig.radius() == 2000 ? 1000 : 2000);
    QCOMPARE(rig.net->requestCount(), requests + 1);       // issues again
}

void tst_searchcontroller::clearAllDataClearsTheLocalHold()
{
    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());
    QVERIFY(rig.ingestFailed(key, int(ToiletStore::TransactionFailed)));
    QVERIFY(rig.ctrl->localHoldActiveAt(QDateTime::currentMSecsSinceEpoch() / 1000));

    rig.ctrl->clearAllData();
    QVERIFY(!rig.ctrl->localHoldActiveAt(QDateTime::currentMSecsSinceEpoch() / 1000));
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));
    QCOMPARE(rig.ctrl->lastErrorClass(), -1);
}

// cancel() checks the unfiltered count: with filters hiding every cached row
// the state is Ready, not NotSearched.
void tst_searchcontroller::cancelWithAllRowsFilteredOutIsReadyNotNotSearched()
{
    Rig rig(true, true, false);
    QVERIFY(rig.start());

    QVector<ToiletRecord> rows;
    rows << recordAt(11, kLat, kLon) << recordAt(12, kLat + 0.001, kLon);
    QVERIFY(rig.candidates(rig.pendingLoadId(), rows));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Ready));

    // A filter no cached row satisfies: nothing on screen, everything cached.
    rig.settings->setFilterWheelchair(true);
    QCOMPARE(rig.model->count(), 0);
    QCOMPARE(rig.model->candidateCount(), 2);

    QVERIFY(rig.freshAreas(QVector<FetchedArea>()));      // trigger 2 -> Querying
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));

    rig.ctrl->cancel();
    QVERIFY(!rig.client->busy());
    QCOMPARE(rig.ctrl->state(), int(SearchController::Ready));
}

// Every ErrorClass text is non-empty and matches ^[^0-9/:@%]*$: no digit,
// host-shaped token or verdict number. (Cancelled has no text by design.)
void tst_searchcontroller::everyErrorTextIsAuditedNotEyeballed()
{
    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());

    const QMetaEnum e = OverpassClient::staticMetaObject.enumerator(
                OverpassClient::staticMetaObject.indexOfEnumerator("ErrorClass"));
    QVERIFY(e.keyCount() >= 13);
    const QRegExp clean(QStringLiteral("^[^0-9/:@%]*$"));
    const QRegExp hostShaped(QStringLiteral("[A-Za-z0-9-]+\\.[A-Za-z]{2,}"));
    int audited = 0;
    for (int i = 0; i < e.keyCount(); ++i) {
        const OverpassClient::ErrorClass cls = OverpassClient::ErrorClass(e.value(i));
        if (cls == OverpassClient::Cancelled) {
            continue;
        }
        QVERIFY(rig.queryFailed(key, cls, 0));
        QCOMPARE(rig.ctrl->lastErrorClass(), int(cls));
        const QString text = rig.ctrl->lastErrorText();
        QVERIFY2(!text.isEmpty(), e.key(i));
        QVERIFY2(hostShaped.indexIn(text) < 0,
                 qPrintable(QStringLiteral("%1: host-shaped token in \"%2\"").arg(QLatin1String(e.key(i)), text)));
        QVERIFY2(!text.contains(QLatin1String("verdict"), Qt::CaseInsensitive), e.key(i));
        QVERIFY2(!text.contains(QLatin1String("overpass"), Qt::CaseInsensitive), e.key(i));
        QVERIFY2(clean.exactMatch(text),
                 qPrintable(QStringLiteral("%1: \"%2\" violates ^[^0-9/:@%]*$").arg(QLatin1String(e.key(i)), text)));
        ++audited;
    }
    QCOMPARE(audited, e.keyCount() - 1);

    // The three original texts, specifically, and their numbers.
    QCOMPARE(e.keyToValue("NotAllowed"), 9);
    QCOMPARE(e.keyToValue("Busy"), 10);
    QCOMPARE(e.keyToValue("Internal"), 11);
    // The local-storage class is covered by the loop above, which follows
    // keyCount().
    QCOMPARE(e.keyToValue("StorageError"), 12);

    // RateLimited's sentence is digit-free like the rest, while the figure is
    // on the other property.
    QVERIFY(rig.queryFailed(key, OverpassClient::RateLimited, 0));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::RateLimited));
    QVERIFY2(clean.exactMatch(rig.ctrl->lastErrorText()), qPrintable(rig.ctrl->lastErrorText()));
    QVERIFY(rig.ctrl->retryPending());
    QVERIFY(!rig.ctrl->retryWaitText().isEmpty());
}

// The retry figures are computed on read, and the deadline is C++-only, so no
// surface can compute its own remaining time.

// A removed read-only property is invisible to the QML allowlist table
// (which covers public methods and writable properties), so its absence is
// pinned here by name, as tst_tileloader does for tilesPaused.
void tst_searchcontroller::theRetryDeadlineIsCppOnlyAndTheTwoFiguresAreProperties()
{
    const QMetaObject &mo = SearchController::staticMetaObject;

    // Gone from the meta-object: QML cannot do its own arithmetic on the
    // deadline and disagree with retryWaitText().
    QVERIFY2(mo.indexOfProperty("retryAvailableAtUtc") < 0,
             "AC-13.42: retryAvailableAtUtc must not be a Q_PROPERTY -- a surface that "
             "can see the deadline can compute a second remaining time (BUG-12)");
    QCOMPARE(mo.indexOfMethod("retryAvailableAtUtc()"), -1);
    for (int i = 0; i < mo.methodCount(); ++i) {
        QVERIFY2(mo.method(i).name() != "retryAvailableAtUtc", mo.className());
    }

    // ...and still a plain public C++ getter, which the host suites read.
    Rig rig(true, true, false);
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));

    // Present, read-only, and notified by the same signal, so they cannot be
    // repainted out of step.
    const int ipPending = mo.indexOfProperty("retryPending");
    const int ipText    = mo.indexOfProperty("retryWaitText");
    QVERIFY2(ipPending >= 0, "retryPending is not a Q_PROPERTY");
    QVERIFY2(ipText >= 0, "retryWaitText is not a Q_PROPERTY");
    QCOMPARE(QByteArray(mo.property(ipPending).typeName()), QByteArray("bool"));
    QCOMPARE(QByteArray(mo.property(ipText).typeName()), QByteArray("QString"));
    QVERIFY(!mo.property(ipPending).isWritable());
    QVERIFY(!mo.property(ipText).isWritable());
    QVERIFY(mo.property(ipPending).hasNotifySignal());
    QVERIFY(mo.property(ipText).hasNotifySignal());
    QCOMPARE(mo.property(ipPending).notifySignal().name(), QByteArray("retryChanged"));
    QCOMPARE(mo.property(ipText).notifySignal().name(), QByteArray("retryChanged"));

    // The names QML actually binds resolve through the meta-object.
    QCOMPARE(rig.ctrl->property("retryPending").toBool(), false);
    QCOMPARE(rig.ctrl->property("retryWaitText").toString(), QString());
}

// retryWaitText() audited in its own right: digits are allowed here,
// everything else in the error-text rule is not, the figure never goes up,
// and the sub-minute case names no count at all.
void tst_searchcontroller::retryWaitTextIsAuditedInItsOwnRight()
{
    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());

    // A served pause of exactly one hour (honoured in full), so the whole
    // countdown can be walked deterministically with the wall-clock seam.
    QVERIFY(rig.queryFailed(key, OverpassClient::RateLimited, 3600));
    const qint64 deadline = rig.ctrl->retryAvailableAtUtc();
    QVERIFY(deadline > 0);
    QVERIFY(rig.ctrl->retryPending());

    const QRegExp hostShaped(QStringLiteral("[A-Za-z0-9-]+\\.[A-Za-z]{2,}"));
    const QRegExp noPunct(QStringLiteral("^[^/:@%]*$"));   // digits allowed

    // Walk the clock to the deadline a minute at a time. The rank must never
    // increase, and every rendering must pass the audit.
    int previous = waitRank(rig.ctrl->retryWaitText());
    QVERIFY2(previous > 1, "a one-hour pause must render as minutes");
    for (int step = 1; step <= 61; ++step) {
        rig.ctrl->advanceTestClockSeconds(60);
        const QString t = rig.ctrl->retryWaitText();
        QVERIFY2(noPunct.exactMatch(t), qPrintable(t));
        QVERIFY2(hostShaped.indexIn(t) < 0, qPrintable(t));
        QVERIFY2(!t.contains(QLatin1String("verdict"), Qt::CaseInsensitive), qPrintable(t));
        QVERIFY2(!t.contains(QLatin1String("overpass"), Qt::CaseInsensitive), qPrintable(t));
        const int rank = waitRank(t);
        QVERIFY2(rank <= previous,
                 qPrintable(QStringLiteral("step %1: \"%2\" ranks %3, up from %4")
                                .arg(step).arg(t).arg(rank).arg(previous)));
        previous = rank;
    }
    // Spent: at and past the deadline the figure is "", not "0 minutes" or a
    // negative one.
    QCOMPARE(rig.ctrl->retryWaitText(), QString());
    QVERIFY(!rig.ctrl->retryPending());

    // The 30 s case: a sub-minute remainder names no count, since "1 minute"
    // would be visibly wrong for 30 s.
    Rig thirty(true, true, false);
    const QueryKey k2 = admitOne(thirty);
    QVERIFY(!k2.isEmpty());
    QVERIFY(thirty.queryFailed(k2, OverpassClient::RateLimited, 3600));
    thirty.ctrl->advanceTestClockSeconds(3600 - 30);          // 30 s left
    const QString subMinute = thirty.ctrl->retryWaitText();
    QVERIFY(!subMinute.isEmpty());
    QVERIFY2(!subMinute.contains(QRegExp(QStringLiteral("[0-9]"))),
             qPrintable(QStringLiteral("30 s rendered a COUNT: \"%1\"").arg(subMinute)));
    QVERIFY(thirty.ctrl->retryPending());
    QCOMPARE(waitRank(subMinute), 1);
    // ...and it is genuinely a different string from the one-minute figure.
    Rig oneMinute(true, true, false);
    const QueryKey k3 = admitOne(oneMinute);
    QVERIFY(!k3.isEmpty());
    QVERIFY(oneMinute.queryFailed(k3, OverpassClient::RateLimited, 3600));
    oneMinute.ctrl->advanceTestClockSeconds(3600 - 90);       // 90 s left -> 2 min (ceiling)
    QVERIFY2(oneMinute.ctrl->retryWaitText() != subMinute,
             qPrintable(oneMinute.ctrl->retryWaitText()));
    QVERIFY(waitRank(oneMinute.ctrl->retryWaitText()) > 1);

    // Ceiling, not rounding: 61 s left must not render as "1 minute", which
    // would expire before the pause does.
    Rig ceil(true, true, false);
    const QueryKey k4 = admitOne(ceil);
    QVERIFY(!k4.isEmpty());
    QVERIFY(ceil.queryFailed(k4, OverpassClient::RateLimited, 3600));
    ceil.ctrl->advanceTestClockSeconds(3600 - 61);
    QCOMPARE(waitRank(ceil.ctrl->retryWaitText()), 3);        // "2 minutes"

    // A device clock stepped back a year must not render an absurd figure;
    // the wait is clamped to the largest possible pause.
    Rig stepped(true, true, false);
    const QueryKey k5 = admitOne(stepped);
    QVERIFY(!k5.isEmpty());
    QVERIFY(stepped.queryFailed(k5, OverpassClient::RateLimited, 3600));
    stepped.ctrl->advanceTestClockSeconds(-365 * 24 * 3600);  // a year backwards
    const QString absurd = stepped.ctrl->retryWaitText();
    QVERIFY(!absurd.isEmpty());
    QCOMPARE(waitRank(absurd), 61);                          // 3600 s -> 60 minutes
    QVERIFY2(!absurd.contains(QLatin1String("525")), qPrintable(absurd));
    // The clamp is the served-pause cap.
    QCOMPARE(waitRank(absurd) - 1, QueryPolicy::kServedPauseCapSeconds / 60);
}

// The minute tick drives the countdown and stops once the deadline is spent.
// No timer is added.
void tst_searchcontroller::theMinuteTickIsTheCountdownAndTheDeadlineIsSpent()
{
    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());
    QVERIFY(rig.queryFailed(key, OverpassClient::RateLimited, 600));   // 10 minutes
    const qint64 deadline = rig.ctrl->retryAvailableAtUtc();
    QVERIFY(deadline > 0);

    QSignalSpy retrySpy(rig.ctrl, &SearchController::retryChanged);
    TST_VERIFY_SPY(retrySpy);

    // Nine ticks inside the pause: nine signals, and the figure falls with
    // each. (The tick is fed the controller's own clock, which the wall seam
    // moves, as ClockService feeds it in production.)
    int previous = waitRank(rig.ctrl->retryWaitText());
    qint64 offset = 0;
    for (int minute = 1; minute <= 9; ++minute) {
        rig.ctrl->advanceTestClockSeconds(60);
        offset += 60;
        QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "setNowUtc", Qt::DirectConnection,
                                          Q_ARG(qint64, QDateTime::currentMSecsSinceEpoch() / 1000 + offset)));
        QCOMPARE(retrySpy.count(), minute);
        const int rank = waitRank(rig.ctrl->retryWaitText());
        QVERIFY2(rank < previous, qPrintable(rig.ctrl->retryWaitText()));
        previous = rank;
        QVERIFY(rig.ctrl->retryPending());
        QCOMPARE(rig.ctrl->retryAvailableAtUtc(), deadline);   // not spent yet
    }

    // The tick that reaches the deadline spends it.
    rig.ctrl->advanceTestClockSeconds(60);
    offset += 60;
    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "setNowUtc", Qt::DirectConnection,
                                      Q_ARG(qint64, QDateTime::currentMSecsSinceEpoch() / 1000 + offset)));
    QCOMPARE(retrySpy.count(), 10);
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));
    QCOMPARE(rig.ctrl->retryWaitText(), QString());
    QCOMPARE(rig.ctrl->retryPending(), false);

    // ...and the emission stops.
    for (int i = 0; i < 5; ++i) {
        rig.ctrl->advanceTestClockSeconds(60);
        offset += 60;
        QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "setNowUtc", Qt::DirectConnection,
                                          Q_ARG(qint64, QDateTime::currentMSecsSinceEpoch() / 1000 + offset)));
    }
    QCOMPARE(retrySpy.count(), 10);

    // retryPending() is the same predicate QueryPolicy::inBackoff uses, so a
    // control's enabled state and the figure beside it cannot disagree. With
    // the deadline spent, a manual query is admitted again.
    rig.client->cancel();
    rig.ctrl->advanceTestMonotonicMs(QueryPolicy::kManualQueryFloorMs + 1);
    const int before = rig.net->requestCount();
    rig.ctrl->refresh();
    QCOMPARE(rig.net->requestCount(), before + 1);
}

// dismissError() clears the sentence and keeps the deadline (the countdown
// is a fair-use commitment, not a notification), so it emits errorChanged()
// and not retryChanged(), and the retry properties do not move.
void tst_searchcontroller::dismissingTheBannerKeepsTheFairUseCommitment()
{
    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());
    QVERIFY(rig.queryFailed(key, OverpassClient::RateLimited, 600));
    const qint64 deadline = rig.ctrl->retryAvailableAtUtc();
    const QString wait = rig.ctrl->retryWaitText();
    QVERIFY(deadline > 0);
    QVERIFY(!wait.isEmpty());

    QSignalSpy errSpy(rig.ctrl, &SearchController::errorChanged);
    TST_VERIFY_SPY(errSpy);
    QSignalSpy retrySpy(rig.ctrl, &SearchController::retryChanged);
    TST_VERIFY_SPY(retrySpy);

    rig.ctrl->dismissError();
    QCOMPARE(errSpy.count(), 1);
    QCOMPARE(retrySpy.count(), 0);                  // the commitment did not change
    QVERIFY(rig.ctrl->lastErrorText().isEmpty());   // computed on read from class -1
    QCOMPARE(rig.ctrl->lastErrorClass(), -1);
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), deadline);
    QCOMPARE(rig.ctrl->retryWaitText(), wait);
    QVERIFY(rig.ctrl->retryPending());

    // clearError(), by contrast, does zero the deadline, so it emits both.
    QVERIFY(rig.ingested(key, 1, 0));               // success -> clearError()
    QVERIFY(retrySpy.count() >= 1);
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));
    QCOMPARE(rig.ctrl->retryWaitText(), QString());
    QCOMPARE(rig.ctrl->retryPending(), false);
}

// The backoff ladder does not reset on success

// success / 429 repeated inside one episode charges 60, 120, 300: the ladder
// does not reset on success.
void tst_searchcontroller::successThenRefusalRepeatedChargesSixtyOneTwentyThreeHundred()
{
    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());

    const int expected[3] = { 60, 120, 300 };
    qint64 previous = 0;
    for (int round = 0; round < 3; ++round) {
        // The success half of the episode.
        QVERIFY(rig.ingested(key, 2, 0));
        QCOMPARE(rig.ctrl->lastErrorClass(), -1);
        QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));   // clearError()

        // ...and the refusal that follows it.
        const qint64 before = QDateTime::currentMSecsSinceEpoch() / 1000;
        QVERIFY(rig.queryFailed(key, OverpassClient::RateLimited, 0));
        const qint64 charged = rig.ctrl->retryAvailableAtUtc() - before;
        // A wall second may tick between the two reads, so the window is
        // [n, n + 1]; 60, 120 and 300 are still far apart.
        QVERIFY2(charged >= expected[round] && charged <= expected[round] + 1,
                 qPrintable(QStringLiteral("refusal %1 charged %2 s, expected %3 s")
                                .arg(round + 1).arg(charged).arg(expected[round])));
        QVERIFY2(charged >= previous, "a ladder must never go DOWN inside an episode");
        previous = charged;
        QVERIFY(rig.ctrl->retryPending());
    }
    // Rung 2 was reached by the second refusal.
    QCOMPARE(expected[1], QueryPolicy::backoffSeconds(2, 0));

    // "Clear all data" is the one thing that resets the ladder outright.
    rig.ctrl->clearAllData();
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));
    // The search running at the wipe is cancelled with it, so a late result
    // for its key is ignored (no location data may come back after a wipe).
    // The ladder reset is measured on a new search after the wipe.
    QVERIFY(rig.queryFailed(key, OverpassClient::RateLimited, 0));
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));        // stale key ignored
    rig.ctrl->setManualCentre(kLat, kLon);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    const QueryKey fresh = keyFor(kLat, kLon, rig.radius());
    const qint64 before = QDateTime::currentMSecsSinceEpoch() / 1000;
    QVERIFY(rig.queryFailed(fresh, OverpassClient::RateLimited, 0));
    const qint64 charged = rig.ctrl->retryAvailableAtUtc() - before;
    QVERIFY2(charged >= 60 && charged <= 61, qPrintable(QString::number(charged)));
}

// The ladder decays only after kLadderDecaySeconds of quiet measured from the
// end of the previous pause, on the monotonic clock. Leg 3 fails if the decay
// reads wall time.
void tst_searchcontroller::theLadderDecaysOnlyAfterAQuietPeriodOnTheMonotonicClock()
{
    // The rung-1 pause is 60 s, so the quiet period begins 60 s of monotonic
    // time after the failure that armed it.
    const qint64 pauseMs = qint64(QueryPolicy::backoffSeconds(1, 0)) * 1000;
    const qint64 decayMs = qint64(QueryPolicy::kLadderDecaySeconds) * 1000;

    {   // LEG 1: a pause that ended 901 s ago decays to rung 1.
        Rig rig(true, true, false);
        const QueryKey key = admitOne(rig);
        QVERIFY(!key.isEmpty());
        QVERIFY(rig.queryFailed(key, OverpassClient::ServerError, 0));      // rung 1

        rig.ctrl->advanceTestMonotonicMs(pauseMs + decayMs + 1000);         // +901 s quiet
        const qint64 before = QDateTime::currentMSecsSinceEpoch() / 1000;
        QVERIFY(rig.queryFailed(key, OverpassClient::ServerError, 0));
        const qint64 charged = rig.ctrl->retryAvailableAtUtc() - before;
        QVERIFY2(charged >= 60 && charged <= 61,
                 qPrintable(QStringLiteral("decayed ladder charged %1 s, expected rung 1 (60 s)")
                                .arg(charged)));
    }
    {   // LEG 2: a pause that ended 899 s ago does not decay.
        Rig rig(true, true, false);
        const QueryKey key = admitOne(rig);
        QVERIFY(!key.isEmpty());
        QVERIFY(rig.queryFailed(key, OverpassClient::ServerError, 0));      // rung 1

        rig.ctrl->advanceTestMonotonicMs(pauseMs + decayMs - 1000);         // +899 s quiet
        const qint64 before = QDateTime::currentMSecsSinceEpoch() / 1000;
        QVERIFY(rig.queryFailed(key, OverpassClient::ServerError, 0));
        const qint64 charged = rig.ctrl->retryAvailableAtUtc() - before;
        QVERIFY2(charged >= 120 && charged <= 121,
                 qPrintable(QStringLiteral("un-decayed ladder charged %1 s, expected rung 2 (120 s)")
                                .arg(charged)));
    }
    {   // LEG 3: an hour of wall clock with the monotonic clock
        // standing still must not decay the ladder: a device clock step is
        // not evidence that a host stopped refusing.
        Rig rig(true, true, false);
        const QueryKey key = admitOne(rig);
        QVERIFY(!key.isEmpty());
        QVERIFY(rig.queryFailed(key, OverpassClient::ServerError, 0));      // rung 1

        const qint64 wallStep = 3600;
        rig.ctrl->advanceTestClockSeconds(wallStep);       // wall only: monotonic frozen
        const qint64 before = QDateTime::currentMSecsSinceEpoch() / 1000 + wallStep;
        QVERIFY(rig.queryFailed(key, OverpassClient::ServerError, 0));
        const qint64 charged = rig.ctrl->retryAvailableAtUtc() - before;
        QVERIFY2(charged >= 120 && charged <= 121,
                 qPrintable(QStringLiteral("a %1 s WALL-clock step decayed the ladder to %2 s -- "
                                           "the decay is reading nowUtc(), not the monotonic clock (T-C08)")
                                .arg(wallStep).arg(charged)));
    }
    {   // ...and a class that does not back off leaves the ladder alone:
        // going offline is not evidence that the host stopped refusing.
        Rig rig(true, true, false);
        const QueryKey key = admitOne(rig);
        QVERIFY(!key.isEmpty());
        QVERIFY(rig.queryFailed(key, OverpassClient::ServerError, 0));      // rung 1
        QVERIFY(rig.queryFailed(key, OverpassClient::NoRoute, 0));          // no backoff
        QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));

        const qint64 before = QDateTime::currentMSecsSinceEpoch() / 1000;
        QVERIFY(rig.queryFailed(key, OverpassClient::ServerError, 0));
        const qint64 charged = rig.ctrl->retryAvailableAtUtc() - before;
        QVERIFY2(charged >= 120 && charged <= 121,
                 qPrintable(QStringLiteral("a NoRoute reset the ladder: charged %1 s").arg(charged)));
    }
}

// A server-provoked ingest failure charges the backoff by the same rule as
// the network path: it runs the decay check and records its own pause end.
// Only the monotonic clock moves:
//   t = 0 s     429: rung 1 (60 s), pause ends at 60 s.
//   t = 1000 s  ingest failure: 940 s of quiet > 900 s, so it decays to
//               rung 1 again, pause ends at 1060 s.
//   t = 1100 s  429: 40 s of quiet, no decay, rung 2 (120 s).
void tst_searchcontroller::theServerProvokedIngestChargeRunsTheDecayAndRecordsItsPauseEnd()
{
    // Derived from the shipped schedule, so this case follows it.
    const int rung1 = QueryPolicy::backoffSeconds(1, 0);
    const int rung2 = QueryPolicy::backoffSeconds(2, 0);
    QVERIFY2(rung2 > rung1, "rung 1 and rung 2 must differ or this case discriminates nothing");
    const qint64 decaySec = qint64(QueryPolicy::kLadderDecaySeconds);

    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());

    // Event 1: the 429 that arms the ladder at rung 1.
    const qint64 t0 = QDateTime::currentMSecsSinceEpoch() / 1000;
    QVERIFY(rig.queryFailed(key, OverpassClient::RateLimited, 0));
    const qint64 charged1 = rig.ctrl->retryAvailableAtUtc() - t0;
    QVERIFY2(charged1 >= rung1 && charged1 <= rung1 + 1,
             qPrintable(QStringLiteral("the first 429 charged %1 s, expected rung 1 (%2 s)")
                            .arg(charged1).arg(rung1)));

    // Event 2: past the pause and past the quiet period, so the decay is
    // owed (40 s of slack for real elapsed time).
    const qint64 quietSec = decaySec + 40;
    rig.ctrl->advanceTestMonotonicMs((qint64(rung1) + quietSec) * 1000);
    const qint64 t1 = QDateTime::currentMSecsSinceEpoch() / 1000;
    QVERIFY(rig.ingestFailed(key, int(ToiletStore::ResponseRejected)));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::BadResponse));
    const qint64 charged2 = rig.ctrl->retryAvailableAtUtc() - t1;

    // Event 3: 40 s after the end of event 2's pause, deep inside the quiet
    // window, so the ladder must climb rather than decay.
    rig.ctrl->advanceTestMonotonicMs(qint64(rung1 + 40) * 1000);
    const qint64 t2 = QDateTime::currentMSecsSinceEpoch() / 1000;
    QVERIFY(rig.queryFailed(key, OverpassClient::RateLimited, 0));
    const qint64 charged3 = rig.ctrl->retryAvailableAtUtc() - t2;

    // (a) The ingest charge recorded its own pause end, so the decay sees
    //     only 40 s of quiet.
    QVERIFY2(charged3 >= rung2 && charged3 <= rung2 + 1,
             qPrintable(QStringLiteral(
                            "T-C08: the 429 that followed the server-provoked ingest charge "
                            "charged %1 s, expected rung 2 (%2 s). The ingest charge before it "
                            "charged %3 s (expected rung 1, %4 s). A charge that does not RECORD "
                            "its own pause END leaves the decay counting, as quiet, time the app "
                            "spent inside a pause of its own -- and decaying the ladder while "
                            "that pause is still in force.")
                            .arg(charged3).arg(rung2).arg(charged2).arg(rung1)));
    // (b) The ingest branch also ran the decay itself.
    QVERIFY2(charged2 >= rung1 && charged2 <= rung1 + 1,
             qPrintable(QStringLiteral(
                            "T-C08: the server-provoked ingest failure charged %1 s after %2 s of "
                            "quiet measured from the previous pause END, expected rung 1 (%3 s). "
                            "The decay check runs on BOTH channels or it is not the same rule on "
                            "both.")
                            .arg(charged2).arg(quietSec).arg(rung1)));
}

// storageResetCount: the only record that the user was told their saved
// results were reset. Both failure shapes are pinned.

// (i) Over-claiming: a fresh controller reports zero resets. (The heap is
// dirtied first as a best-effort probe for an uninitialised member.)
void tst_searchcontroller::freshControllerClaimsNoStorageReset()
{
    {
        QVector<quint8> dirt(64 * 1024, 0xAB);
        QCOMPARE(int(dirt.at(0)), 0xAB);        // not optimised away
    }

    Rig rig(true, false, false);
    QCOMPARE(rig.ctrl->storageResetCount(), 0);
    // The same value by the name QML binds, so a renamed property fails here.
    const QVariant asQmlSeesIt = rig.ctrl->property("storageResetCount");
    QVERIFY2(asQmlSeesIt.isValid(), "storageResetCount is not a Q_PROPERTY");
    QCOMPARE(asQmlSeesIt.toInt(), 0);
}

// (ii) Under-claiming: N databaseWasReset emissions give a count of N and N
// notifications, through the production connection.
void tst_searchcontroller::everyDatabaseResetIsCountedAndNotified()
{
    StorageWorker worker;
    Rig rig(true, false, false, &worker);

    QSignalSpy resetSpy(rig.ctrl, &SearchController::storageResetCountChanged);
    TST_VERIFY_SPY(resetSpy);
    QCOMPARE(rig.ctrl->storageResetCount(), 0);
    QCOMPARE(resetSpy.count(), 0);

    for (int n = 1; n <= 3; ++n) {
        emit worker.databaseWasReset();
        QCOMPARE(rig.ctrl->storageResetCount(), n);
        QCOMPARE(resetSpy.count(), n);
    }
}

// Diagnostic log gate

// With QT_LOGGING_RULES=*=true (set in main()) and the category enabled at
// the Qt level, the diag gate still emits nothing: it is a C++ boolean.
void tst_searchcontroller::diagGateIsAcppBooleanNotALoggingRule()
{
    QVERIFY2(qgetenv("SAILTOILET_DIAG").isEmpty(), "main() must unset SAILTOILET_DIAG for this half");
    QCOMPARE(qgetenv("QT_LOGGING_RULES"), QByteArray("*=true"));
    QLoggingCategory::setFilterRules(QStringLiteral("sailtoilet.diag.warning=true\nsailtoilet.diag.debug=true"));
    // A second QLoggingCategory with the same name gets the same filter
    // decision; asking it avoids naming the app's own category object here.
    QLoggingCategory sameName("sailtoilet.diag");
    QVERIFY2(sameName.isWarningEnabled(), "Qt's filter passes the category: the boolean is the only gate");
    QVERIFY(!Diag::enabled());

    g_diagMessages.clear();
    g_otherSailtoiletMessages.clear();
    g_previousHandler = qInstallMessageHandler(captureHandler);

    // The rig includes an explicit manual action, and the latch is read
    // either side of it, so the zero-leak assertion is backed by evidence
    // that the manual-outcome log statement ran.
    int outcomeBefore = -1;
    int outcomeAfter = -1;

    {
        Rig rig(true, false, true);                             // gate closed, restored centre
        QCoreApplication::processEvents();                      // start, state change
        QVERIFY(rig.candidates(rig.pendingLoadId(), QVector<ToiletRecord>()));
        QVERIFY(rig.freshAreas(QVector<FetchedArea>()));        // request refused, query refused, coverage, state
        QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
        rig.ctrl->dismissError();
        QVERIFY(rig.positionStatus(posValue("Disabled"), 0));
        QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "setNowUtc", Qt::DirectConnection,
                                          Q_ARG(qint64, QDateTime::currentMSecsSinceEpoch() / 1000)));

        // Coverage arrives, then an explicit manual action that the coverage
        // declines. noteManualOutcome() is the only emitter of that log line
        // and it runs exactly here.
        outcomeBefore = rig.ctrl->lastManualOutcome();
        QVector<FetchedArea> covered;
        covered.append(coveringArea(kLat, kLon, rig.radius()));
        QVERIFY(rig.freshAreas(covered));                       // coverage again
        rig.ctrl->setManualCentre(kLat, kLon);                  // manual outcome logged
        outcomeAfter = rig.ctrl->lastManualOutcome();

        rig.net->setNetworkAllowed(true);                       // gate allowed
        rig.net->setNetworkAllowed(false);
    }

    qInstallMessageHandler(g_previousHandler);
    g_previousHandler = nullptr;

    // Control, asserted before the zero: the manual-outcome site was reached.
    QCOMPARE(outcomeBefore, int(SearchController::NoManualOutcome));
    QVERIFY2(outcomeAfter != outcomeBefore,
             "§7.30.1⑤(vi): the manual action inside the capture block did not latch an outcome, "
             "so noteManualOutcome() never ran and the zero below says nothing about ⑫");
    QCOMPARE(outcomeAfter, int(SearchController::ManualDeclinedCovered));

    QVERIFY2(g_diagMessages.isEmpty(),
             qPrintable(QStringLiteral("MIT-LOG-03 leak with SAILTOILET_DIAG unset: ")
                        + g_diagMessages.join(QStringLiteral(" | "))));
    // Control: the handler was live and the other categories did speak (the
    // refusal is a qCWarning in sailtoilet.search), so the zero above is a
    // gate, not a dead handler.
    QVERIFY2(!g_otherSailtoiletMessages.isEmpty(), "capture handler saw nothing at all");
    bool sawClass = false;
    for (int i = 0; i < g_otherSailtoiletMessages.size(); ++i) {
        if (g_otherSailtoiletMessages.at(i).contains(QLatin1String("query failed, class="))) sawClass = true;
    }
    QVERIFY(sawClass);
}

// The scenario the re-exec below runs with SAILTOILET_DIAG=1 (and, as a
// normal test here, with it unset; harmless either way).
void tst_searchcontroller::diagChildScenario()
{
    Rig rig(true, false, true);
    QCoreApplication::processEvents();
    QVERIFY(rig.candidates(rig.pendingLoadId(), QVector<ToiletRecord>()));
    QVERIFY(rig.freshAreas(QVector<FetchedArea>()));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::NotAllowed));
    rig.ctrl->dismissError();
    QCOMPARE(rig.ctrl->state(), int(SearchController::NotSearched));
    rig.net->setNetworkAllowed(true);

    // A second rig with the gate open produces all three shapes of the
    // manual-outcome line: issued, floor decline and coverage decline.
    {
        const double latA = 52.570, lonA = 13.605;
        const double latB = 52.610, lonB = 13.705;
        Rig open(true, true, false);
        QVERIFY(open.start());

        open.ctrl->setManualCentre(latA, lonA);                 // outcome=1 (ManualIssued)
        QCOMPARE(open.ctrl->lastManualOutcome(), int(SearchController::ManualIssued));
        QVector<ToiletRecord> rows;
        rows << recordAt(101, latA, lonA);
        QVERIFY(open.candidates(open.pendingLoadId(), rows));
        QVERIFY(open.model->count() > 0);
        open.client->cancel();

        open.ctrl->advanceTestMonotonicMs(1000);                // inside the 10 s floor
        open.ctrl->setManualCentre(latB, lonB);                 // outcome=4 (floor, rows)
        QCOMPARE(open.ctrl->lastManualOutcome(), int(SearchController::ManualDeclinedFloor));

        QVector<FetchedArea> covered;
        covered.append(coveringArea(latA, lonA, open.radius()));
        QVERIFY(open.freshAreas(covered));
        open.ctrl->advanceTestMonotonicMs(QueryPolicy::kManualQueryFloorMs + 1000);
        open.ctrl->setManualCentre(latA, lonA);                 // outcome=2 (covered, rows)
        QCOMPARE(open.ctrl->lastManualOutcome(), int(SearchController::ManualDeclinedCovered));
    }
}

// Diag::enabled() caches its answer, so the enabled half re-runs this binary
// with SAILTOILET_DIAG=1 and audits the child's output: expected lines
// present, every diag line enum-shaped, nothing coordinate-shaped.
void tst_searchcontroller::diagGateEnabledInReexecutedChild()
{
    QProcess child;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("SAILTOILET_DIAG"), QStringLiteral("1"));
    env.insert(QStringLiteral("QT_LOGGING_RULES"), QStringLiteral("*=true"));
    env.insert(QStringLiteral("TST_SEARCHCONTROLLER_CHILD"), QStringLiteral("1"));
    child.setProcessEnvironment(env);
    child.setProcessChannelMode(QProcess::MergedChannels);
    child.start(QCoreApplication::applicationFilePath(), QStringList() << QStringLiteral("diagChildScenario"));
    QVERIFY2(child.waitForStarted(10000), "could not re-exec the test binary");
    QVERIFY2(child.waitForFinished(60000), "child did not finish");
    const QString out = QString::fromUtf8(child.readAll());
    QVERIFY2(child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0, qPrintable(out));

    // QtTest's own handler prints categorised warnings as
    // "QWARN  : tst::func() sailtoilet.diag: diag: ..."; take the part from
    // the category on.
    QStringList diagLines, appLines;
    const QStringList lines = out.split(QLatin1Char('\n'));
    for (int i = 0; i < lines.size(); ++i) {
        const QString line = lines.at(i);
        const int at = line.indexOf(QLatin1String("sailtoilet."));
        if (at < 0) continue;
        const QString tail = line.mid(at).trimmed();
        appLines << tail;
        if (tail.startsWith(QLatin1String("sailtoilet.diag: "))) diagLines << tail;
    }
    QVERIFY2(!diagLines.isEmpty(), qPrintable(QStringLiteral("no sailtoilet.diag output with SAILTOILET_DIAG=1:\n") + out));

    bool saw1 = false, saw3 = false, saw4 = false, saw11 = false, saw2 = false, saw10 = false;
    bool saw12 = false;
    const QRegExp enumShaped(QStringLiteral("^sailtoilet\\.diag: diag: [A-Za-z ]+( [A-Za-z]+=-?[0-9]+)*$"));
    for (int i = 0; i < diagLines.size(); ++i) {
        const QString &l = diagLines.at(i);
        QVERIFY2(enumShaped.exactMatch(l), qPrintable(QStringLiteral("not enum-shaped: ") + l));
        if (l.contains(QLatin1String("diag: request refused channel="))) saw1 = true;
        if (l.contains(QLatin1String("diag: foreground gate allowed="))) saw2 = true;
        if (l.contains(QLatin1String("diag: query refused verdict="))) saw3 = true;
        if (l.contains(QLatin1String("diag: search state="))) saw4 = true;
        if (l.contains(QLatin1String("diag: coverage evaluated covered="))) saw10 = true;
        if (l.contains(QLatin1String("diag: start hasCentre="))) saw11 = true;
        if (l.contains(QLatin1String("diag: manual outcome="))) saw12 = true;
    }
    QVERIFY2(saw1, "statement 1 (request refused) missing");
    QVERIFY2(saw3, "statement 3 (query refused) missing");
    QVERIFY2(saw4, "statement 4 (search state) missing");
    QVERIFY(saw2 && saw10 && saw11);
    QVERIFY2(saw12, "statement 12 (manual outcome) missing");
    // The manual-outcome line carries the ManualOutcome enum and nothing
    // else. All three shapes the child drove must be present, by value.
    QVERIFY(diagLines.contains(QStringLiteral("sailtoilet.diag: diag: manual outcome=%1")
                               .arg(int(SearchController::ManualIssued))));
    QVERIFY(diagLines.contains(QStringLiteral("sailtoilet.diag: diag: manual outcome=%1")
                               .arg(int(SearchController::ManualDeclinedFloor))));
    QVERIFY(diagLines.contains(QStringLiteral("sailtoilet.diag: diag: manual outcome=%1")
                               .arg(int(SearchController::ManualDeclinedCovered))));
    // "query refused" carries the verdict and the class as enums; "request
    // refused" the channel and verdict.
    QVERIFY(diagLines.contains(QStringLiteral("sailtoilet.diag: diag: query refused verdict=%1 class=%2")
                               .arg(int(NetworkPolicy::GateClosed)).arg(int(OverpassClient::NotAllowed))));
    QVERIFY(diagLines.contains(QStringLiteral("sailtoilet.diag: diag: request refused channel=%1 verdict=%2")
                               .arg(int(NetworkPolicy::OverpassChannel)).arg(int(NetworkPolicy::GateClosed))));
    QVERIFY(diagLines.contains(QStringLiteral("sailtoilet.diag: diag: start hasCentre=1")));

    // Across every app log line of that run, debug included
    // (QT_LOGGING_RULES=*=true): nothing coordinate-shaped.
    const QRegExp coordShaped(QStringLiteral("[0-9]+\\.[0-9]{3,}"));
    for (int i = 0; i < appLines.size(); ++i) {
        QVERIFY2(coordShaped.indexIn(appLines.at(i)) < 0,
                 qPrintable(QStringLiteral("coordinate-shaped number in a log line: ") + appLines.at(i)));
        QVERIFY2(!appLines.at(i).contains(QLatin1String("%s")), qPrintable(appLines.at(i)));
    }
}

// End to end through the real StorageWorker on a real thread

namespace {

struct WorkerThread {
    QThread thread;
    StorageWorker *worker;
    WorkerThread() : worker(new StorageWorker) {
        worker->moveToThread(&thread);
        thread.start();
    }
    bool open(const QString &name) {
        return QMetaObject::invokeMethod(worker, "startAt", Qt::BlockingQueuedConnection,
                                         Q_ARG(QString, QStringLiteral(":memory:")), Q_ARG(QString, name));
    }
    ~WorkerThread() {
        QMetaObject::invokeMethod(worker, "shutdown", Qt::BlockingQueuedConnection);
        thread.quit();
        thread.wait(5000);
        delete worker;
    }
};

QByteArray overpassBody(const QVector<QPair<double, double> > &points, qint64 firstId)
{
    QByteArray b("{\"version\":0.6,\"elements\":[");
    for (int i = 0; i < points.size(); ++i) {
        if (i) b += ',';
        b += QByteArray("{\"type\":\"node\",\"id\":") + QByteArray::number(firstId + i)
             + ",\"lat\":" + QByteArray::number(points.at(i).first, 'f', 6)
             + ",\"lon\":" + QByteArray::number(points.at(i).second, 'f', 6)
             + ",\"tags\":{\"amenity\":\"toilets\"}}";
    }
    b += "]}";
    return b;
}

} // namespace

void tst_searchcontroller::backgroundingMidQueryLetsTheSearchFinish()
{
    // A search already on the wire when the app is minimised is allowed to
    // finish, so the cover shows its results; coming back issues nothing
    // more.
    WorkerThread wt;
    QVERIFY(wt.open(QStringLiteral("tst-sc-bg-finish")));
    Rig rig(true, true, true, wt.worker);
    QCoreApplication::processEvents();
    QTRY_COMPARE(rig.ctrl->state(), int(SearchController::Querying));
    const QueryKey key = keyFor(kLat, kLon, rig.radius());
    QCOMPARE(rig.net->requestCount(), 1);

    QVERIFY(rig.applicationActive(false));
    rig.net->setNetworkAllowed(false);
    QCoreApplication::processEvents();
    QVERIFY(rig.client->busy());                  // still on the wire
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));

    // The answer lands while minimised.
    QVector<QPair<double, double> > pts;
    pts << qMakePair(kLat + 0.001, kLon) << qMakePair(kLat - 0.001, kLon);
    QVERIFY(rig.querySucceeded(key, overpassBody(pts, 5000)));
    QTRY_COMPARE(rig.ctrl->state(), int(SearchController::Ready));
    QTRY_COMPARE(rig.model->count(), 2);          // what the cover reads
    QCOMPARE(rig.net->requestCount(), 1);

    // Back to the foreground: the area is fresh, so nothing is re-asked.
    rig.net->setNetworkAllowed(true);
    QVERIFY(rig.applicationActive(true));
    QTest::qWait(100);                            // the worker's fresh areas land
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Ready));
}

// The only legitimate way to earn Empty: a genuine `elements: []` answer
// ingested by the real store, which writes the coverage row, after which the
// worker answers freshAreasLoaded then candidatesLoaded in order.
void tst_searchcontroller::endToEndEmptyIsEarnedByAGenuineEmptyAnswer()
{
    WorkerThread wt;
    QVERIFY(wt.open(QStringLiteral("tst-sc-e2e-empty")));

    Rig rig(true, true, true, wt.worker);
    QCoreApplication::processEvents();                          // start(): both requests queued
    QCOMPARE(rig.ctrl->state(), int(SearchController::LoadingCache));
    QCOMPARE(rig.net->requestCount(), 0);                       // nothing until the worker answers

    QTRY_COMPARE(rig.ctrl->state(), int(SearchController::Querying));
    QCOMPARE(rig.net->requestCount(), 1);
    const QueryKey key = keyFor(kLat, kLon, rig.radius());
    QCOMPARE(rig.client->currentKey(), key);
    QTest::qWait(50);                                           // the cache's 0 rows land: still Querying
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));

    // The server answers "nothing here" (delivered by name; the pending
    // reply on the silent proxy is what makes the key current).
    QVERIFY(rig.querySucceeded(key, QByteArray("{\"version\":0.6,\"elements\":[]}")));
    QTRY_COMPARE(rig.ctrl->state(), int(SearchController::Empty));
    QCOMPARE(rig.net->requestCount(), 1);                       // earned, and nothing re-asked
    QCOMPARE(rig.ctrl->lastErrorClass(), -1);
    QVERIFY(!rig.ctrl->offlineResults());
    QCOMPARE(rig.model->count(), 0);
}

// The counterpart: a 200 body whose every element is dropped never earns
// coverage, so the controller lands in Error/BadResponse, not Empty.
void tst_searchcontroller::endToEndAllDroppedAnswerIsAnErrorNotEmpty()
{
    WorkerThread wt;
    QVERIFY(wt.open(QStringLiteral("tst-sc-e2e-dropped")));

    Rig rig(true, true, true, wt.worker);
    QCoreApplication::processEvents();
    QTRY_COMPARE(rig.ctrl->state(), int(SearchController::Querying));
    const QueryKey key = keyFor(kLat, kLon, rig.radius());

    // Fifty nodes far outside the requested box; the parser drops each.
    QVector<QPair<double, double> > pts;
    for (int i = 0; i < 50; ++i) pts << qMakePair(48.85 + i * 0.0001, 2.35);
    QVERIFY(rig.querySucceeded(key, overpassBody(pts, 5000)));
    QTRY_COMPARE(rig.ctrl->state(), int(SearchController::Error));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::BadResponse));
    QVERIFY(rig.ctrl->retryAvailableAtUtc() > 0);
    QCOMPARE(rig.model->count(), 0);

    // And with the coverage row absent, a later cache read still cannot
    // say Empty: clear the error and re-read.
    rig.ctrl->dismissError();
    QCOMPARE(rig.ctrl->state(), int(SearchController::NotSearched));
    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "setApplicationActive", Qt::DirectConnection, Q_ARG(bool, false)));
    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "setApplicationActive", Qt::DirectConnection, Q_ARG(bool, true)));
    QTest::qWait(100);                                          // freshAreasLoaded: still no coverage
    QVERIFY(rig.ctrl->state() != int(SearchController::Empty));
}

// followDevice() while the client is busy: an automatic query must never
// cancel the user's manual search, so the coverage check is deferred;
// everything else (mode, persisted flag, centre, cache load) is immediate.
//
// The busy->idle edge is produced by rig.client->cancel(), then the outcome
// is driven by name. The busyChanged spy is read before that edge, so a
// count above one would be a cancel the controller issued.

void tst_searchcontroller::followDeviceWhileBusyDefersCoverageUntilReplyCompletes()
{
    // Exact at 3 dp (AppSettings quantises what it persists) and distinct
    // keys.
    const double latP = 52.570, lonP = 13.605;
    const double latQ = 52.650, lonQ = 13.805;

    Rig rig(true, true, false);
    const QueryKey keyP = keyFor(latP, lonP, rig.radius());
    const QueryKey keyQ = keyFor(latQ, lonQ, rig.radius());
    QVERIFY(keyP != keyQ);
    // Pointer-to-member spies.
    QSignalSpy busySpy(rig.client, &OverpassClient::busyChanged);
    QSignalSpy centreSpy(rig.ctrl, &SearchController::centreChanged);

    // The user's manual search P is in flight.
    rig.ctrl->setManualCentre(latP, lonP);
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(busySpy.count(), 1);                               // request(): idle -> busy
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    QCOMPARE(rig.ctrl->centreMode(), int(SearchController::Manual));
    QCOMPARE(rig.settings->lastCentreManual(), true);

    // A fix at an uncovered point Q arrives while Manual: remembered only.
    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "onFixAccepted", Qt::DirectConnection,
                                      Q_ARG(double, latQ), Q_ARG(double, lonQ), Q_ARG(double, 10.0),
                                      Q_ARG(qint64, QDateTime::currentMSecsSinceEpoch() / 1000)));
    QCOMPARE(rig.net->requestCount(), 1);
    const int centreBefore = centreSpy.count();
    const int candBefore = rig.candSpy->count();

    // The tap: nothing issued, nothing cancelled, and the mode change is not
    // deferred.
    rig.ctrl->followDevice();
    QCOMPARE(rig.net->requestCount(), 1);                       // no second request
    QCOMPARE(busySpy.count(), 1);                               // NO cancel from the controller
    QVERIFY(rig.client->busy());
    QCOMPARE(rig.client->currentKey(), keyP);                   // P is still the in-flight query
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    QCOMPARE(rig.ctrl->centreMode(), int(SearchController::FollowDevice));
    QCOMPARE(rig.settings->lastCentreManual(), false);
    QCOMPARE(rig.settings->lastCentreLat(), latQ);              // persisted centre == Q at 3 dp
    QCOMPARE(rig.settings->lastCentreLon(), lonQ);
    QCOMPARE(rig.ctrl->centreLat(), latQ);
    QCOMPARE(rig.ctrl->centreLon(), lonQ);
    QCOMPARE(centreSpy.count(), centreBefore + 2);              // mode flip + setCentre(Q)
    QCOMPARE(rig.candSpy->count(), candBefore + 1);             // loadFromCache() for Q, now

    // P's reply finishes: busy -> idle arrives while still Querying, so the
    // busy consumer refuses and the flag survives (nothing is issued here).
    rig.client->cancel();
    QCOMPARE(busySpy.count(), 2);
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));

    // ...then succeeded(keyP): keyP is still the in-flight key because no
    // startQuery() ran, so the ingest is not dropped as superseded.
    const int freshBefore = rig.freshSpy->count();
    QVERIFY(rig.querySucceeded(keyP, QByteArray("{\"version\":0.6,\"elements\":[]}")));
    QVERIFY(rig.ingested(keyP, 0, 0));
    QCOMPARE(rig.freshSpy->count(), freshBefore + 1);           // onIngested asks for coverage
    QCOMPARE(rig.net->requestCount(), 1);                       // still nothing
    QCOMPARE(rig.ctrl->state(), int(SearchController::LoadingCache));

    // P's box is fresh and Q's is not -> exactly one automatic query, at Q.
    QVector<FetchedArea> areas;
    areas << coveringArea(latP, lonP, rig.radius());
    QVERIFY(rig.freshAreas(areas));
    QCOMPARE(rig.net->requestCount(), 2);
    QCOMPARE(rig.client->currentKey(), keyQ);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    QCOMPARE(busySpy.count(), 3);                               // request(): idle -> busy, no cancel

    // The flag was cleared before evaluating: another event issues nothing.
    QVERIFY(rig.freshAreas(areas));
    QCOMPARE(rig.net->requestCount(), 2);
}

void tst_searchcontroller::followDeviceWhileBusyIssuesNothingWhenFixIsCovered()
{
    const double latP = 52.570, lonP = 13.605;
    const double latQ = 52.650, lonQ = 13.805;

    Rig rig(true, true, false);
    const QueryKey keyP = keyFor(latP, lonP, rig.radius());
    QSignalSpy busySpy(rig.client, &OverpassClient::busyChanged);

    rig.ctrl->setManualCentre(latP, lonP);
    QCOMPARE(rig.net->requestCount(), 1);
    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "onFixAccepted", Qt::DirectConnection,
                                      Q_ARG(double, latQ), Q_ARG(double, lonQ), Q_ARG(double, 10.0),
                                      Q_ARG(qint64, QDateTime::currentMSecsSinceEpoch() / 1000)));

    rig.ctrl->followDevice();
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(busySpy.count(), 1);                               // no cancel
    QCOMPARE(rig.ctrl->centreMode(), int(SearchController::FollowDevice));
    QCOMPARE(rig.settings->lastCentreManual(), false);
    QCOMPARE(rig.settings->lastCentreLat(), latQ);
    QCOMPARE(rig.settings->lastCentreLon(), lonQ);

    // P completes, and the coverage picture that comes back covers Q too.
    rig.client->cancel();                                       // the busy->idle edge, guarded
    QCOMPARE(rig.net->requestCount(), 1);
    QVERIFY(rig.querySucceeded(keyP, QByteArray("{\"version\":0.6,\"elements\":[]}")));
    QVERIFY(rig.ingested(keyP, 0, 0));
    QVector<FetchedArea> areas;
    areas << coveringArea(latP, lonP, rig.radius()) << coveringArea(latQ, lonQ, rig.radius());
    QVERIFY(rig.freshAreas(areas));
    QCOMPARE(rig.net->requestCount(), 1);                       // zero further requests
    QVERIFY(!rig.client->busy());
    QCOMPARE(busySpy.count(), 2);                               // only the test-side edge

    // And a later event does not resurrect the check.
    QVERIFY(rig.freshAreas(areas));
    QCOMPARE(rig.net->requestCount(), 1);
}

void tst_searchcontroller::followDeviceWhenIdleEvaluatesImmediately()
{
    const double latP = 52.570, lonP = 13.605;
    const double latQ = 52.650, lonQ = 13.805;

    Rig rig(true, true, false);
    const QueryKey keyQ = keyFor(latQ, lonQ, rig.radius());
    QSignalSpy busySpy(rig.client, &OverpassClient::busyChanged);

    // Manual search, then the user cancels it: client idle, controller
    // NotSearched.
    rig.ctrl->setManualCentre(latP, lonP);
    QCOMPARE(rig.net->requestCount(), 1);
    rig.ctrl->cancel();
    QVERIFY(!rig.client->busy());
    QCOMPARE(busySpy.count(), 2);
    QCOMPARE(rig.ctrl->state(), int(SearchController::NotSearched));
    QCOMPARE(rig.ctrl->centreMode(), int(SearchController::Manual));

    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "onFixAccepted", Qt::DirectConnection,
                                      Q_ARG(double, latQ), Q_ARG(double, lonQ), Q_ARG(double, 10.0),
                                      Q_ARG(qint64, QDateTime::currentMSecsSinceEpoch() / 1000)));
    QCOMPARE(rig.net->requestCount(), 1);                       // Manual: the fix changes nothing

    // Idle client: the deferral applies only while busy, so the check runs
    // now.
    rig.ctrl->followDevice();
    QCOMPARE(rig.net->requestCount(), 2);
    QCOMPARE(rig.client->currentKey(), keyQ);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    QCOMPARE(busySpy.count(), 3);                               // request() only, no cancel
    QCOMPARE(rig.ctrl->centreMode(), int(SearchController::FollowDevice));
    QCOMPARE(rig.settings->lastCentreManual(), false);
    QCOMPARE(rig.settings->lastCentreLat(), latQ);
    QCOMPARE(rig.settings->lastCentreLon(), lonQ);
}

// With no remembered fix, followDevice() flips the mode and the persisted
// flag and does nothing else: the last centre is kept, no request, no
// cancel.
void tst_searchcontroller::followDeviceWithoutFixOnlySwitchesMode()
{
    const double latP = 52.570, lonP = 13.605;

    Rig rig(true, true, false);
    QSignalSpy busySpy(rig.client, &OverpassClient::busyChanged);
    QSignalSpy centreSpy(rig.ctrl, &SearchController::centreChanged);

    rig.ctrl->setManualCentre(latP, lonP);
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(busySpy.count(), 1);
    QCOMPARE(rig.settings->lastCentreManual(), true);
    QCOMPARE(rig.settings->lastCentreLat(), latP);
    QCOMPARE(rig.settings->lastCentreLon(), lonP);
    const int centreBefore = centreSpy.count();
    const int candBefore = rig.candSpy->count();

    rig.ctrl->followDevice();                                   // no onFixAccepted ever ran
    QCOMPARE(rig.net->requestCount(), 1);                       // 0 requests
    QCOMPARE(busySpy.count(), 1);                               // 0 cancels
    QVERIFY(rig.client->busy());
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    QCOMPARE(rig.ctrl->centreMode(), int(SearchController::FollowDevice));
    QCOMPARE(rig.settings->lastCentreManual(), false);
    QCOMPARE(rig.settings->hasLastCentre(), true);
    QCOMPARE(rig.settings->lastCentreLat(), latP);              // unchanged
    QCOMPARE(rig.settings->lastCentreLon(), lonP);
    QCOMPARE(rig.ctrl->centreLat(), latP);
    QCOMPARE(rig.ctrl->centreLon(), lonP);
    QCOMPARE(centreSpy.count(), centreBefore + 1);              // the mode flip only
    QCOMPARE(rig.candSpy->count(), candBefore);                 // no loadFromCache()
}

void tst_searchcontroller::followDeviceTwiceIsANoOp()
{
    const double latP = 52.570, lonP = 13.605;
    const double latQ = 52.650, lonQ = 13.805;

    Rig rig(true, true, false);
    QSignalSpy busySpy(rig.client, &OverpassClient::busyChanged);
    QSignalSpy centreSpy(rig.ctrl, &SearchController::centreChanged);

    rig.ctrl->setManualCentre(latP, lonP);
    rig.ctrl->cancel();
    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "onFixAccepted", Qt::DirectConnection,
                                      Q_ARG(double, latQ), Q_ARG(double, lonQ), Q_ARG(double, 10.0),
                                      Q_ARG(qint64, QDateTime::currentMSecsSinceEpoch() / 1000)));
    rig.ctrl->followDevice();                                   // idle: issues Q's query
    QCOMPARE(rig.net->requestCount(), 2);
    QCOMPARE(rig.ctrl->centreMode(), int(SearchController::FollowDevice));
    const int busyBefore = busySpy.count();
    const int centreBefore = centreSpy.count();
    const int candBefore = rig.candSpy->count();
    const int freshBefore = rig.freshSpy->count();
    const int stateBefore = rig.stateSpy->count();

    rig.ctrl->followDevice();                                   // already Follow: early return
    QCOMPARE(rig.net->requestCount(), 2);
    QCOMPARE(busySpy.count(), busyBefore);
    QCOMPARE(centreSpy.count(), centreBefore);
    QCOMPARE(rig.candSpy->count(), candBefore);
    QCOMPARE(rig.freshSpy->count(), freshBefore);
    QCOMPARE(rig.stateSpy->count(), stateBefore);
    QCOMPARE(rig.ctrl->centreMode(), int(SearchController::FollowDevice));
    QCOMPARE(rig.settings->lastCentreManual(), false);
    QCOMPARE(rig.settings->lastCentreLat(), latQ);
    QCOMPARE(rig.settings->lastCentreLon(), lonQ);
}

// The same row when the manual query fails or is cancelled: the deferred
// check survives to the next discrete event (for example resume), so at most
// one further request follows, and the controller never cancels anything.

void tst_searchcontroller::followDeviceWhileBusySurvivesAFailedReplyAndRetriesOnce()
{
    const double latP = 52.570, lonP = 13.605;
    const double latQ = 52.650, lonQ = 13.805;

    Rig rig(true, true, false);
    const QueryKey keyP = keyFor(latP, lonP, rig.radius());
    const QueryKey keyQ = keyFor(latQ, lonQ, rig.radius());
    QVERIFY(keyP != keyQ);
    QSignalSpy busySpy(rig.client, &OverpassClient::busyChanged);
    TST_VERIFY_SPY(busySpy);

    rig.ctrl->setManualCentre(latP, lonP);
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(busySpy.count(), 1);
    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "onFixAccepted", Qt::DirectConnection,
                                      Q_ARG(double, latQ), Q_ARG(double, lonQ), Q_ARG(double, 10.0),
                                      Q_ARG(qint64, QDateTime::currentMSecsSinceEpoch() / 1000)));

    rig.ctrl->followDevice();                                   // the tap, while P is in flight
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(busySpy.count(), 1);                               // NO cancel from the controller
    QCOMPARE(rig.ctrl->centreMode(), int(SearchController::FollowDevice));
    QCOMPARE(rig.settings->lastCentreManual(), false);
    QCOMPARE(rig.settings->lastCentreLat(), latQ);              // not deferred
    QCOMPARE(rig.settings->lastCentreLon(), lonQ);

    // P's reply fails. The busy->idle edge arrives first, while still
    // Querying, so the busy consumer refuses it and the flag survives.
    const int freshBefore = rig.freshSpy->count();
    rig.client->cancel();                                       // the busy->idle edge
    QCOMPARE(busySpy.count(), 2);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    QCOMPARE(rig.net->requestCount(), 1);

    // ...then failed(keyP). NoRoute does not back off, so the later retry is
    // not suppressed and this test measures the deferral, not the backoff.
    QVERIFY(rig.queryFailed(keyP, OverpassClient::NoRoute, 0));
    QCOMPARE(rig.net->requestCount(), 1);                       // failure issues nothing
    QCOMPARE(busySpy.count(), 2);                               // and cancels nothing
    QCOMPARE(rig.freshSpy->count(), freshBefore);               // consumer 1 is NOT reached
    // The search ended in a visible refusal, not left claiming to run.
    QVERIFY(rig.ctrl->state() != int(SearchController::Querying));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::NoRoute));
    QVERIFY(!rig.ctrl->busy());

    // The flag survived to the next discrete event; resume consumes it.
    QVERIFY(rig.applicationActive(false));
    QVERIFY(rig.applicationActive(true));
    QCOMPARE(rig.freshSpy->count(), freshBefore + 1);
    QCOMPARE(rig.net->requestCount(), 1);                       // asking for areas issues nothing

    QVector<FetchedArea> areas;
    areas << coveringArea(latP, lonP, rig.radius());            // P fresh, Q not
    QVERIFY(rig.freshAreas(areas));
    QCOMPARE(rig.net->requestCount(), 2);                       // exactly one more
    QCOMPARE(rig.client->currentKey(), keyQ);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    QCOMPARE(busySpy.count(), 3);                               // request() only, never a cancel

    // Cleared before evaluating: a further event issues nothing.
    QVERIFY(rig.freshAreas(areas));
    QCOMPARE(rig.net->requestCount(), 2);
}

void tst_searchcontroller::followDeviceWhileBusySurvivesAUserCancelAndRetriesOnce()
{
    const double latP = 52.570, lonP = 13.605;
    const double latQ = 52.650, lonQ = 13.805;

    Rig rig(true, true, false);
    const QueryKey keyQ = keyFor(latQ, lonQ, rig.radius());
    QSignalSpy busySpy(rig.client, &OverpassClient::busyChanged);
    TST_VERIFY_SPY(busySpy);

    rig.ctrl->setManualCentre(latP, lonP);
    QCOMPARE(rig.net->requestCount(), 1);
    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "onFixAccepted", Qt::DirectConnection,
                                      Q_ARG(double, latQ), Q_ARG(double, lonQ), Q_ARG(double, 10.0),
                                      Q_ARG(qint64, QDateTime::currentMSecsSinceEpoch() / 1000)));

    rig.ctrl->followDevice();
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(busySpy.count(), 1);
    QCOMPARE(rig.ctrl->centreMode(), int(SearchController::FollowDevice));
    QCOMPARE(rig.settings->lastCentreManual(), false);

    // The user cancels the manual search: the deferred check survives, and
    // the state is re-stated as NotSearched (no cached rows).
    const int freshBefore = rig.freshSpy->count();
    rig.ctrl->cancel();
    QCOMPARE(busySpy.count(), 2);                               // the user's cancel, not ours
    QVERIFY(!rig.client->busy());
    QCOMPARE(rig.net->requestCount(), 1);                       // nothing reissued here
    QCOMPARE(rig.freshSpy->count(), freshBefore);               // consumer 1 is NOT reached
    QCOMPARE(rig.ctrl->state(), int(SearchController::NotSearched));
    QVERIFY(rig.ctrl->state() != int(SearchController::Querying));
    QCOMPARE(rig.ctrl->centreMode(), int(SearchController::FollowDevice));
    QCOMPARE(rig.settings->lastCentreLat(), latQ);
    QCOMPARE(rig.settings->lastCentreLon(), lonQ);

    // Next discrete event: exactly one query, at Q, and only because Q is
    // uncovered.
    QVERIFY(rig.applicationActive(false));
    QVERIFY(rig.applicationActive(true));
    QCOMPARE(rig.freshSpy->count(), freshBefore + 1);
    QVector<FetchedArea> areas;
    areas << coveringArea(latP, lonP, rig.radius());
    QVERIFY(rig.freshAreas(areas));
    QCOMPARE(rig.net->requestCount(), 2);
    QCOMPARE(rig.client->currentKey(), keyQ);
    QCOMPARE(busySpy.count(), 3);

    QVERIFY(rig.freshAreas(areas));
    QCOMPARE(rig.net->requestCount(), 2);                       // fires once per event
}

// The same failure strand with a class that backs off: the deferred check is
// refused by the backoff with a visible countdown, at zero requests.
void tst_searchcontroller::followDeviceWhileBusyIsVisiblyRefusedWhenTheRetryLandsInBackoff()
{
    const double latP = 52.570, lonP = 13.605;
    const double latQ = 52.650, lonQ = 13.805;

    Rig rig(true, true, false);
    const QueryKey keyP = keyFor(latP, lonP, rig.radius());
    QSignalSpy busySpy(rig.client, &OverpassClient::busyChanged);
    TST_VERIFY_SPY(busySpy);

    rig.ctrl->setManualCentre(latP, lonP);
    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "onFixAccepted", Qt::DirectConnection,
                                      Q_ARG(double, latQ), Q_ARG(double, lonQ), Q_ARG(double, 10.0),
                                      Q_ARG(qint64, QDateTime::currentMSecsSinceEpoch() / 1000)));
    rig.ctrl->followDevice();
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(busySpy.count(), 1);

    rig.client->cancel();                                       // busy -> idle, still Querying
    QVERIFY(rig.queryFailed(keyP, OverpassClient::ServerError, 0));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::ServerError));
    QVERIFY(rig.ctrl->retryAvailableAtUtc() > 0);               // backoff is armed
    QCOMPARE(rig.net->requestCount(), 1);

    QVERIFY(rig.applicationActive(false));
    QVERIFY(rig.applicationActive(true));
    QVector<FetchedArea> areas;
    areas << coveringArea(latP, lonP, rig.radius());
    QVERIFY(rig.freshAreas(areas));

    // Refused, visibly: no request spent, no cancel, a countdown on screen.
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(busySpy.count(), 2);                               // only the test-side edge
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::RateLimited));
    QVERIFY(rig.ctrl->retryAvailableAtUtc() > 0);
    QVERIFY(!rig.ctrl->busy());

    // Consumed, not re-armed by a backoff refusal: a further event is silent.
    QVERIFY(rig.freshAreas(areas));
    QCOMPARE(rig.net->requestCount(), 1);
}

// "Search here" is a centre change. Pans under ~1 km snap to the same cell
// and key. Two checks can decline a tap: M1, coverage, and M2, the same-key
// window. Neither applies to refresh().

// (1) A serpentine pan over 3 km x 3 km in 500 m steps with a tap at every
// step: the number of requests is bounded by the grid, not by the floor.
void tst_searchcontroller::aPanAndTapSessionIsBoundedByTheGridNotByTheFloor()
{
    Rig rig(true, true, false);
    const int radius = rig.radius();

    // 500 m steps. 3 km / 500 m = 6 intervals, so 7 positions per axis.
    const double stepLat = 500.0 / 111320.0;
    const double stepLon = 500.0 / (111320.0 * 0.6083);     // cos(52.52 deg)
    const int side = 7;

    QVector<FetchedArea> areas;
    int taps = 0;
    int accepted = 0;
    for (int row = 0; row < side; ++row) {
        for (int col = 0; col < side; ++col) {
            // Serpentine, so consecutive taps are always one step apart.
            const int c = (row % 2 == 0) ? col : (side - 1 - col);
            const double lat = kLat + row * stepLat;
            const double lon = kLon + c * stepLon;

            rig.client->cancel();                            // free the single slot
            rig.ctrl->advanceTestMonotonicMs(11000);         // past the 10 s floor
            ++taps;

            const int before = rig.net->requestCount();
            rig.ctrl->setManualCentre(lat, lon);
            if (rig.net->requestCount() == before) {
                // Declined by M1 or M2. The tap still has a visible effect:
                // the centre moved and the cache was repainted for it.
                QCOMPARE(rig.ctrl->centreLat(), lat);
                QCOMPARE(rig.ctrl->centreLon(), lon);
                continue;
            }
            ++accepted;
            const QueryKey k = keyFor(lat, lon, radius);
            QCOMPARE(rig.client->currentKey(), k);
            // Driven in the worker's own order: the host's answer (which
            // stamps M2), then its ingest, then the coverage it earns (M1).
            QVERIFY(rig.querySucceeded(k, kEmptyOverpassBody));
            QVERIFY(rig.ingested(k, 1, 0));                  // the answer
            areas.append(coveringArea(lat, lon, radius));
            QVERIFY(rig.freshAreas(areas));                  // ...and its coverage
        }
    }

    QCOMPARE(taps, side * side);
    QCOMPARE(rig.net->requestCount(), accepted);
    // The bound: the 10 s floor alone could not stop any of these taps,
    // because 11 s had passed.
    QVERIFY2(accepted <= 28,
             qPrintable(QStringLiteral("%1 taps spent %2 requests; US-15 bounds the session at 28")
                            .arg(taps).arg(accepted)));
    QVERIFY2(accepted < taps,
             "every tap still spent a request -- neither consult is in the manual path");
    // ...and no more requests than distinct cells.
    QSet<QueryKey> cells;
    for (int row = 0; row < side; ++row) {
        for (int col = 0; col < side; ++col) {
            cells.insert(keyFor(kLat + row * stepLat, kLon + col * stepLon, radius));
        }
    }
    QVERIFY2(accepted <= cells.size(),
             qPrintable(QStringLiteral("%1 requests for %2 distinct cells")
                            .arg(accepted).arg(cells.size())));
    // Still well inside the rolling-hour breaker, so nothing here is being
    // suppressed by the breaker instead.
    QVERIFY(accepted < NetworkPolicy::overpassWindowLimit());
}

// (2) M1 alone. One answered query at a snapped centre, then a 300 m pan and
// a tap: zero requests, yet the centre moved and the markers re-sorted. The
// M2 window is allowed to expire first, so only coverage declines the tap.
void tst_searchcontroller::coverageAloneDeclinesARepeatTap()
{
    Rig rig(true, true, false);
    const int radius = rig.radius();

    rig.ctrl->setManualCentre(kLat, kLon);
    QCOMPARE(rig.net->requestCount(), 1);
    const QueryKey k = keyFor(kLat, kLon, radius);
    QCOMPARE(rig.client->currentKey(), k);
    QVERIFY(rig.querySucceeded(k, kEmptyOverpassBody));       // stamps M2
    QVERIFY(rig.ingested(k, 3, 0));
    QVector<FetchedArea> areas;
    areas.append(coveringArea(kLat, kLon, radius));
    QVERIFY(rig.freshAreas(areas));
    rig.client->cancel();

    // Let the M2 window lapse: from here only M1 can decline.
    rig.ctrl->advanceTestMonotonicMs(QueryPolicy::kSameKeyRepeatMs + 1000);
    QVERIFY(QueryPolicy::circleCovered(kLat, kLon, radius, areas,
                                       QDateTime::currentMSecsSinceEpoch() / 1000));

    const double panLat = kLat + 300.0 / 111320.0;           // ~300 m north
    QSignalSpy centreSpy(rig.ctrl, &SearchController::centreChanged);
    TST_VERIFY_SPY(centreSpy);
    const int candBefore = rig.candSpy->count();

    rig.ctrl->setManualCentre(panLat, kLon);

    QCOMPARE(rig.net->requestCount(), 1);                    // zero new requests
    QVERIFY(!rig.client->busy());
    // ...and the tap was not a no-op: the centre moved and was persisted,
    // the model's reference moved with it, and the cache was re-read.
    QCOMPARE(rig.ctrl->centreLat(), panLat);
    QCOMPARE(rig.ctrl->centreMode(), int(SearchController::Manual));
    QVERIFY(centreSpy.count() > 0);
    QCOMPARE(rig.candSpy->count(), candBefore + 1);
    QCOMPARE(rig.settings->lastCentreManual(), true);
    // A decline is not a refusal: no error is set or cleared.
    QCOMPARE(rig.ctrl->lastErrorClass(), -1);
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));
}

// (3) M2 after a failed ingest: no coverage was recorded and a local fault
// charges no backoff, so only M2 stops repeat taps. One request in the first
// 60 s, not six.
void tst_searchcontroller::theSameKeyWindowCoversAFailedIngest()
{
    Rig rig(true, true, false);
    const int radius = rig.radius();

    rig.ctrl->setManualCentre(kLat, kLon);
    QCOMPARE(rig.net->requestCount(), 1);
    const QueryKey k = keyFor(kLat, kLon, radius);
    QCOMPARE(rig.client->currentKey(), k);

    // The host answered, and the ingest of that answer then failed locally.
    QVERIFY(rig.querySucceeded(k, kEmptyOverpassBody));
    QVERIFY(rig.ingestFailed(k, int(ToiletStore::StorageUnavailable)));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::StorageError));

    // The three other things that could decline a repeat tap, each shown
    // absent, so only M2 can decline below:
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));    // no backoff charged...
    QVERIFY(!rig.ctrl->retryPending());                      // ...so the controls are live
    QVERIFY(!QueryPolicy::circleCovered(kLat, kLon, radius, QVector<FetchedArea>(),
                                        QDateTime::currentMSecsSinceEpoch() / 1000));

    // Five more taps at the same snapped centre, 11 s apart: inside the 60 s
    // window and outside the 10 s manual floor.
    for (int i = 0; i < 5; ++i) {
        rig.client->cancel();
        rig.ctrl->advanceTestMonotonicMs(11000);
        QCOMPARE(keyFor(kLat + i * 0.0001, kLon, radius), k);  // same cell, same key
        rig.ctrl->setManualCentre(kLat + i * 0.0001, kLon);
    }
    QVERIFY2(rig.net->requestCount() == 1,
             qPrintable(QStringLiteral("six taps of one byte-identical key in 55 s after a "
                                       "StorageError spent %1 requests, not 1")
                            .arg(rig.net->requestCount())));
    // A decline is not a refusal: the StorageError on screen is neither
    // replaced nor restated.
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::StorageError));
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));

    // ...and past the window the identical tap issues again: a storage fault
    // must not lock the user out of asking.
    rig.client->cancel();
    rig.ctrl->advanceTestMonotonicMs(QueryPolicy::kSameKeyRepeatMs);
    rig.ctrl->setManualCentre(kLat, kLon);
    QCOMPARE(rig.net->requestCount(), 2);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
}

// (3b) M2 before the coverage load returns: the ingest succeeded but M1 only
// sees it once the asynchronous load lands (never, in this rig); M2 is
// stamped synchronously and covers the lag.
void tst_searchcontroller::theSameKeyWindowCoversWhatCoverageCannot()
{
    Rig rig(true, true, false);
    const int radius = rig.radius();

    rig.ctrl->setManualCentre(kLat, kLon);
    QCOMPARE(rig.net->requestCount(), 1);
    const QueryKey k = keyFor(kLat, kLon, radius);
    QVERIFY(rig.querySucceeded(k, kEmptyOverpassBody));       // stamps M2
    QVERIFY(rig.ingested(k, 3, 0));
    // The coverage load is never answered, so M1 can decline nothing.
    QVERIFY(!QueryPolicy::circleCovered(kLat, kLon, radius, QVector<FetchedArea>(),
                                        QDateTime::currentMSecsSinceEpoch() / 1000));

    // Five more taps at the same snapped centre, 11 s apart: inside the 60 s
    // window and outside the 10 s floor.
    for (int i = 0; i < 5; ++i) {
        rig.client->cancel();
        rig.ctrl->advanceTestMonotonicMs(11000);
        rig.ctrl->setManualCentre(kLat + i * 0.0001, kLon);   // same cell, same key
        QCOMPARE(keyFor(kLat + i * 0.0001, kLon, radius), k);
        QCOMPARE(rig.net->requestCount(), 1);                 // ONE, not six
    }
    QCOMPARE(rig.ctrl->lastErrorClass(), -1);                 // and nothing was said

    // Past the window the identical tap issues again: a window, not a wedge.
    rig.client->cancel();
    rig.ctrl->advanceTestMonotonicMs(QueryPolicy::kSameKeyRepeatMs);
    rig.ctrl->setManualCentre(kLat, kLon);
    QCOMPARE(rig.net->requestCount(), 2);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));

    // The window remembers an answer the app has, so clearing the cache
    // clears it too and the next tap is honoured.
    QVERIFY(rig.querySucceeded(k, kEmptyOverpassBody));
    QVERIFY(rig.ingested(k, 3, 0));
    rig.client->cancel();
    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "onCacheCleared", Qt::DirectConnection));
    rig.ctrl->advanceTestMonotonicMs(11000);
    rig.ctrl->setManualCentre(kLat, kLon);
    QCOMPARE(rig.net->requestCount(), 3);
}

// (4) M2 is monotonic: a device clock step must not re-open the window; only
// real elapsed time may.
void tst_searchcontroller::theSameKeyWindowIsMonotonicNotWallClock()
{
    Rig rig(true, true, false);
    const int radius = rig.radius();

    rig.ctrl->setManualCentre(kLat, kLon);
    QCOMPARE(rig.net->requestCount(), 1);
    const QueryKey k = keyFor(kLat, kLon, radius);
    QVERIFY(rig.querySucceeded(k, kEmptyOverpassBody));       // stamps M2
    QVERIFY(rig.ingested(k, 3, 0));

    // +11 s monotonic: inside the window, declined.
    rig.client->cancel();
    rig.ctrl->advanceTestMonotonicMs(11000);
    rig.ctrl->setManualCentre(kLat, kLon);
    QCOMPARE(rig.net->requestCount(), 1);

    // +1 h of wall clock with the monotonic clock frozen: still declined.
    // (The 10 s floor is monotonic too and 11 s have passed on it, so only M2
    // refuses this tap.)
    rig.ctrl->advanceTestClockSeconds(3600);
    rig.ctrl->setManualCentre(kLat, kLon);
    QVERIFY2(rig.net->requestCount() == 1,
             "an hour of WALL clock re-opened the same-key window -- it is reading nowUtc()");

    // ...and forward monotonic time does open it.
    rig.ctrl->advanceTestMonotonicMs(QueryPolicy::kSameKeyRepeatMs);
    rig.ctrl->setManualCentre(kLat, kLon);
    QCOMPARE(rig.net->requestCount(), 2);
}

// (5) refresh() is subject to the 10 s floor, backoff and the breaker, and to
// nothing else: not coverage, not the same-key window. A user who asks again
// is answered again.
void tst_searchcontroller::refreshIsUntouchedByBothConsults()
{
    Rig rig(true, true, false);
    const int radius = rig.radius();

    rig.ctrl->setManualCentre(kLat, kLon);
    QCOMPARE(rig.net->requestCount(), 1);
    const QueryKey k = keyFor(kLat, kLon, radius);
    QVERIFY(rig.querySucceeded(k, kEmptyOverpassBody));       // stamps M2
    QVERIFY(rig.ingested(k, 3, 0));
    QVector<FetchedArea> areas;
    areas.append(coveringArea(kLat, kLon, radius));
    QVERIFY(rig.freshAreas(areas));                          // fully covered
    rig.client->cancel();

    // Both consults are live: a TAP at this centre is declined...
    rig.ctrl->advanceTestMonotonicMs(11000);
    rig.ctrl->setManualCentre(kLat, kLon);
    QCOMPARE(rig.net->requestCount(), 1);

    // ...and refresh() at the same instant issues exactly one.
    rig.ctrl->refresh();
    QCOMPARE(rig.net->requestCount(), 2);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    QCOMPARE(rig.client->currentKey(), k);

    // And again, past the floor, still covered and still inside the window.
    rig.client->cancel();
    rig.ctrl->advanceTestMonotonicMs(11000);
    rig.ctrl->refresh();
    QCOMPARE(rig.net->requestCount(), 3);
}

// (6) A tap taken while in backoff leaves lastCentreLat, lastCentreLon and
// lastCentreManual unchanged in settings and emits no resultsChanged.
void tst_searchcontroller::aTapRefusedInBackoffPersistsNothing()
{
    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);                      // centre restored by start()
    QVERIFY(!key.isEmpty());
    QVERIFY(rig.queryFailed(key, OverpassClient::ServerError, 0));
    QVERIFY(rig.ctrl->retryPending());
    rig.client->cancel();

    // The exact bytes settings.conf holds, read back through AppSettings.
    const double persistedLat = rig.settings->lastCentreLat();
    const double persistedLon = rig.settings->lastCentreLon();
    const bool persistedManual = rig.settings->lastCentreManual();
    const double centreLat = rig.ctrl->centreLat();
    const double centreLon = rig.ctrl->centreLon();
    const int centreMode = rig.ctrl->centreMode();

    QSignalSpy resultsSpy(rig.ctrl, &SearchController::resultsChanged);
    TST_VERIFY_SPY(resultsSpy);
    QSignalSpy centreSpy(rig.ctrl, &SearchController::centreChanged);
    TST_VERIFY_SPY(centreSpy);
    const int candBefore = rig.candSpy->count();
    const int requests = rig.net->requestCount();

    // A tap far away and uncovered, so only the backoff can refuse it.
    const double tapLat = 52.650, tapLon = 13.805;
    QVERIFY(keyFor(tapLat, tapLon, rig.radius()) != key);
    rig.ctrl->advanceTestMonotonicMs(QueryPolicy::kManualQueryFloorMs * 10);
    rig.ctrl->setManualCentre(tapLat, tapLon);

    QCOMPARE(rig.net->requestCount(), requests);             // nothing spent
    QCOMPARE(rig.settings->lastCentreLat(), persistedLat);   // byte-unchanged
    QCOMPARE(rig.settings->lastCentreLon(), persistedLon);
    QCOMPARE(rig.settings->lastCentreManual(), persistedManual);
    QCOMPARE(rig.ctrl->centreLat(), centreLat);
    QCOMPARE(rig.ctrl->centreLon(), centreLon);
    QCOMPARE(rig.ctrl->centreMode(), centreMode);
    QCOMPARE(centreSpy.count(), 0);
    QCOMPARE(resultsSpy.count(), 0);                         // no map repaint
    QCOMPARE(rig.candSpy->count(), candBefore);              // no cache read

    // ...and the refusal was visible, in the existing vocabulary: the
    // countdown is on screen, with no new state and no new string.
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::RateLimited));
    QVERIFY(rig.ctrl->retryPending());
    QVERIFY(!rig.ctrl->retryWaitText().isEmpty());
}

// (7) A declined tap stamps no manual floor: the floor is stamped only by an
// issued request.
void tst_searchcontroller::aDeclinedTapStampsNoFloor()
{
    Rig rig(true, true, false);
    const int radius = rig.radius();

    // t0: an issued request stamps the floor.
    rig.ctrl->setManualCentre(kLat, kLon);
    QCOMPARE(rig.net->requestCount(), 1);
    const QueryKey k = keyFor(kLat, kLon, radius);
    QVERIFY(rig.ingested(k, 3, 0));
    QVector<FetchedArea> areas;
    areas.append(coveringArea(kLat, kLon, radius));
    QVERIFY(rig.freshAreas(areas));
    rig.client->cancel();

    // t0 + 9 s: the floor is alive; refresh() is still inside it.
    rig.ctrl->advanceTestMonotonicMs(9000);
    rig.ctrl->refresh();
    QCOMPARE(rig.net->requestCount(), 1);

    // t0 + 11 s: a tap declined by coverage with the floor open. It never
    // reaches startQuery().
    rig.ctrl->advanceTestMonotonicMs(2000);
    const int candBefore = rig.candSpy->count();
    rig.ctrl->setManualCentre(kLat, kLon);
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(rig.candSpy->count(), candBefore + 1);   // declined, not refused

    // t0 + 16 s: refresh() issues, because the floor is measured from the
    // last issued request at t0. Had the declined tap stamped it, this would
    // be 5 s past a 10 s floor and refused.
    rig.ctrl->advanceTestMonotonicMs(5000);
    rig.ctrl->refresh();
    QVERIFY2(rig.net->requestCount() == 2,
             "the declined tap stamped the manual floor -- a decline is not a refusal "
             "and must not restart it (MIT-POL-15(e))");
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
}

// The manual-outcome latch: when "Search here" decides not to query, the
// decision is recorded in lastManualOutcome and a diagnostic line. The latch
// never changes what is issued; each test re-checks the request count.

// QmlSurfaceAllowlist.h cannot see a read-only property or a Q_ENUM arriving
// or leaving, so lastManualOutcome and ManualOutcome are pinned here against
// the meta-object.
void tst_searchcontroller::theManualOutcomeSurfaceIsPinnedAgainstTheMetaObject()
{
    // The meta-object half needs no instance; the rig is declared first only
    // to match every other test function.
    Rig rig(true, true, false);

    const QMetaObject &mo = SearchController::staticMetaObject;

    // Present, int-typed, read-only, with its own NOTIFY.
    const int ip = mo.indexOfProperty("lastManualOutcome");
    QVERIFY2(ip >= 0, "AC-17.8: lastManualOutcome is not a Q_PROPERTY");
    QCOMPARE(QByteArray(mo.property(ip).typeName()), QByteArray("int"));
    QVERIFY2(!mo.property(ip).isWritable(),
             "lastManualOutcome must stay READ-ONLY: a writable property is a second writer for a "
             "latch whose whole value is that exactly one function writes it");
    QVERIFY(mo.property(ip).hasNotifySignal());
    QCOMPARE(mo.property(ip).notifySignal().name(), QByteArray("lastManualOutcomeChanged"));

    // The enumerator and its seven key/value pairs, exactly, as State gets in
    // stateEnumHasExactlyNineNamedValues(). A value appended without a QML
    // arm would fall to a terminal statement.
    const int ie = mo.indexOfEnumerator("ManualOutcome");
    QVERIFY2(ie >= 0, "ManualOutcome is not a Q_ENUM -- QML cannot name its values");
    const QMetaEnum e = mo.enumerator(ie);
    QCOMPARE(e.keyCount(), 7);
    struct Row { const char *name; int value; };
    const Row rows[] = {
        { "NoManualOutcome",                0 },
        { "ManualIssued",                   1 },
        { "ManualDeclinedCovered",          2 },
        { "ManualDeclinedAnsweredRecently", 3 },
        { "ManualDeclinedFloor",            4 },
        { "ManualDeclinedPause",            5 },
        { "ManualDeclinedBusy",             6 },
    };
    for (int i = 0; i < 7; ++i) {
        QCOMPARE(QByteArray(e.key(i)), QByteArray(rows[i].name));
        QCOMPARE(e.value(i), rows[i].value);
        QCOMPARE(e.keyToValue(rows[i].name), rows[i].value);
    }

    // The three helpers are absent from the meta-object entirely: a private
    // slot would pass the QML allowlist and still be invokable by name.
    QCOMPARE(mo.indexOfMethod("noteManualOutcome(ManualOutcome)"), -1);
    QCOMPARE(mo.indexOfMethod("withdrawManualOutcome()"), -1);
    QCOMPARE(mo.indexOfMethod("rowsOnScreen()"), -1);
    for (int i = 0; i < mo.methodCount(); ++i) {
        const QByteArray n = mo.method(i).name();
        QVERIFY2(n != "noteManualOutcome" && n != "withdrawManualOutcome" && n != "rowsOnScreen",
                 mo.className());
    }

    // The name QML binds resolves through the meta-object, and a fresh
    // controller has nothing to report.
    QCOMPARE(rig.ctrl->property("lastManualOutcome").toInt(),
             int(SearchController::NoManualOutcome));
    QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::NoManualOutcome));
}

// A coverage decline latches its reason, and a second decline for the same
// reason notifies again (it is about a new tap).
void tst_searchcontroller::aCoverageDeclineLatchesItsReasonAndSaysItEveryTime()
{
    Rig rig(true, true, false);
    const int radius = rig.radius();

    rig.ctrl->setManualCentre(kLat, kLon);
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::ManualIssued));
    const QueryKey k = keyFor(kLat, kLon, radius);
    QVERIFY(rig.querySucceeded(k, kEmptyOverpassBody));        // stamps M2
    QVERIFY(rig.ingested(k, 3, 0));
    QVector<FetchedArea> areas;
    areas.append(coveringArea(kLat, kLon, radius));
    QVERIFY(rig.freshAreas(areas));
    rig.client->cancel();

    // Let M2 lapse entirely: past this point only M1 can decline.
    rig.ctrl->advanceTestMonotonicMs(QueryPolicy::kSameKeyRepeatMs + 1000);

    const double panLat = kLat + 300.0 / 111320.0;            // ~300 m north
    QSignalSpy noteSpy(rig.ctrl, &SearchController::lastManualOutcomeChanged);
    TST_VERIFY_SPY(noteSpy);

    rig.ctrl->setManualCentre(panLat, kLon);

    QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::ManualDeclinedCovered));
    QCOMPARE(noteSpy.count(), 1);                             // exactly one
    QCOMPARE(rig.net->requestCount(), 1);                     // zero new requests
    // A decline sets and clears no error.
    QCOMPARE(rig.ctrl->lastErrorClass(), -1);
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));

    // The second declined tap, same reason: the value does not move and the
    // NOTIFY fires anyway. A guarded emit would make every tap after the
    // first silent.
    rig.ctrl->setManualCentre(panLat + 0.00001, kLon);
    QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::ManualDeclinedCovered));
    QCOMPARE(noteSpy.count(), 2);
    QCOMPARE(rig.net->requestCount(), 1);
}

// A declined tap notifies its outcome last, after the centre and state have
// settled. Emission order is recorded by lambdas into one list (QSignalSpy
// cannot express order), for both a bare screen and rows on screen.
void tst_searchcontroller::aDeclinedTapNotifiesItsOutcomeLastOfAll()
{
    // Declared before the Rig on purpose: the lambdas below capture it by
    // reference, and ~Rig() cancels the client while the controller is still
    // connected, which may append to it. It must outlive the Rig.
    QStringList tags;

    Rig rig(true, true, false);
    const int radius = rig.radius();

    // The coverage-decline setup: issue once, answer it, record the
    // coverage, then let the M2 window lapse so only coverage can decline.
    rig.ctrl->setManualCentre(kLat, kLon);
    QCOMPARE(rig.net->requestCount(), 1);
    const QueryKey k = keyFor(kLat, kLon, radius);
    QVERIFY(rig.querySucceeded(k, kEmptyOverpassBody));
    QVERIFY(rig.ingested(k, 3, 0));
    QVector<FetchedArea> areas;
    areas.append(coveringArea(kLat, kLon, radius));
    QVERIFY(rig.freshAreas(areas));
    rig.client->cancel();
    rig.ctrl->advanceTestMonotonicMs(QueryPolicy::kSameKeyRepeatMs + 1000);

    connect(rig.ctrl, &SearchController::centreChanged, rig.ctrl,
            [&tags]() { tags.append(QStringLiteral("centre")); });
    connect(rig.ctrl, &SearchController::stateChanged, rig.ctrl,
            [&tags, &rig]() {
                tags.append(QStringLiteral("state=%1").arg(rig.ctrl->state()));
            });
    connect(rig.ctrl, &SearchController::lastManualOutcomeChanged, rig.ctrl,
            [&tags, &rig]() {
                tags.append(QStringLiteral("outcome=%1").arg(rig.ctrl->lastManualOutcome()));
            });

    const QString outcomeTag =
        QStringLiteral("outcome=%1").arg(int(SearchController::ManualDeclinedCovered));

    // ---- shape 1: a bare screen ------------------------------------------
    // Zero rows, so loadFromCache() makes a state transition of its own. All
    // three emissions are recorded and the outcome must be the last.
    QVERIFY(rig.candidates(rig.pendingLoadId(), QVector<ToiletRecord>()));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Empty));   // earned, and bare
    QCOMPARE(rig.model->count(), 0);
    tags.clear();

    const double panLat = kLat + 300.0 / 111320.0;               // ~300 m north
    rig.ctrl->setManualCentre(panLat, kLon);

    QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::ManualDeclinedCovered));
    QCOMPARE(rig.net->requestCount(), 1);                        // a decline, not a query
    QCOMPARE(tags.join(QStringLiteral(", ")),
             QStringLiteral("centre, state=%1, %2")
                 .arg(int(SearchController::LoadingCache)).arg(outcomeTag));
    QVERIFY2(tags.last() == outcomeTag,
             qPrintable(QStringLiteral("C11: a declined tap announced its outcome before it had "
                                       "finished moving. The sequence was [%1]; the NOTIFY must be "
                                       "LAST so that an observer woken by it sees a fully settled "
                                       "controller -- the centre it will read and the state it "
                                       "will read are both already the new ones.")
                            .arg(tags.join(QStringLiteral(", ")))));

    // ---- shape 2: rows on screen -----------------------------------------
    // The declined tap above repainted the cache, so there is a load to
    // answer with a row.
    QVector<ToiletRecord> rows;
    rows << recordAt(1, panLat, kLon);
    QVERIFY(rig.candidates(rig.pendingLoadId(), rows));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Ready));
    QVERIFY(rig.model->count() > 0);                             // THE screen IS NOT bare
    tags.clear();

    rig.ctrl->setManualCentre(panLat + 0.00001, kLon);

    QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::ManualDeclinedCovered));
    QCOMPARE(rig.net->requestCount(), 1);
    // No state line here, so the sequence is two long.
    QCOMPARE(tags.join(QStringLiteral(", ")), QStringLiteral("centre, %1").arg(outcomeTag));
    QVERIFY2(tags.last() == outcomeTag,
             qPrintable(QStringLiteral("C11 (rows on screen): the sequence was [%1]")
                            .arg(tags.join(QStringLiteral(", ")))));
}

// M2 alone declines (the coverage load is never answered), and then the tie:
// when both checks are true the latch reports `covered`, the broader and
// longer-lived fact.
void tst_searchcontroller::aSameKeyDeclineLatchesAnsweredRecentlyAndCoveredWinsATie()
{
    Rig rig(true, true, false);
    const int radius = rig.radius();

    rig.ctrl->setManualCentre(kLat, kLon);
    QCOMPARE(rig.net->requestCount(), 1);
    const QueryKey k = keyFor(kLat, kLon, radius);
    QVERIFY(rig.querySucceeded(k, kEmptyOverpassBody));        // stamps M2
    QVERIFY(rig.ingested(k, 3, 0));
    // The coverage load is never answered: m_freshAreas stays empty.
    QVERIFY(!QueryPolicy::circleCovered(kLat, kLon, radius, QVector<FetchedArea>(),
                                        QDateTime::currentMSecsSinceEpoch() / 1000));
    rig.client->cancel();
    rig.ctrl->advanceTestMonotonicMs(11000);                  // past the floor, inside M2

    QSignalSpy noteSpy(rig.ctrl, &SearchController::lastManualOutcomeChanged);
    TST_VERIFY_SPY(noteSpy);
    rig.ctrl->setManualCentre(kLat, kLon);                    // same key

    QCOMPARE(rig.ctrl->lastManualOutcome(),
             int(SearchController::ManualDeclinedAnsweredRecently));
    QCOMPARE(noteSpy.count(), 1);
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(rig.ctrl->lastErrorClass(), -1);

    // The tie: coverage arrives while the same-key window is still open, so
    // both checks are true for the next tap.
    QVector<FetchedArea> areas;
    areas.append(coveringArea(kLat, kLon, radius));
    QVERIFY(rig.freshAreas(areas));
    QCOMPARE(rig.net->requestCount(), 1);                     // covered: nothing issued
    QVERIFY(QueryPolicy::circleCovered(kLat, kLon, radius, areas,
                                       QDateTime::currentMSecsSinceEpoch() / 1000));
    rig.ctrl->advanceTestMonotonicMs(1000);                   // still inside M2's 60 s
    rig.ctrl->setManualCentre(kLat, kLon);

    QVERIFY2(rig.ctrl->lastManualOutcome() == int(SearchController::ManualDeclinedCovered),
             "ADR-057: with BOTH suppressors true the latch reports `covered` -- coverage is the "
             "broader and longer-lived fact. This precedence is settled; do not re-decide it.");
    QCOMPARE(noteSpy.count(), 2);
    QCOMPARE(rig.net->requestCount(), 1);
}

// A floor refusal with rows on screen changes no state at all; the latch is
// its only observable. Both facts are asserted together: the latch moves and
// the state does not.
void tst_searchcontroller::theFloorWithRowsLatchesItsReasonAndStillRenamesNothing()
{
    const double latA = 52.570, lonA = 13.605;
    const double latB = 52.610, lonB = 13.705;

    Rig rig(true, true, false);
    QVERIFY(keyFor(latA, lonA, rig.radius()) != keyFor(latB, lonB, rig.radius()));

    // Tap 1 issues; the floor is stamped only now.
    rig.ctrl->setManualCentre(latA, lonA);
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::ManualIssued));

    // Settle it without recording coverage and without stamping M2 (NoRoute
    // fails without backoff, so only the floor can refuse tap 2), and put
    // rows on screen so "state unchanged" is a real assertion.
    QVERIFY(rig.queryFailed(keyFor(latA, lonA, rig.radius()), OverpassClient::NoRoute, 0));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
    QVector<ToiletRecord> rows;
    rows << recordAt(11, latA, lonA);
    QVERIFY(rig.candidates(rig.pendingLoadId(), rows));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Ready));
    QVERIFY(rig.model->count() > 0);
    rig.client->cancel();
    QVERIFY(!rig.client->busy());                             // the floor, not `busy`

    const int stateBefore = rig.ctrl->state();
    const int errorClassBefore = rig.ctrl->lastErrorClass();
    const QString errorTextBefore = rig.ctrl->lastErrorText();
    QSignalSpy stateSpy(rig.ctrl, &SearchController::stateChanged);
    TST_VERIFY_SPY(stateSpy);
    QSignalSpy noteSpy(rig.ctrl, &SearchController::lastManualOutcomeChanged);
    TST_VERIFY_SPY(noteSpy);

    // Tap 2, at t0 + 9 s: inside the 10 s floor, rows on screen.
    rig.ctrl->advanceTestMonotonicMs(QueryPolicy::kManualQueryFloorMs - 1000);
    rig.ctrl->setManualCentre(latB, lonB);

    // (a) The latch moved, and it names the floor.
    QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::ManualDeclinedFloor));
    QCOMPARE(noteSpy.count(), 1);

    // (b) And nothing else did.
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(rig.ctrl->state(), stateBefore);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Ready));
    QCOMPARE(stateSpy.count(), 0);                            // NO transition at all
    QCOMPARE(rig.ctrl->lastErrorClass(), errorClassBefore);
    QCOMPARE(rig.ctrl->lastErrorText(), errorTextBefore);
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));     // no countdown invented
    QCOMPARE(rig.ctrl->centreLat(), latA);                    // nothing moved, nothing persisted
    QCOMPARE(rig.settings->lastCentreLat(), latA);
}

// Who asked decides what the issue path records: a manual request latches
// ManualIssued, an automatic one withdraws the note (silently), which is how
// a standing decline note stops being shown.
void tst_searchcontroller::anIssuedRequestLatchesOrWithdrawsByWhoAskedForIt()
{
    Rig rig(true, true, false);
    const int radius = rig.radius();
    QSignalSpy noteSpy(rig.ctrl, &SearchController::lastManualOutcomeChanged);
    TST_VERIFY_SPY(noteSpy);

    // (1) A manual issue latches.
    rig.ctrl->setManualCentre(kLat, kLon);
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::ManualIssued));
    QCOMPARE(noteSpy.count(), 1);

    // (2) A decline latches its own reason over the top of it.
    const QueryKey k = keyFor(kLat, kLon, radius);
    QVERIFY(rig.querySucceeded(k, kEmptyOverpassBody));
    QVERIFY(rig.ingested(k, 3, 0));
    QVector<FetchedArea> areas;
    areas.append(coveringArea(kLat, kLon, radius));
    QVERIFY(rig.freshAreas(areas));
    rig.client->cancel();
    rig.ctrl->advanceTestMonotonicMs(QueryPolicy::kSameKeyRepeatMs + 1000);
    rig.ctrl->setManualCentre(kLat + 300.0 / 111320.0, kLon);
    QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::ManualDeclinedCovered));
    QCOMPARE(noteSpy.count(), 2);
    QCOMPARE(rig.net->requestCount(), 1);

    // (3) An automatic issue withdraws it and says nothing. The radius change
    //     triggers an automatic query.
    const int noteBefore = noteSpy.count();
    rig.settings->setRadiusMetres(2000);
    QCOMPARE(rig.net->requestCount(), 2);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::NoManualOutcome));
    QCOMPARE(noteSpy.count(), noteBefore + 1);   // withdrawal notifies; it does not speak
}

// withdrawManualOutcome() is called from exactly six sites. This covers the
// two cache clears and seven events that must not withdraw the note.
void tst_searchcontroller::theWithdrawalSetIsClosedAtSix()
{
    const int radius = 1000;

    // ---- clearCache() (site 5), and seven non-withdrawals ----------------
    {
        Rig rig(true, true, false);
        QCOMPARE(rig.radius(), radius);
        rig.ctrl->setManualCentre(kLat, kLon);
        const QueryKey k = keyFor(kLat, kLon, rig.radius());
        QVERIFY(rig.querySucceeded(k, kEmptyOverpassBody));
        QVERIFY(rig.ingested(k, 3, 0));
        QVector<FetchedArea> areas;
        areas.append(coveringArea(kLat, kLon, rig.radius()));
        QVERIFY(rig.freshAreas(areas));
        rig.client->cancel();
        rig.ctrl->advanceTestMonotonicMs(QueryPolicy::kSameKeyRepeatMs + 1000);
        rig.ctrl->setManualCentre(kLat + 300.0 / 111320.0, kLon);
        QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::ManualDeclinedCovered));

        QSignalSpy noteSpy(rig.ctrl, &SearchController::lastManualOutcomeChanged);
        TST_VERIFY_SPY(noteSpy);

        // Not withdrawals: a cache repaint, a coverage answer, the minute
        // tick, dismissError(), a list flick, application resume, and a
        // tile-host recovery.
        QVERIFY(rig.candidates(rig.pendingLoadId(), QVector<ToiletRecord>()));   // repaint
        QVERIFY(rig.freshAreas(areas));                                          // coverage
        QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "setNowUtc", Qt::DirectConnection,
                                          Q_ARG(qint64, QDateTime::currentMSecsSinceEpoch() / 1000)));
        rig.ctrl->dismissError();
        rig.ctrl->setListFlicking(true);
        rig.ctrl->setListFlicking(false);
        QVERIFY(rig.applicationActive(false));
        QVERIFY(rig.applicationActive(true));
        QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "onTileHostAnswered", Qt::DirectConnection));
        QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::ManualDeclinedCovered));
        QVERIFY2(noteSpy.count() == 0,
                 "ADR-057: the withdrawal set is CLOSED AT SIX CALL SITES. A cache repaint, a "
                 "coverage answer, the minute tick, dismissError(), a flick, resume and a "
                 "tile-host recovery are NOT among them.");

        // ...and clearCache() (site 5) is one.
        rig.ctrl->clearCache();
        QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::NoManualOutcome));
        QCOMPARE(noteSpy.count(), 1);
        // Idempotent and silent when there is nothing to withdraw.
        rig.ctrl->clearCache();
        QCOMPARE(noteSpy.count(), 1);
    }

    // ---- clearAllData() (site 6) -----------------------------------------
    {
        Rig rig(true, true, false);
        rig.ctrl->setManualCentre(kLat, kLon);
        QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::ManualIssued));
        QSignalSpy noteSpy(rig.ctrl, &SearchController::lastManualOutcomeChanged);
        TST_VERIFY_SPY(noteSpy);
        rig.ctrl->clearAllData();
        QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::NoManualOutcome));
        QCOMPARE(noteSpy.count(), 1);
    }
}

// A declined tap stamps no floor, and latching its reason does not change
// that.
void tst_searchcontroller::aDeclinedTapLatchesItsReasonAndSTILLStampsNoFloor()
{
    Rig rig(true, true, false);
    const int radius = rig.radius();

    // t0: an issued request stamps the floor.
    rig.ctrl->setManualCentre(kLat, kLon);
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::ManualIssued));
    const QueryKey k = keyFor(kLat, kLon, radius);
    QVERIFY(rig.ingested(k, 3, 0));
    QVector<FetchedArea> areas;
    areas.append(coveringArea(kLat, kLon, radius));
    QVERIFY(rig.freshAreas(areas));
    rig.client->cancel();

    // t0 + 9 s: the floor is alive; refresh() is inside it, and that refusal
    // latches the floor reason.
    rig.ctrl->advanceTestMonotonicMs(9000);
    rig.ctrl->refresh();
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::ManualDeclinedFloor));

    // t0 + 11 s: a tap declined by coverage, with the floor open.
    rig.ctrl->advanceTestMonotonicMs(2000);
    rig.ctrl->setManualCentre(kLat, kLon);
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::ManualDeclinedCovered));

    // t0 + 16 s: refresh() issues, because the floor is measured from the
    // last issued request at t0. Had the declined tap stamped it, or had
    // noteManualOutcome() acquired a side effect, this would be refused.
    rig.ctrl->advanceTestMonotonicMs(5000);
    rig.ctrl->refresh();
    QVERIFY2(rig.net->requestCount() == 2,
             "MIT-POL-15(7): the declined tap stamped the manual floor -- a decline is not a "
             "refusal and must not restart it, and latching its reason must not change that");
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::ManualIssued));
}

// No automatic path (queries, fixes, cache clear, radius change) ever
// latches a manual outcome or notifies, so none emits the manual-outcome log
// line.
void tst_searchcontroller::noAutomaticPathEverLatchesAManualOutcome()
{
    Rig rig(true, true, false);
    QSignalSpy noteSpy(rig.ctrl, &SearchController::lastManualOutcomeChanged);
    TST_VERIFY_SPY(noteSpy);
    QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::NoManualOutcome));

    // (1) the startup handshake and an automatic query
    QVERIFY(rig.start());
    QVERIFY(rig.freshAreas(QVector<FetchedArea>()));
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::NoManualOutcome));

    // (2) it succeeds and is ingested; the cache repaints
    const QueryKey k = keyFor(kLat, kLon, rig.radius());
    QVERIFY(rig.querySucceeded(k, kEmptyOverpassBody));
    QVERIFY(rig.ingested(k, 0, 0));
    QVERIFY(rig.candidates(rig.pendingLoadId(), QVector<ToiletRecord>()));

    // (3) a position fix and a position-status change
    rig.client->cancel();
    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "onFixAccepted", Qt::DirectConnection,
                                      Q_ARG(double, kLat), Q_ARG(double, kLon),
                                      Q_ARG(double, 10.0),
                                      Q_ARG(qint64, QDateTime::currentMSecsSinceEpoch() / 1000)));
    QVERIFY(rig.positionStatus(posValue("Fixed"), 1));

    // (4) the minute tick
    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "setNowUtc", Qt::DirectConnection,
                                      Q_ARG(qint64, QDateTime::currentMSecsSinceEpoch() / 1000)));

    // (5) a cache clear, end to end
    rig.ctrl->clearCache();
    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "onCacheCleared", Qt::DirectConnection));

    // (6) a radius change
    rig.client->cancel();
    rig.settings->setRadiusMetres(2000);

    QCOMPARE(rig.ctrl->lastManualOutcome(), int(SearchController::NoManualOutcome));
    QVERIFY2(noteSpy.count() == 0,
             "THREAT_MODEL.md §7.30.1⑤(iv): ⑫ is ONE LINE PER EXPLICIT MANUAL ACTION AND NEVER "
             "OTHERWISE. noteManualOutcome() always notifies and is ⑫'s only emitter, so a "
             "non-zero count here is a non-zero number of diag lines from paths the user did "
             "not ask for.");
}

// LoadingCache is not entered when rows are already on screen. (The other
// LoadingCache assertions in this file are all on bare-screen paths.)

// With rows on screen a cache repaint still happens but the state transition
// to LoadingCache is suppressed.
void tst_searchcontroller::aCacheRepaintUnderRowsDoesNotEnterLoadingCache()
{
    // Every state entered from here on. Declared before the Rig: the lambdas
    // capture it by reference and ~Rig() may still append to it.
    QVector<int> entered;

    Rig rig(true, true, false);
    connect(rig.ctrl, &SearchController::stateChanged, rig.ctrl,
            [&entered, &rig]() { entered.append(rig.ctrl->state()); });

    QVERIFY(rig.start());
    QVector<FetchedArea> areas;
    areas.append(coveringArea(kLat, kLon, rig.radius()));
    QVERIFY(rig.freshAreas(areas));                       // covered: nothing issued
    QCOMPARE(rig.net->requestCount(), 0);
    QVector<ToiletRecord> rows;
    rows << recordAt(1, kLat, kLon);
    QVERIFY(rig.candidates(rig.pendingLoadId(), rows));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Ready));
    QVERIFY(rig.model->count() > 0);                      // THE screen IS NOT bare

    // A fix, so followDevice() has somewhere to go. The centre is already
    // following the device and covered, so this issues nothing.
    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "onFixAccepted", Qt::DirectConnection,
                                      Q_ARG(double, kLat), Q_ARG(double, kLon),
                                      Q_ARG(double, 10.0),
                                      Q_ARG(qint64, QDateTime::currentMSecsSinceEpoch() / 1000)));
    QCOMPARE(rig.net->requestCount(), 0);
    // A declined tap switches to Manual without spending a request, so
    // followDevice() below has a mode change to make.
    rig.ctrl->setManualCentre(kLat, kLon);
    QCOMPARE(rig.net->requestCount(), 0);
    QCOMPARE(rig.ctrl->centreMode(), int(SearchController::Manual));

    // Assert the state before each clear: setState() does not emit for an
    // unchanged value, so a state already at LoadingCache would be missed.
    QCOMPARE(rig.ctrl->state(), int(SearchController::Ready));

    // ---- provocation 1: followDevice() -----------------------------------
    entered.clear();
    const int candBefore = rig.candSpy->count();
    rig.ctrl->followDevice();
    QCOMPARE(rig.ctrl->centreMode(), int(SearchController::FollowDevice));
    QVERIFY2(rig.candSpy->count() == candBefore + 1,
             "ADR-058 suppresses the STATE, never the repaint: requestCandidates must still fire");
    QVERIFY2(!entered.contains(int(SearchController::LoadingCache)),
             "ADR-058: LoadingCache was ENTERED over a screen that already had rows on it");

    // ---- provocation 2: a radius change ----------------------------------
    // Same pre-check as before provocation 1.
    QCOMPARE(rig.ctrl->state(), int(SearchController::Ready));
    entered.clear();
    const int candBefore2 = rig.candSpy->count();
    rig.settings->setRadiusMetres(2000);
    QCOMPARE(rig.candSpy->count(), candBefore2 + 1);      // the repaint still happened
    QVERIFY2(!entered.contains(int(SearchController::LoadingCache)),
             "ADR-058: LoadingCache was ENTERED over a screen that already had rows on it");
    // ...and the automatic query the radius change triggers is untouched.
    QCOMPARE(rig.net->requestCount(), 1);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    QVERIFY(entered.contains(int(SearchController::Querying)));
}

// The other half of the pair: with a bare screen the same provocations still
// enter LoadingCache; the state is suppressed only over rows, not removed.
void tst_searchcontroller::aCacheRepaintOnABareScreenStillEntersLoadingCache()
{
    // Declared before the Rig on purpose: the lambdas capture it by
    // reference and ~Rig() may still append to it, so it must outlive the
    // Rig.
    QVector<int> entered;

    Rig rig(true, true, false);
    connect(rig.ctrl, &SearchController::stateChanged, rig.ctrl,
            [&entered, &rig]() { entered.append(rig.ctrl->state()); });

    QVERIFY(rig.start());
    QVector<FetchedArea> areas;
    areas.append(coveringArea(kLat, kLon, rig.radius()));
    QVERIFY(rig.freshAreas(areas));
    QCOMPARE(rig.net->requestCount(), 0);
    QVERIFY(rig.candidates(rig.pendingLoadId(), QVector<ToiletRecord>()));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Empty));    // earned, and bare
    QCOMPARE(rig.model->count(), 0);

    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "onFixAccepted", Qt::DirectConnection,
                                      Q_ARG(double, kLat), Q_ARG(double, kLon),
                                      Q_ARG(double, 10.0),
                                      Q_ARG(qint64, QDateTime::currentMSecsSinceEpoch() / 1000)));
    rig.ctrl->setManualCentre(kLat, kLon);                        // declined, mode -> Manual
    QCOMPARE(rig.net->requestCount(), 0);
    QVERIFY2(entered.contains(int(SearchController::LoadingCache)),
             "ADR-058 must not DELETE the state: a bare-screen cache read still enters it");

    // ---- provocation 1: followDevice(), bare -----------------------------
    QVERIFY(rig.candidates(rig.pendingLoadId(), QVector<ToiletRecord>()));   // off LoadingCache
    QVERIFY(rig.ctrl->state() != int(SearchController::LoadingCache));
    entered.clear();
    rig.ctrl->followDevice();
    QVERIFY2(entered.contains(int(SearchController::LoadingCache)),
             "ADR-058 must not DELETE the state: a bare-screen cache read still enters it");

    // ---- provocation 2: a radius change, bare ----------------------------
    QVERIFY(rig.candidates(rig.pendingLoadId(), QVector<ToiletRecord>()));
    QVERIFY(rig.ctrl->state() != int(SearchController::LoadingCache));
    entered.clear();
    rig.settings->setRadiusMetres(2000);
    QVERIFY2(entered.contains(int(SearchController::LoadingCache)),
             "ADR-058 must not DELETE the state: a bare-screen cache read still enters it");
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
}

// The QML-visible surface of SearchController is exactly the allowlisted one
// (tests/qmlsurface/QmlSurfaceAllowlist.h).
void tst_searchcontroller::qmlSurfaceIsExactlyTheAllowlist()
{
    {
        QString why;
        QVERIFY2(assertQmlSurface(SearchController::staticMetaObject, &why), qPrintable(why));
    }
}

// A tile-host answer (Ok, not from cache) may withdraw the "No connection"
// claim and must do nothing else.

namespace {

// Drives one error of class `cls` into a fresh controller and reports what
// the slot did with it. Every set below is computed by running this, so a
// class that starts or stops being cleared moves the set, not the test.
struct ClearProbe {
    bool errorWasEstablished;   // false only for Cancelled, which is not a failure
    int  classBefore;
    int  classAfter;
    QString textBefore;
    bool clears() const { return errorWasEstablished && classAfter < 0; }
};

ClearProbe probeClear(OverpassClient::ErrorClass cls)
{
    ClearProbe out;
    out.errorWasEstablished = false;
    out.classBefore = -1;
    out.classAfter = -1;

    // The same admission admitOne() performs (this is a free function):
    // gate open, no coverage, so the first freshAreasLoaded after start()
    // issues the first request.
    Rig rig(true, true, false);
    const int before = rig.net->requestCount();
    rig.start();
    rig.freshAreas(QVector<FetchedArea>());
    if (rig.net->requestCount() != before + 1
        || rig.ctrl->state() != SearchController::Querying) {
        return out;
    }
    const QueryKey key = keyFor(kLat, kLon, rig.radius());
    if (key.isEmpty()) {
        return out;
    }
    if (!rig.queryFailed(key, cls, 0)) {
        return out;
    }
    out.classBefore = rig.ctrl->lastErrorClass();
    out.textBefore = rig.ctrl->lastErrorText();
    out.errorWasEstablished = (out.classBefore == int(cls));
    // As AppGraph delivers it: by name, direct connection.
    if (!QMetaObject::invokeMethod(rig.ctrl, "onTileHostAnswered", Qt::DirectConnection)) {
        out.classAfter = out.classBefore;
        return out;
    }
    out.classAfter = rig.ctrl->lastErrorClass();
    return out;
}

QSet<int> everyErrorClassValue()
{
    QSet<int> out;
    const QMetaEnum e = OverpassClient::staticMetaObject.enumerator(
        OverpassClient::staticMetaObject.indexOfEnumerator("ErrorClass"));
    for (int i = 0; i < e.keyCount(); ++i) {
        out.insert(e.value(i));
    }
    return out;
}

QString classNames(const QSet<int> &values)
{
    const QMetaEnum e = OverpassClient::staticMetaObject.enumerator(
        OverpassClient::staticMetaObject.indexOfEnumerator("ErrorClass"));
    QStringList out;
    QSet<int>::const_iterator it = values.constBegin();
    for (; it != values.constEnd(); ++it) {
        out.append(QString::fromLatin1(e.valueToKey(*it)));
    }
    out.sort();
    return out.join(QStringLiteral(", "));
}

} // namespace

// AppGraph reaches this slot by name, and a miss is silent. It must also be
// private, or any QML page could fake a recovery.
void tst_searchcontroller::onTileHostAnsweredIsAPrivateSlotReachableByName()
{
    const QMetaObject &mo = SearchController::staticMetaObject;
    const int idx = mo.indexOfSlot("onTileHostAnswered()");
    QVERIFY2(idx >= 0, "AppGraph invokes onTileHostAnswered() BY NAME");
    QCOMPARE(mo.method(idx).access(), QMetaMethod::Private);
    QCOMPARE(mo.method(idx).parameterCount(), 0);

    // stateAfterErrorCleared() must not be a meta-method at all: it is shared
    // between a user action and a network event.
    QVERIFY(mo.indexOfMethod("stateAfterErrorCleared()") < 0);

    // The QML allowlist still holds in both directions.
    QString why;
    QVERIFY2(assertQmlSurface(SearchController::staticMetaObject, &why), qPrintable(why));
}

// The connection from TileLoader to this slot lives in AppGraph.cpp, which
// cannot be built here (it needs QtPositioning), so the source is checked:
//   (1) exactly one connect(m_tileLoader, &TileLoader::tileHostAnswered,
//       m_search, ...), with comments stripped and whitespace collapsed;
//   (2) the slot name it dispatches is read from the file and resolved on
//       SearchController's real meta-object;
//   (3) TileLoader.h still declares the signal.
// This shows the statement is written, not that it runs.
void tst_searchcontroller::appGraphConnectsTheTileHostEvidenceToThisSlot()
{
    const QString path = QStringLiteral(SAILTOILET_SRC_ROOT "/src/app/AppGraph.cpp");
    QFile f(path);
    QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(QStringLiteral("cannot read %1").arg(path)));
    const QString text = QString::fromUtf8(f.readAll());
    f.close();
    QVERIFY2(!text.isEmpty(), "AppGraph.cpp is empty -- an unreadable subject is a FAIL, never a "
                              "pass (AC-12.5a(4))");

    // Comment stripping that knows about string and character literals.
    // Block comments are handled too: AppGraph.cpp uses the inline
    // `/*autoStart=*/true` argument-naming idiom.
    QString stripped;
    stripped.reserve(text.size());
    bool inString = false;
    bool inChar = false;
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (inString || inChar) {
            stripped.append(c);
            if (c == QLatin1Char('\\')) {
                if (i + 1 < text.size()) { stripped.append(text.at(i + 1)); ++i; }
                continue;
            }
            if (inString && c == QLatin1Char('"')) inString = false;
            if (inChar && c == QLatin1Char('\'')) inChar = false;
            continue;
        }
        if (c == QLatin1Char('"')) { inString = true; stripped.append(c); continue; }
        if (c == QLatin1Char('\'')) { inChar = true; stripped.append(c); continue; }
        if (c == QLatin1Char('/') && i + 1 < text.size() && text.at(i + 1) == QLatin1Char('/')) {
            while (i < text.size() && text.at(i) != QLatin1Char('\n')) ++i;
            stripped.append(QLatin1Char('\n'));
            continue;
        }
        if (c == QLatin1Char('/') && i + 1 < text.size() && text.at(i + 1) == QLatin1Char('*')) {
            const int close = text.indexOf(QStringLiteral("*/"), i + 2);
            QVERIFY2(close >= 0, "AppGraph.cpp opens a /* comment that is never closed");
            // A space, not nothing, so tokens either side of a block comment
            // are not glued into one identifier.
            stripped.append(QLatin1Char(' '));
            i = close + 1;
            continue;
        }
        stripped.append(c);
    }
    QVERIFY2(!inString && !inChar,
             "AppGraph.cpp ends inside a string or character literal -- the stripper's state "
             "machine disagrees with the file, so nothing below may be believed");

    // The stripper must actually have removed something.
    QVERIFY2(stripped.size() < text.size(),
             "stripping // comments from AppGraph.cpp removed nothing, so the stripper is not "
             "doing what the rest of this test assumes");

    QString flat = stripped;
    flat.replace(QRegExp(QStringLiteral("\\s+")), QStringLiteral(" "));

    // (1) Exactly one connect() on this edge.
    QRegExp edge(QStringLiteral(
        "connect\\s*\\(\\s*m_tileLoader\\s*,\\s*&\\s*TileLoader\\s*::\\s*tileHostAnswered\\s*,"
        "\\s*m_search\\s*,"));
    int count = 0;
    int at = 0;
    int firstEnd = -1;
    while ((at = edge.indexIn(flat, at)) >= 0) {
        if (firstEnd < 0) firstEnd = at + edge.matchedLength();
        ++count;
        at += edge.matchedLength();
    }
    QVERIFY2(count == 1,
             qPrintable(QStringLiteral(
                 "src/app/AppGraph.cpp contains %1 connect(m_tileLoader, "
                 "&TileLoader::tileHostAnswered, m_search, ...) statements; exactly 1 is "
                 "required. ZERO means BUG-17's recovery edge IS NOT WIRED and the "
                 "\"No connection\" note will never clear on reconnect. MORE THAN ONE means the "
                 "clear runs once per connection per tile. MEASURED (2026-09-16): re-point this "
                 "connect at &TileLoader::networkResumed -- C-2's refused substitution, which "
                 "means \"ask again\" and not \"we reached the host\" -- and ALL THREE GATES "
                 "EXIT 0, the backend still compiles, and every other test function in this "
                 "suite still passes. Only this one moves. Deleting the connect outright also "
                 "trips MIT-LOG-02(iii), but only INCIDENTALLY, because the qCWarning format "
                 "string leaves with it; that is coverage of a precondition, not of the "
                 "relation.").arg(count)));

    // (2) The by-name string, taken from the file and resolved on the real
    //     meta-object rather than compared with a literal written here.
    const int windowEnd = qMin(flat.size(), firstEnd + 400);
    const QString window = flat.mid(firstEnd, windowEnd - firstEnd);
    QRegExp byName(QStringLiteral("invokeMethod\\s*\\(\\s*[A-Za-z_][A-Za-z0-9_]*\\s*,\\s*"
                                  "\"([A-Za-z_][A-Za-z0-9_]*)\""));
    QVERIFY2(byName.indexIn(window) >= 0,
             qPrintable(QStringLiteral("the tile-host connect() in AppGraph.cpp does not dispatch "
                                       "by name within %1 characters of the connect; this test "
                                       "reads the dispatched NAME out of the file and resolves it "
                                       "on SearchController's metaobject, and it cannot do that "
                                       "if the shape has changed. Window read: %2")
                            .arg(window.size()).arg(window.left(200))));
    const QString dispatched = byName.cap(1);
    const QByteArray signature = dispatched.toLatin1() + "()";
    const int idx = SearchController::staticMetaObject.indexOfSlot(signature.constData());
    QVERIFY2(idx >= 0,
             qPrintable(QStringLiteral(
                 "AppGraph.cpp dispatches \"%1\" by name on this edge, and SearchController has "
                 "no slot %2. A by-name miss returns false and is otherwise SILENT at runtime: "
                 "the app would run, the tiles would come back and the \"No connection\" note "
                 "would never clear. This is the fifth instance of that class in this "
                 "repository (T-Q39).").arg(dispatched, QString::fromLatin1(signature))));
    QCOMPARE(SearchController::staticMetaObject.method(idx).access(), QMetaMethod::Private);
    QCOMPARE(dispatched, QStringLiteral("onTileHostAnswered"));

    // (3) The sending end still declares the signal. TileLoader is not
    //     linked into this suite, so this half is textual; the meta-object
    //     check on the same name is in tst_tileloader.
    const QString hdrPath = QStringLiteral(SAILTOILET_SRC_ROOT "/src/map/TileLoader.h");
    QFile hdr(hdrPath);
    QVERIFY2(hdr.open(QIODevice::ReadOnly), qPrintable(QStringLiteral("cannot read %1").arg(hdrPath)));
    QString hdrText = QString::fromUtf8(hdr.readAll());
    hdr.close();
    hdrText.replace(QRegExp(QStringLiteral("\\s+")), QStringLiteral(" "));
    QRegExp decl(QStringLiteral("signals\\s*:(.*)$"));
    QVERIFY2(decl.indexIn(hdrText) >= 0, "TileLoader.h has no `signals:` section");
    QVERIFY2(decl.cap(1).contains(QRegExp(QStringLiteral("void\\s+tileHostAnswered\\s*\\(\\s*\\)"))),
             "TileLoader.h no longer declares `void tileHostAnswered()` under signals: -- "
             "AppGraph's connect() names it and a typed connect that cannot resolve is a BUILD "
             "error there, not here, so this is the early warning rather than the proof");
}

// A network-served tile withdraws the "No connection" claim: the slot exists
// and is reachable by name, the error clears and notifies, and nothing is
// issued.
void tst_searchcontroller::aNetworkServedTileWithdrawsTheNoConnectionClaim()
{
    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());
    QVERIFY(rig.queryFailed(key, OverpassClient::NoRoute, 0));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::NoRoute));
    QVERIFY(!rig.ctrl->lastErrorText().isEmpty());
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));

    QSignalSpy errSpy(rig.ctrl, SIGNAL(errorChanged()));
    TST_VERIFY_SPY(errSpy);
    QSignalSpy offlineSpy(rig.ctrl, SIGNAL(offlineResultsChanged()));
    TST_VERIFY_SPY(offlineSpy);
    const int requestsBefore = rig.net->requestCount();

    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "onTileHostAnswered", Qt::DirectConnection));

    // The claim is withdrawn and the withdrawal is notified; every hop is
    // synchronous on the GUI thread.
    QVERIFY(rig.ctrl->lastErrorText().isEmpty());
    QCOMPARE(rig.ctrl->lastErrorClass(), -1);
    QCOMPARE(errSpy.count(), 1);

    // (c) With no rows on screen the honest state is NotSearched, reached
    // through the same helper dismissError() uses.
    QCOMPARE(rig.ctrl->state(), int(SearchController::NotSearched));

    // (d) m_offlineResults is deliberately not touched: the rows on screen
    // are still saved rows.
    QCOMPARE(offlineSpy.count(), 0);
    QVERIFY(rig.ctrl->offlineResults());

    // Nothing is issued: a recovery is not a query trigger. (busy() is not
    // asserted: the silent proxy keeps the admitting request pending for the
    // whole case, so busy() is true before and after.)
    QCOMPARE(rig.net->requestCount(), requestsBefore);

    // Idempotent: a second delivery with nothing to clear emits nothing.
    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "onTileHostAnswered", Qt::DirectConnection));
    QCOMPARE(errSpy.count(), 1);
    QCOMPARE(rig.net->requestCount(), requestsBefore);

    // With rows on screen the rows stay and the state is untouched.
    Rig rows(true, true, false);
    QVERIFY(rows.start());
    QVector<ToiletRecord> records;
    records << recordAt(7, kLat, kLon);
    QVERIFY(rows.candidates(rows.pendingLoadId(), records));
    QVERIFY(rows.freshAreas(QVector<FetchedArea>()));
    const QueryKey rowsKey = QueryPolicy::keyFor(GeoMath::snapCentre(kLat, kLon), rows.radius());
    QVERIFY(rows.queryFailed(rowsKey, OverpassClient::Dns, 0));
    QCOMPARE(rows.ctrl->state(), int(SearchController::Ready));   // rows kept
    QVERIFY(QMetaObject::invokeMethod(rows.ctrl, "onTileHostAnswered", Qt::DirectConnection));
    QVERIFY(rows.ctrl->lastErrorText().isEmpty());
    QCOMPARE(rows.ctrl->state(), int(SearchController::Ready));
    QCOMPARE(rows.model->count(), 1);
    QVERIFY(rows.ctrl->offlineResults());     // "Showing saved results" is still true
}

// The classes this slot clears are exactly the classes whose text is the
// "No connection" sentence; both sets are derived.
void tst_searchcontroller::theClearedClassesAreExactlyTheNoConnectionSentence()
{
    const QSet<int> all = everyErrorClassValue();
    QSet<int> cleared;
    QSet<int> saysNoConnection;

    // The sentence is read off the controller, not written here.
    QString reference;
    {
        const ClearProbe ref = probeClear(OverpassClient::NoRoute);
        QVERIFY(ref.errorWasEstablished);
        reference = ref.textBefore;
        QVERIFY(!reference.isEmpty());
    }

    QSet<int>::const_iterator it = all.constBegin();
    for (; it != all.constEnd(); ++it) {
        const ClearProbe p = probeClear(OverpassClient::ErrorClass(*it));
        if (p.clears()) {
            cleared.insert(*it);
        }
        if (p.errorWasEstablished && p.textBefore == reference) {
            saysNoConnection.insert(*it);
        }
        if (!p.clears()) {
            // Everything the slot does not clear survives the event intact.
            QVERIFY2(p.classAfter == p.classBefore,
                     qPrintable(QStringLiteral("class %1 changed under a tile event")
                                    .arg(*it)));
        }
    }

    QVERIFY2(cleared == saysNoConnection,
             qPrintable(QStringLiteral("cleared = {%1}, says-No-connection = {%2}")
                            .arg(classNames(cleared), classNames(saysNoConnection))));
    // Non-vacuity: both derivations must have found something, or the
    // equality would be "{} == {}".
    QVERIFY(!cleared.isEmpty());
    QVERIFY(cleared.contains(int(OverpassClient::NoRoute)));
    QVERIFY(cleared.contains(int(OverpassClient::Dns)));

    // The size of each set, derived from the enum.
    QCOMPARE(all.count(), 13);
    QCOMPARE(all.count() - cleared.count(), 11);
}

// Every class this slot clears is one that does not back off, so a tile reply
// can never cancel an Overpass fair-use countdown. The count of 8 below is a
// deliberate tripwire on any change to backsOff(); re-derive it if it fails.
void tst_searchcontroller::everyClassThisSlotClearsIsOneThatDoesNotBackOff()
{
    const QSet<int> all = everyErrorClassValue();
    QSet<int> cleared;
    QSet<int> doesNotBackOff;

    QSet<int>::const_iterator it = all.constBegin();
    for (; it != all.constEnd(); ++it) {
        if (probeClear(OverpassClient::ErrorClass(*it)).clears()) {
            cleared.insert(*it);
        }
        if (!QueryPolicy::backsOff(*it)) {
            doesNotBackOff.insert(*it);
        }
    }

    const QSet<int> violating = cleared - doesNotBackOff;
    QVERIFY2(violating.isEmpty(),
             qPrintable(QStringLiteral("onTileHostAnswered() clears {%1}, which BACK OFF. "
                                       "A tile reply would discard an Overpass fair-use "
                                       "countdown (T-C10).").arg(classNames(violating))));

    // Non-vacuity in both directions; the two sets are not equal and are not
    // meant to be.
    QVERIFY(!cleared.isEmpty());
    QCOMPARE(doesNotBackOff.count(), 8);
    QVERIFY(cleared.count() < doesNotBackOff.count());
}

// A live Overpass backoff deadline is a fair-use commitment, and a tile reply
// may not spend it. The deadline can only be live for a class that backs
// off, which this slot never touches, so that case is driven here.
void tst_searchcontroller::aTileReplyCannotDiscardAnOverpassCountdown()
{
    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());
    QVERIFY(rig.queryFailed(key, OverpassClient::RateLimited, 120));

    const qint64 deadline = rig.ctrl->retryAvailableAtUtc();
    QVERIFY(deadline > 0);
    QVERIFY(rig.ctrl->retryPending());
    const QString waitBefore = rig.ctrl->retryWaitText();

    QSignalSpy retrySpy(rig.ctrl, SIGNAL(retryChanged()));
    TST_VERIFY_SPY(retrySpy);
    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "onTileHostAnswered", Qt::DirectConnection));

    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), deadline);   // unchanged
    QVERIFY(rig.ctrl->retryPending());
    QCOMPARE(rig.ctrl->retryWaitText(), waitBefore);
    QCOMPARE(retrySpy.count(), 0);                         // not even a notify
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::RateLimited));
    QVERIFY(!rig.ctrl->lastErrorText().isEmpty());
}

// A tile success must not decay the Overpass backoff ladder: clearError()
// does not touch m_consecutiveFailures, and the rung after the event is the
// rung the ladder had climbed to.
void tst_searchcontroller::aTileReplyCannotDecayTheOverpassLadder()
{
    // Derived from the shipped schedule.
    const int rung1 = QueryPolicy::backoffSeconds(1, 0);
    const int rung4 = QueryPolicy::backoffSeconds(4, 0);
    QVERIFY2(rung4 != rung1, "rung 1 and rung 4 must differ or this case discriminates nothing");

    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());

    // Three consecutive server failures: the ladder is at rung 3.
    for (int i = 0; i < 3; ++i) {
        QVERIFY2(rig.queryFailed(key, OverpassClient::ServerError, 0),
                 qPrintable(QStringLiteral("failure %1").arg(i + 1)));
    }
    QVERIFY(rig.ctrl->retryAvailableAtUtc() > 0);

    // A NoRoute failure (a class this slot does clear) and then the tile
    // event. NoRoute charges nothing, so the deadline is already 0; the
    // ladder is what must survive.
    QVERIFY(rig.queryFailed(key, OverpassClient::NoRoute, 0));
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));
    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "onTileHostAnswered", Qt::DirectConnection));
    QCOMPARE(rig.ctrl->lastErrorClass(), -1);

    // The fourth server failure must be charged as the fourth. Had the tile
    // event reset the counter, this would read rung 1.
    const qint64 before = QDateTime::currentMSecsSinceEpoch() / 1000;
    QVERIFY(rig.queryFailed(key, OverpassClient::ServerError, 0));
    const qint64 charged = rig.ctrl->retryAvailableAtUtc() - before;
    QVERIFY2(charged >= rung4 && charged <= rung4 + 1,
             qPrintable(QStringLiteral("a TILE success decayed an OVERPASS ladder: the fourth "
                                       "server failure charged %1 s, expected rung 4 (%2 s); "
                                       "rung 1 is %3 s")
                            .arg(charged).arg(rung4).arg(rung1)));
}

// dismissError() and the tile-host event share stateAfterErrorCleared(), so
// the user path and the network path land on the same state; checked on
// both reachable shapes.
void tst_searchcontroller::dismissErrorIsByteIdenticalAfterTheStateHelperRefactor()
{
    // Shape 1: no rows on screen. dismissError() -> NotSearched, deadline
    // kept (the countdown is a fair-use commitment, not a notification).
    {
        Rig rig(true, true, false);
        const QueryKey key = admitOne(rig);
        QVERIFY(!key.isEmpty());
        QVERIFY(rig.queryFailed(key, OverpassClient::ServerError, 0));
        QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
        const qint64 deadline = rig.ctrl->retryAvailableAtUtc();
        QVERIFY(deadline > 0);
        QSignalSpy errSpy(rig.ctrl, SIGNAL(errorChanged()));
        TST_VERIFY_SPY(errSpy);
        rig.ctrl->dismissError();
        QCOMPARE(errSpy.count(), 1);
        QCOMPARE(rig.ctrl->lastErrorClass(), -1);
        QVERIFY(rig.ctrl->lastErrorText().isEmpty());
        QCOMPARE(rig.ctrl->retryAvailableAtUtc(), deadline);
        QCOMPARE(rig.ctrl->state(), int(SearchController::NotSearched));
    }
    // Shape 2: rows on screen. The list stays; the state does not move.
    {
        Rig rig(true, true, false);
        QVERIFY(rig.start());
        QVector<ToiletRecord> records;
        records << recordAt(7, kLat, kLon);
        QVERIFY(rig.candidates(rig.pendingLoadId(), records));
        QVERIFY(rig.freshAreas(QVector<FetchedArea>()));
        const QueryKey key = QueryPolicy::keyFor(GeoMath::snapCentre(kLat, kLon), rig.radius());
        QVERIFY(rig.queryFailed(key, OverpassClient::ServerError, 0));
        QCOMPARE(rig.ctrl->state(), int(SearchController::Ready));
        rig.ctrl->dismissError();
        QCOMPARE(rig.ctrl->state(), int(SearchController::Ready));
        QCOMPARE(rig.model->count(), 1);
    }
    // From the same starting point, the user path and the network path land
    // on the same state. If they are ever made to diverge deliberately, this
    // is the line to edit.
    {
        Rig user(true, true, false);
        const QueryKey k1 = admitOne(user);
        QVERIFY(!k1.isEmpty());
        QVERIFY(user.queryFailed(k1, OverpassClient::NoRoute, 0));
        user.ctrl->dismissError();

        Rig network(true, true, false);
        const QueryKey k2 = admitOne(network);
        QVERIFY(!k2.isEmpty());
        QVERIFY(network.queryFailed(k2, OverpassClient::NoRoute, 0));
        QVERIFY(QMetaObject::invokeMethod(network.ctrl, "onTileHostAnswered",
                                          Qt::DirectConnection));

        QCOMPARE(network.ctrl->state(), user.ctrl->state());
        QCOMPARE(network.ctrl->lastErrorClass(), user.ctrl->lastErrorClass());
    }
}

// The "No connection" error is one sentence whether or not rows are on
// screen: lastErrorText() depends only on the error class. Saved results are
// described by offlineResults, which has its own NOTIFY.
void tst_searchcontroller::theNoConnectionSentenceIsOneSentence()
{
    QString withoutRows;
    QString withRows;
    {
        Rig rig(true, true, false);
        const QueryKey key = admitOne(rig);
        QVERIFY(!key.isEmpty());
        QVERIFY(rig.queryFailed(key, OverpassClient::NoRoute, 0));
        QCOMPARE(rig.model->candidateCount(), 0);
        withoutRows = rig.ctrl->lastErrorText();
    }
    {
        Rig rig(true, true, false);
        QVERIFY(rig.start());
        QVector<ToiletRecord> records;
        records << recordAt(7, kLat, kLon);
        QVERIFY(rig.candidates(rig.pendingLoadId(), records));
        QVERIFY(rig.freshAreas(QVector<FetchedArea>()));
        const QueryKey key = QueryPolicy::keyFor(GeoMath::snapCentre(kLat, kLon), rig.radius());
        QVERIFY(rig.queryFailed(key, OverpassClient::NoRoute, 0));
        QVERIFY(rig.model->candidateCount() > 0);
        withRows = rig.ctrl->lastErrorText();
    }

    QVERIFY(!withoutRows.isEmpty());
    QCOMPARE(withRows, withoutRows);          // ONE sentence, not two

    // Neither string mentions saved results any more.
    QVERIFY(!withoutRows.contains(QLatin1String("saved"), Qt::CaseInsensitive));
    QVERIFY(!withoutRows.contains(QLatin1String("showing"), Qt::CaseInsensitive));

    // Dns says the same sentence as NoRoute (see
    // theClearedClassesAreExactlyTheNoConnectionSentence).
    {
        Rig rig(true, true, false);
        const QueryKey key = admitOne(rig);
        QVERIFY(!key.isEmpty());
        QVERIFY(rig.queryFailed(key, OverpassClient::Dns, 0));
        QCOMPARE(rig.ctrl->lastErrorText(), withoutRows);
    }
}

// When the error must persist

// Issuing a query does not withdraw the "No connection" sentence; only a
// network-served tile does. The text is read inside every notification.
void tst_searchcontroller::theErrorSurvivesIssuingAQuery()
{
    // Declared before the rig so they outlive every connection made to it.
    QStringList transcript;
    QStringList emptyAt;

    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());

    // t0: no network. NoRoute is the airplane-mode class and does not back
    // off, so nothing below can be explained by a countdown or a pause.
    QVERIFY(rig.queryFailed(key, OverpassClient::NoRoute, 0));
    const QString sentence = rig.ctrl->lastErrorText();
    QVERIFY2(!sentence.isEmpty(),
             "t0 is not set up: the offline sentence was never rendered, so the persistence "
             "half below would be asserting about nothing");
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::NoRoute));
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), qint64(0));
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));

    // Drop the pending reply at the client, not through the controller:
    // this test is about what the query path does.
    rig.client->cancel();
    QVERIFY(!rig.client->busy());
    QCOMPARE(rig.ctrl->lastErrorText(), sentence);     // a cancellation is not evidence either

    QObject::connect(rig.ctrl, &SearchController::stateChanged, rig.ctrl, [&]() {
        const QString t = rig.ctrl->lastErrorText();
        transcript << QStringLiteral("stateChanged(state=%1) text=\"%2\"")
                          .arg(rig.ctrl->state()).arg(t);
        if (t.isEmpty()) {
            emptyAt << QStringLiteral("stateChanged(state=%1)").arg(rig.ctrl->state());
        }
    });
    QObject::connect(rig.ctrl, &SearchController::errorChanged, rig.ctrl, [&]() {
        const QString t = rig.ctrl->lastErrorText();
        transcript << QStringLiteral("errorChanged text=\"%1\"").arg(t);
        if (t.isEmpty()) {
            emptyAt << QStringLiteral("errorChanged");
        }
    });
    QSignalSpy errSpy(rig.ctrl, SIGNAL(errorChanged()));
    TST_VERIFY_SPY(errSpy);

    // ---- The issue. A query really is issued and the controller enters
    // Querying.
    const int before = rig.net->requestCount();
    rig.ctrl->refresh();
    QCOMPARE(rig.net->requestCount(), before + 1);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));

    // (1) Persistence, at the issue.
    QVERIFY2(rig.ctrl->lastErrorText() == sentence,
             qPrintable(QStringLiteral(
                 "AC-15.21a(3): ISSUING A QUERY WITHDREW THE SENTENCE. A statement about a "
                 "condition of the world is withdrawn only on EVIDENCE, and issuing a request "
                 "is not evidence (ADR-040). text before the issue: \"%1\"; after: \"%2\". "
                 "Transcript: %3")
                    .arg(sentence, rig.ctrl->lastErrorText(),
                         transcript.join(QStringLiteral(" | ")))));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::NoRoute));

    // (2) And at every point in between, including the Querying transition,
    // sampled from inside the notification.
    QVERIFY2(emptyAt.isEmpty(),
             qPrintable(QStringLiteral(
                 "AC-15.21a(3): the sentence was empty at %1 notification point(s) between the "
                 "issue and the outcome -- a surface that re-read lastErrorText there found "
                 "NOTHING, which is BUG-26 exactly. Empty at: %2. Transcript: %3")
                    .arg(emptyAt.size()).arg(emptyAt.join(QStringLiteral(", ")),
                                             transcript.join(QStringLiteral(" | ")))));
    QVERIFY2(errSpy.count() == 0,
             qPrintable(QStringLiteral("the query path emitted errorChanged %1 time(s) while "
                                       "issuing; on this timeline the sentence does not change, "
                                       "so nothing may be notified about it")
                            .arg(errSpy.count())));

    // (3) And still there after the event loop has turned: the app may sit
    // in Querying until the guard deadline, and the note must stay on screen
    // throughout.
    QCoreApplication::processEvents();
    QTest::qWait(0);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    QCOMPARE(rig.ctrl->lastErrorText(), sentence);
    QVERIFY(emptyAt.isEmpty());

    // ---- The other direction, same timeline. A tile completes Ok and not
    // from cache, from the pinned host, and the sentence goes at once with a
    // notify.
    QVERIFY(QMetaObject::invokeMethod(rig.ctrl, "onTileHostAnswered", Qt::DirectConnection));
    QVERIFY2(rig.ctrl->lastErrorText().isEmpty(),
             qPrintable(QStringLiteral("AC-15.21a(2): the evidence event did NOT withdraw the "
                                       "sentence -- it still says \"%1\"")
                            .arg(rig.ctrl->lastErrorText())));
    QCOMPARE(rig.ctrl->lastErrorClass(), -1);
    QCOMPARE(errSpy.count(), 1);
    // The clear caused no state change and no request.
    QCOMPARE(rig.ctrl->state(), int(SearchController::Querying));
    QCOMPARE(rig.net->requestCount(), before + 1);

    // Print the observed timeline.
    qDebug("%s", qPrintable(QStringLiteral("AC-15.21a(3) timeline (%1 notification(s)): %2")
                                .arg(transcript.size())
                                .arg(transcript.join(QStringLiteral(" | ")))));
}

// Neither early return in startQuery() may zero a retry deadline that is
// still in the future.
void tst_searchcontroller::theQueryPathNeverZeroesARetryDeadline()
{
    Rig rig(true, true, false);
    const QueryKey key = admitOne(rig);
    QVERIFY(!key.isEmpty());

    // Charge a backoff: ServerError backs off.
    QVERIFY(rig.queryFailed(key, OverpassClient::ServerError, 0));
    rig.client->cancel();               // not busy: only the backoff can refuse
    QVERIFY(!rig.client->busy());

    const qint64 deadline = rig.ctrl->retryAvailableAtUtc();
    const qint64 t0 = QDateTime::currentMSecsSinceEpoch() / 1000;
    QVERIFY2(deadline > t0,
             qPrintable(QStringLiteral("no pause is owed (deadline=%1, now=%2) -- this case "
                                       "would discriminate nothing").arg(deadline).arg(t0)));
    QVERIFY(rig.ctrl->retryPending());
    QVERIFY2(waitRank(rig.ctrl->retryWaitText()) > 0,
             "the countdown does not render before the limbs are driven -- ditto");

    // The refusal is attributable: the reply is dropped and no manual query
    // was stamped, so only inBackoff() can make decideManual() answer None.
    QueryPolicy::Context probe;
    probe.nowUtc = t0;
    probe.retryAvailableAtUtc = deadline;
    probe.busy = rig.client->busy();
    probe.lastManualQueryMonotonicMs = -1;
    QVERIFY(QueryPolicy::inBackoff(probe));
    QCOMPARE(int(QueryPolicy::decideManual(probe)), int(QueryPolicy::None));

    const int requests = rig.net->requestCount();

    // ---- The manual branch: refresh() is refused in startQuery()'s
    // `decideManual() != Requery` branch and shows the countdown instead of
    // spending a request.
    rig.ctrl->refresh();

    // Asserted first, so a clear re-introduced above the backoff checks fails
    // here, on the deadline.
    const qint64 t1 = QDateTime::currentMSecsSinceEpoch() / 1000;
    QVERIFY2(rig.ctrl->retryAvailableAtUtc() > t1,
             qPrintable(QStringLiteral(
                 "AC-15.21a(4)/MIT-POL-16(e): the MANUAL limb of startQuery() zeroed a deadline "
                 "that was still in the future. It was %1 (now %2) and is now %3. A clear "
                 "reached from the query path may not discard a fair-use commitment this app "
                 "made to a third party -- clearError() zeroes m_retryAvailableAtUtc, and the "
                 "chain that made that safe here is the code BUG-26's fix moves.")
                    .arg(deadline).arg(t1).arg(rig.ctrl->retryAvailableAtUtc())));
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), deadline);
    QVERIFY(rig.ctrl->retryPending());
    QVERIFY2(waitRank(rig.ctrl->retryWaitText()) > 0,
             qPrintable(QStringLiteral("the countdown stopped rendering after the manual limb: "
                                       "retryWaitText() == \"%1\"").arg(rig.ctrl->retryWaitText())));
    // ...and the refusal was visible and spent nothing.
    QCOMPARE(rig.net->requestCount(), requests);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::RateLimited));

    // ---- The automatic branch: a radius change returns in the
    // `!manual && inBackoff` branch, a different early return that never
    // consults decideManual(), so one passing says nothing about the other.
    rig.settings->setRadiusMetres(rig.radius() == 2000 ? 1000 : 2000);

    const qint64 t2 = QDateTime::currentMSecsSinceEpoch() / 1000;
    QVERIFY2(rig.ctrl->retryAvailableAtUtc() > t2,
             qPrintable(QStringLiteral(
                 "AC-15.21a(4)/MIT-POL-16(e): the AUTOMATIC limb of startQuery() zeroed a "
                 "deadline that was still in the future. It was %1 (now %2) and is now %3.")
                    .arg(deadline).arg(t2).arg(rig.ctrl->retryAvailableAtUtc())));
    QCOMPARE(rig.ctrl->retryAvailableAtUtc(), deadline);
    QVERIFY(rig.ctrl->retryPending());
    QVERIFY2(waitRank(rig.ctrl->retryWaitText()) > 0,
             qPrintable(QStringLiteral("the countdown stopped rendering after the automatic "
                                       "limb: retryWaitText() == \"%1\"")
                            .arg(rig.ctrl->retryWaitText())));
    QCOMPARE(rig.net->requestCount(), requests);
    QCOMPARE(rig.ctrl->state(), int(SearchController::Error));
    QCOMPARE(rig.ctrl->lastErrorClass(), int(OverpassClient::RateLimited));

    qDebug("%s", qPrintable(QStringLiteral("AC-15.21a(4): both limbs driven, deadline held at "
                                           "%1 (%2 s still owed), countdown rank %3")
                                .arg(deadline).arg(deadline - t2)
                                .arg(waitRank(rig.ctrl->retryWaitText()))));
}

int main(int argc, char *argv[])
{
    // The disabled half of the diag test: the strongest environment a
    // rule-based gate could leak under, set before Qt reads it, and a
    // developer's shell cannot pre-enable the diag boolean.
    if (qgetenv("TST_SEARCHCONTROLLER_CHILD").isEmpty()) {
        qunsetenv("SAILTOILET_DIAG");
    }
    qputenv("QT_LOGGING_RULES", "*=true");

    // Redirect QStandardPaths before QCoreApplication so AppPaths (the
    // settings file) can never reach the real ~/.local/share.
    QTemporaryDir xdg;
    if (!xdg.isValid()) {
        return 1;
    }
    xdg.setAutoRemove(true);
    qputenv("XDG_DATA_HOME", (xdg.path() + "/data").toUtf8());
    qputenv("XDG_CACHE_HOME", (xdg.path() + "/cache").toUtf8());
    qputenv("XDG_CONFIG_HOME", (xdg.path() + "/config").toUtf8());

    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("harbour-sailtoilet"));
    QCoreApplication::setApplicationName(QStringLiteral("harbour-sailtoilet"));
    tst_searchcontroller tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "tst_searchcontroller.moc"
