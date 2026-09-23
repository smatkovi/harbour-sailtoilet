// TileLoader: the tile outage (circuit breaker), flick hold, per-viewport
// failure memory, in-flight dedup, and "every request is answered exactly
// once". Most cases use a null NetworkAccess (a supported configuration).
//
// No case may open a socket to tile.openstreetmap.org: initTestCase() points
// the process at a refusing loopback proxy (127.0.0.1:1) and init() checks it
// before every test. Cases that open the foreground gate also check
// NetworkAccess::requestCount().

#include <QtTest>
#include <QMetaMethod>
#include <QSignalSpy>
#include <QNetworkProxy>
#include <QTcpServer>
#include <QStringList>

#include "map/TileLoader.h"
#include "map/TileProvider.h"
#include "net/HttpRequestGuard.h"
#include "net/NetworkAccess.h"

#include "qmlsurface/QmlSurfaceAllowlist.h"
#include "support/LogCapture.h"
#include "support/BakedPaths.h"   // guards the baked source path
#include "support/TestWiring.h"

namespace {

// Message capture (tests/support/LogCapture.h). It records every category;
// assertions about this app's own log lines use
// categoryPrefix("sailtoilet.").
using TestLog::LogCapture;

// Helpers for the tile outage log line.
const char kOutageLine[] = "tile outage: pausing tile requests";

int outageLines(const LogCapture &capture)
{
    return capture.countContaining(QLatin1String(kOutageLine));
}

QString lastOutageLine(const LogCapture &capture)
{
    return capture.lastContaining(QLatin1String(kOutageLine));
}

// ---- the three kinds of completion these cases use -----------------------
//
// Named because the pair (outcome, hostReach) is what is under test.

// A tile the host served over the network: 200 + image/png within the cap.
// This is also evidence that the host is reachable.
void noteServedTile(TileLoader &loader)
{
    loader.noteTileCompletionForTest(/*fromCache*/ false,
                                     int(HttpRequestGuard::Ok),
                                     int(HttpRequestGuard::ReachAssumed));
}

// A QNetworkDiskCache hit. The request never left the device, so it is not
// connectivity evidence.
void noteCacheHit(TileLoader &loader)
{
    loader.noteTileCompletionForTest(/*fromCache*/ true,
                                     int(HttpRequestGuard::Ok),
                                     int(HttpRequestGuard::ReachAssumed));
}

// The offline case: a TransportError the guard proved never left the device
// (HostNotFoundError, UnknownNetworkError, NetworkSessionFailedError,
// ProxyNotFoundError, ProxyConnectionRefusedError).
void noteLocalFailure(TileLoader &loader)
{
    loader.noteTileCompletionForTest(/*fromCache*/ false,
                                     int(HttpRequestGuard::TransportError),
                                     int(HttpRequestGuard::ReachNotSent));
}

// The refusing loopback proxy, defined once so the proxy the suite installs
// and the one it checks cannot drift apart.
QNetworkProxy refusingLoopbackProxy()
{
    return QNetworkProxy(QNetworkProxy::HttpProxy, QStringLiteral("127.0.0.1"), 1);
}

// The positive check init() makes before every test function.
bool applicationProxyIsRefusingLoopback()
{
    const QNetworkProxy p = QNetworkProxy::applicationProxy();
    return p.type() == QNetworkProxy::HttpProxy
        && p.hostName() == QStringLiteral("127.0.0.1")
        && p.port() == 1;
}

// Installs the same refusing proxy for one scope and restores the previous
// one. Nests harmlessly inside the suite-level proxy; kept where a case needs
// a socket to be refused.
struct DeadProxy {
    QNetworkProxy saved;
    DeadProxy() : saved(QNetworkProxy::applicationProxy())
    {
        QNetworkProxy::setApplicationProxy(refusingLoopbackProxy());
    }
    ~DeadProxy() { QNetworkProxy::setApplicationProxy(saved); }
};

// A NetworkAccess with no disk cache.
NetworkAccess *makeNet(QObject *owner, bool allowed)
{
    NetworkAccess *net = new NetworkAccess(QStringLiteral("tst/1"), QString(), owner);
    net->setNetworkAllowed(allowed);
    return net;
}

} // namespace

class tst_TileLoader : public QObject
{
    Q_OBJECT

    // The application proxy as this process found it, restored by
    // cleanupTestCase().
    QNetworkProxy m_savedProxy;

private slots:
    void initTestCase()
    {
        TST_INSTALL_WIRING_MESSAGE_HANDLER();
        // One test reads src/map/TileLoader.cpp via SAILTOILET_SRC_ROOT;
        // it must be this tree's root.
        TST_VERIFY_BAKED_DIR(SAILTOILET_SRC_ROOT, "");

        // Point the whole process at the refusing loopback proxy, so a
        // genuinely issued tile request can never reach the real tile host.
        m_savedProxy = QNetworkProxy::applicationProxy();
        QNetworkProxy::setApplicationProxy(refusingLoopbackProxy());
        QVERIFY2(applicationProxyIsRefusingLoopback(),
                 "the suite-level dead proxy did not take: no case below may run, "
                 "because a genuinely issued tile request would go to the real "
                 "tile.openstreetmap.org (AR-2's conduct limb)");
    }

    // Runs before every test function: a case that left the application
    // proxy changed is caught here.
    void init()
    {
        QVERIFY2(applicationProxyIsRefusingLoopback(),
                 "the application proxy is not the refusing loopback this suite "
                 "installs in initTestCase(): a genuinely issued tile request in "
                 "this function would go to the real tile.openstreetmap.org");
    }

    void cleanupTestCase()
    {
        QNetworkProxy::setApplicationProxy(m_savedProxy);
    }
    void outageSchedule();
    void outageStatusTable_data();
    void outageStatusTable();
    void pauseIssuesNothingForAnyViewportChange();
    void everyRequestIsAnsweredExactlyOnce();
    void invalidCoordinatesAreRefused();
    void flickHoldsRequests();
    void noPrefetchApiExists();

    // abort ordering
    void theAbortSitesShareOneOrderedHelper();

    // the "tile host answered" recovery signal
    void tileHostAnsweredIsBoundedByStateNotByTime();

    // outage ladder and pending queue
    void theLadderIsPinnedInBothDirections();
    void everyQueuedKeyLeavesByExactlyOneOfThreeRoutes();
    void theQueueIsStampedFromTheMonotonicClock();

    // recovery on the minute tick
    void pauseEndIsActedOnExactlyOnceByTheMinuteTick();
    void tickBeforeThePauseEndsDoesNothing();
    void tickWithTheGateClosedKeepsTheRecoveryArmed();
    void theLadderStillDoublesAfterARecovery();
    void theLadderDecaysOnlyAfterKOutageDecaySeconds();
    void theLadderDecaysFromAClockReadingOfZero();
    void theDecayReferencePointStartsAtTheNeverSentinel();
    void theQuietPeriodIsMeasuredFromThePauseEnd();
    void outageWarningNamesTheReasonAndTheStatus();

    // a served Retry-After is obeyed when it is the longer pause
    void retryAfterParse_data();
    void retryAfterParse();
    void servedRetryAfterMovesOnlyThePauseEnd();

    // QML surface
    void qmlSurfaceIsExactlyTheAllowlist();
    void mapControllerSlotsArePrivateAndReachableByName();
    void tilesPausedIsGoneAndOnMinuteTickIsAPrivateSlot();
};

void tst_TileLoader::outageSchedule()
{
    // 60 s the first time, doubling to a 300 s cap.
    QCOMPARE(TileLoader::nextOutageSeconds(0), 60);
    QCOMPARE(TileLoader::nextOutageSeconds(60), 120);
    QCOMPARE(TileLoader::nextOutageSeconds(120), 240);
    QCOMPARE(TileLoader::nextOutageSeconds(240), 300);
    QCOMPARE(TileLoader::nextOutageSeconds(300), 300);
    QCOMPARE(TileLoader::nextOutageSeconds(-5), 60);

    TileLoader loader(nullptr);
    QCOMPARE(loader.outagePauseSeconds(), 0);
    QVERIFY(!loader.tilesPaused());
    QCOMPARE(loader.lastFailureClass(), int(TileLoader::NoFailure));

    QSignalSpy spy(&loader, SIGNAL(lastFailureClassChanged()));
    TST_VERIFY_SPY(spy);
    loader.enterOutage();
    QCOMPARE(loader.outagePauseSeconds(), 60);
    QVERIFY(loader.tilesPaused());
    QCOMPARE(loader.lastFailureClass(), int(TileLoader::Blocked));
    QCOMPARE(spy.count(), 1);

    loader.enterOutage();
    QCOMPARE(loader.outagePauseSeconds(), 120);
    loader.enterOutage();
    loader.enterOutage();
    QCOMPARE(loader.outagePauseSeconds(), 300);
    loader.enterOutage();
    QCOMPARE(loader.outagePauseSeconds(), 300); // capped
}

void tst_TileLoader::outageStatusTable_data()
{
    QTest::addColumn<int>("status");
    QTest::addColumn<bool>("outage");
    QTest::newRow("200") << 200 << false;
    QTest::newRow("204") << 204 << false;
    QTest::newRow("304") << 304 << false;
    QTest::newRow("400") << 400 << false;
    QTest::newRow("403") << 403 << true;
    QTest::newRow("404") << 404 << false;
    QTest::newRow("418") << 418 << false;
    QTest::newRow("429") << 429 << true;
    QTest::newRow("500") << 500 << true;
    QTest::newRow("502") << 502 << true;
    QTest::newRow("503") << 503 << true;
    QTest::newRow("504") << 504 << true;
    QTest::newRow("599") << 599 << true;
    QTest::newRow("600") << 600 << false;
    QTest::newRow("none") << 0 << false;
}

void tst_TileLoader::outageStatusTable()
{
    QFETCH(int, status);
    QFETCH(bool, outage);
    QCOMPARE(TileLoader::isOutageStatus(status), outage);
}

void tst_TileLoader::pauseIssuesNothingForAnyViewportChange()
{
    // After a refusal the loader admits no tile request, however many
    // viewport changes arrive. Each is answered immediately with Blocked, so
    // no QQuickImageResponse is left hanging.
    TileLoader loader(nullptr);
    loader.enterOutage();

    int answers = 0;
    int lastClass = -1;
    connect(&loader, &TileLoader::fetched,
            [&](QString, QByteArray data, bool ok, int cls) {
                ++answers;
                lastClass = cls;
                QVERIFY(!ok);
                QVERIFY(data.isEmpty());
            });

    for (int viewport = 0; viewport < 10; ++viewport) {
        // resetViewportFailures() is a private slot; reach it by name, as
        // MapController does.
        QVERIFY(QMetaObject::invokeMethod(&loader, "resetViewportFailures", Qt::DirectConnection));
        // a viewport change does NOT lift the pause
        for (int i = 0; i < 12; ++i) {
            const int x = 8800 + viewport;
            loader.requestFetch(TileLoader::keyFor(14, x, 5370 + i), 14, x, 5370 + i);
        }
    }

    QCOMPARE(answers, 120);
    QCOMPARE(lastClass, int(TileLoader::Blocked));
    QVERIFY(loader.tilesPaused());
    QCOMPARE(loader.outagePauseSeconds(), 60); // still the first pause: no re-entry
}

void tst_TileLoader::everyRequestIsAnsweredExactlyOnce()
{
    // With no NetworkAccess the foreground gate is closed, which must still
    // produce exactly one answer per request (a waiter that is never
    // answered is an Image stuck in Loading forever).
    TileLoader loader(nullptr);
    QHash<QString, int> answers;
    connect(&loader, &TileLoader::fetched,
            [&](QString key, QByteArray, bool ok, int cls) {
                answers[key] += 1;
                QVERIFY(!ok);
                QCOMPARE(cls, int(TileLoader::NoFailure)); // gate closed is not a diagnosis
            });

    for (int i = 0; i < 5; ++i) {
        const QString key = TileLoader::keyFor(16, 35208 + i, 21493);
        loader.requestFetch(key, 16, 35208 + i, 21493);
    }
    QCOMPARE(answers.size(), 5);
    for (QHash<QString, int>::const_iterator it = answers.constBegin();
         it != answers.constEnd(); ++it) {
        QCOMPARE(it.value(), 1);
    }
    QCOMPARE(loader.lastFailureClass(), int(TileLoader::NoFailure));
}

void tst_TileLoader::invalidCoordinatesAreRefused()
{
    // The loader turns integers into a URL, so it re-checks them itself.
    TileLoader loader(nullptr);
    int answers = 0;
    int lastClass = -1;
    connect(&loader, &TileLoader::fetched,
            [&](QString, QByteArray, bool ok, int cls) { ++answers; lastClass = cls; QVERIFY(!ok); });

    loader.requestFetch(QStringLiteral("bogus"), -1, 0, 0);
    QCOMPARE(lastClass, int(TileLoader::BadResponse));
    loader.requestFetch(QStringLiteral("bogus"), 20, 0, 0);
    QCOMPARE(lastClass, int(TileLoader::BadResponse));
    loader.requestFetch(QStringLiteral("bogus"), 14, -1, 0);
    QCOMPARE(lastClass, int(TileLoader::BadResponse));
    loader.requestFetch(QStringLiteral("bogus"), 14, 0, 16384);
    QCOMPARE(lastClass, int(TileLoader::BadResponse));
    loader.requestFetch(QStringLiteral("bogus"), 19, 524288, 0);
    QCOMPARE(lastClass, int(TileLoader::BadResponse));
    QCOMPARE(answers, 5);

    // The in-range extremes are not refused here (the gate answers instead).
    loader.requestFetch(TileLoader::keyFor(2, 3, 3), 2, 3, 3);
    QCOMPARE(lastClass, int(TileLoader::NoFailure));
    loader.requestFetch(TileLoader::keyFor(19, 524287, 524287), 19, 524287, 524287);
    QCOMPARE(lastClass, int(TileLoader::NoFailure));
}

// While flicking, requests are held; kFlickReleaseMs after motion stops they
// are all released at once. (Release order is tested in
// theQueueIsStampedFromTheMonotonicClock().)
void tst_TileLoader::flickHoldsRequests()
{
    TileLoader loader(nullptr);
    int answers = 0;
    connect(&loader, &TileLoader::fetched,
            [&](QString, QByteArray, bool, int) { ++answers; });

    // setFlicking() is a private slot; MapController drives it by name, and
    // so does this test.
    QVERIFY(QMetaObject::invokeMethod(&loader, "setFlicking", Qt::DirectConnection,
                                      Q_ARG(bool, true)));
    for (int i = 0; i < 8; ++i) {
        loader.requestFetch(TileLoader::keyFor(14, 8802, 5370 + i), 14, 8802, 5370 + i);
    }
    QCOMPARE(answers, 0);   // nothing issued and nothing answered while flicking
    QTest::qWait(200);
    QCOMPARE(answers, 0);   // still held: the release timer only starts on stop

    QVERIFY(QMetaObject::invokeMethod(&loader, "setFlicking", Qt::DirectConnection,
                                      Q_ARG(bool, false)));
    QCOMPARE(answers, 0);   // not released immediately either
    QTest::qWait(TileLoader::kFlickReleaseMs + 150);
    QCOMPARE(answers, 8);   // released once, after the delay -- ALL of them
}

void tst_TileLoader::noPrefetchApiExists()
{
    // There is no entry point that could fetch an area, a zoom range or an
    // offline map.
    const QMetaObject *mo = &TileLoader::staticMetaObject;
    for (int i = 0; i < mo->methodCount(); ++i) {
        const QByteArray name = mo->method(i).name().toLower();
        QVERIFY2(!name.contains("prefetch"), name.constData());
        QVERIFY2(!name.contains("download"), name.constData());
        QVERIFY2(!name.contains("offline"), name.constData());
        QVERIFY2(!name.contains("area"), name.constData());
        QVERIFY2(!name.contains("save"), name.constData());
    }
    // The fetch entry point is not a meta-method at all: as a public slot it
    // would let QML fetch arbitrary tiles.
    QVERIFY(mo->indexOfMethod("requestFetch(QString,int,int,int)") < 0);
    QVERIFY(mo->indexOfMethod("cancel(QString)") < 0);
    // cancelAll() stays: MapPage calls it when the page goes Inactive.
    QVERIFY(mo->indexOfMethod("cancelAll()") >= 0);

    // The test seams are plain C++ methods too: as meta-methods, QML could
    // forge completions or move the clock the outage pause is measured on.
    QVERIFY(mo->indexOfMethod("noteTileCompletionForTest(bool,int,int)") < 0);
    // The retired signature must be gone, not merely unused.
    QVERIFY(mo->indexOfMethod("noteTileTransferForTest(bool)") < 0);
    QVERIFY(mo->indexOfMethod("advanceTestClockMs(qint64)") < 0);
    QVERIFY(mo->indexOfMethod("enterOutage()") < 0);
}

// Read from the shipped source: every HttpRequestGuard::abortReply( call in
// src/map/TileLoader.cpp is inside abortInFlight(), which does disconnect ->
// abortReply -> noteCompletion -> deleteLater in that order, so the outcome
// is latched before it is read and no completion is counted twice.
void tst_TileLoader::theAbortSitesShareOneOrderedHelper()
{
    QFile f(QStringLiteral(SAILTOILET_SRC_ROOT "/src/map/TileLoader.cpp"));
    QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), qPrintable(f.fileName()));
    const QStringList lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));

    int helperStart = -1;
    int helperEnd = -1;
    QVector<int> abortSites;
    QVector<int> helperCalls;
    for (int i = 0; i < lines.size(); ++i) {
        const QString line = lines.at(i);
        if (line.startsWith(QStringLiteral("void TileLoader::"))) {
            if (helperStart >= 0 && helperEnd < 0) {
                helperEnd = i;
            }
            if (line.contains(QStringLiteral("abortInFlight("))) {
                helperStart = i;
            }
        }
        // Comment lines are skipped: the rule is about calls.
        const QString code = line.trimmed().startsWith(QStringLiteral("//"))
                                 ? QString() : line;
        if (code.contains(QStringLiteral("HttpRequestGuard::abortReply("))) {
            abortSites.append(i);
        }
        if (code.contains(QStringLiteral("abortInFlight(")) && !line.startsWith(QStringLiteral("void "))) {
            helperCalls.append(i);
        }
    }
    if (helperStart >= 0 && helperEnd < 0) {
        helperEnd = lines.size();
    }
    QVERIFY2(helperStart >= 0, "TileLoader::abortInFlight() must exist: the abort ordering "
                               "lives in ONE place, not once per abort site");

    // (1) Every abort of an in-flight reply goes through the helper.
    QCOMPARE(abortSites.size(), 1);
    QVERIFY2(abortSites.at(0) > helperStart && abortSites.at(0) < helperEnd,
             "the only HttpRequestGuard::abortReply( in TileLoader.cpp must be inside "
             "abortInFlight()");

    // (2) Both abort sites the tree has today call it, and nothing else does.
    QCOMPARE(helperCalls.size(), 2);

    // (3) The order inside the helper.
    const QString helper = QStringList(lines.mid(helperStart, helperEnd - helperStart))
                               .join(QLatin1Char('\n'));
    const int iDisconnect = helper.indexOf(QStringLiteral("disconnect(this)"));
    const int iAbort      = helper.indexOf(QStringLiteral("HttpRequestGuard::abortReply("));
    const int iNote       = helper.indexOf(QStringLiteral("noteCompletion("));
    const int iDelete     = helper.indexOf(QStringLiteral("deleteLater()"));
    QVERIFY2(iDisconnect >= 0, "MIT-NET-11(b)'s disconnect(this) STAYS");
    QVERIFY2(iAbort > iDisconnect, "disconnect before abort: otherwise the reply lambda runs too "
                                   "and the completion is counted twice");
    QVERIFY2(iNote > iAbort, "abortReply before noteCompletion: the outcome and the reach must be "
                             "latched before they are read");
    QVERIFY2(iDelete > iNote, "noteCompletion before deleteLater: the reply must still be alive");
}

// The "tile host answered" recovery signal

// Emitted at most once per lost -> made contact transition, so the ~84-tile
// recovery burst produces exactly one emission and needs no debounce timer.
void tst_TileLoader::tileHostAnsweredIsBoundedByStateNotByTime()
{
    TileLoader loader(nullptr);
    QSignalSpy spy(&loader, SIGNAL(tileHostAnswered()));
    TST_VERIFY_SPY(spy);

    // A cache hit emits nothing: it completes Ok with
    // SourceIsFromCacheAttribute true, and counting it would claim the host
    // answered while offline over a fully cached viewport.
    for (int i = 0; i < 20; ++i) {
        noteCacheHit(loader);
    }
    QCOMPARE(spy.count(), 0);

    // The first network-served tile of a session emits once: "never asked"
    // is not "the link is up".
    noteServedTile(loader);
    QCOMPARE(spy.count(), 1);

    // A second burst with NO intervening ReachNotSent emits zero.
    for (int i = 0; i < 20; ++i) {
        noteServedTile(loader);
    }
    QCOMPARE(spy.count(), 1);

    // A proven local failure re-arms it, and emits nothing itself.
    noteLocalFailure(loader);
    QCOMPARE(spy.count(), 1);

    // ...and the ~84-delegate recovery burst that follows emits exactly ONE.
    for (int i = 0; i < 84; ++i) {
        noteServedTile(loader);
    }
    QCOMPARE(spy.count(), 2);

    // A cache hit does not re-arm it either (it is not a ReachNotSent
    // completion), so a fully cached viewport cannot manufacture a second
    // "the host answered us".
    for (int i = 0; i < 20; ++i) {
        noteCacheHit(loader);
    }
    noteServedTile(loader);
    QCOMPARE(spy.count(), 2);

    // No payload, and it is not networkResumed(); the two mean different
    // things.
    const QMetaObject *mo = &TileLoader::staticMetaObject;
    const int sig = mo->indexOfSignal("tileHostAnswered()");
    QVERIFY(sig >= 0);
    QCOMPARE(mo->method(sig).parameterCount(), 0);
    QVERIFY(mo->indexOfSignal("networkResumed()") >= 0);
    QVERIFY(mo->indexOfSignal("networkResumed()") != sig);

    // And no timer was added to reach that bound.
    QCOMPARE(spy.count(), 2);
}

namespace {

// ---- A loopback proxy that accepts and then says nothing ----------------
// Unlike DeadProxy, an issued request stays in flight for the whole of a
// qWait(). Still loopback; the previous proxy is restored on destruction.
class StallingProxy
{
public:
    StallingProxy()
        : m_saved(QNetworkProxy::applicationProxy())
        , m_ok(false)
    {
        m_ok = m_server.listen(QHostAddress::LocalHost, 0);
        if (m_ok) {
            QNetworkProxy::setApplicationProxy(
                QNetworkProxy(QNetworkProxy::HttpProxy,
                              QStringLiteral("127.0.0.1"), m_server.serverPort()));
        }
    }
    ~StallingProxy()
    {
        QNetworkProxy::setApplicationProxy(m_saved);
        m_server.close();
    }
    bool listening() const { return m_ok; }

private:
    QTcpServer m_server;
    QNetworkProxy m_saved;
    bool m_ok;
};

// Counts QTimer firings in this process through an application event
// filter, without touching TileLoader internals. The filter never consumes
// an event.
class TimerFirings : public QObject
{
public:
    TimerFirings() : first(0), only(0), count(0)
    {
        if (QCoreApplication::instance()) {
            QCoreApplication::instance()->installEventFilter(this);
        }
    }
    ~TimerFirings()
    {
        if (QCoreApplication::instance()) {
            QCoreApplication::instance()->removeEventFilter(this);
        }
    }
    QObject *first;     // the first QTimer seen to fire
    QObject *only;      // when set, the only receiver counted
    int count;
    void reset() { count = 0; }

protected:
    bool eventFilter(QObject *obj, QEvent *ev)
    {
        if (ev && ev->type() == QEvent::Timer && obj && obj->inherits("QTimer")) {
            if (!first) {
                first = obj;
            }
            if (!only || only == obj) {
                ++count;
            }
        }
        return false;
    }
};

} // namespace

// TileLoader's QML-visible surface is exactly {cancelAll} with no writable
// property (tests/qmlsurface/QmlSurfaceAllowlist.h).
void tst_TileLoader::qmlSurfaceIsExactlyTheAllowlist()
{
    QString why;
    QVERIFY2(assertQmlSurface(TileLoader::staticMetaObject, &why), qPrintable(why));
}

// MapController holds this object as a plain QObject* and invokes both slots
// by name, so they must stay meta-methods (private ones) or those calls
// become silent no-ops.
void tst_TileLoader::mapControllerSlotsArePrivateAndReachableByName()
{
    const QMetaObject *mo = &TileLoader::staticMetaObject;

    const int flick = mo->indexOfSlot("setFlicking(bool)");
    QVERIFY2(flick >= 0, "MapController invokes setFlicking(bool) BY NAME");
    QCOMPARE(mo->method(flick).access(), QMetaMethod::Private);

    const int reset = mo->indexOfSlot("resetViewportFailures()");
    QVERIFY2(reset >= 0, "MapController invokes resetViewportFailures() BY NAME");
    QCOMPARE(mo->method(reset).access(), QMetaMethod::Private);

    TileLoader loader(nullptr);
    QVERIFY(QMetaObject::invokeMethod(&loader, "setFlicking", Qt::DirectConnection,
                                      Q_ARG(bool, true)));
    QVERIFY(QMetaObject::invokeMethod(&loader, "setFlicking", Qt::DirectConnection,
                                      Q_ARG(bool, false)));
    QVERIFY(QMetaObject::invokeMethod(&loader, "resetViewportFailures", Qt::DirectConnection));
}

// The allowlist sees only public meta-methods and writable properties, so it
// cannot see a removed read-only property or an added private slot. These
// assertions cover that gap.
void tst_TileLoader::tilesPausedIsGoneAndOnMinuteTickIsAPrivateSlot()
{
    const QMetaObject *mo = &TileLoader::staticMetaObject;

    // tilesPaused is not on the QML surface: its value depends on the clock,
    // so an honest NOTIFY would need a timer at the pause's end.
    QVERIFY2(mo->indexOfProperty("tilesPaused") < 0,
             "tilesPaused is C++-only since cycle 5 (AC-12.22)");
    // Control: the property that did stay is still found.
    QVERIFY(mo->indexOfProperty("lastFailureClass") >= 0);

    // ...and the C++ accessor stays; this suite reads it everywhere.
    TileLoader loader(Q_NULLPTR);
    QVERIFY(!loader.tilesPaused());
    loader.enterOutage();
    QVERIFY(loader.tilesPaused());

    // AppGraph invokes onMinuteTick() by name off the minute tick, so it
    // must stay a meta-method, and a private one so QML cannot drive
    // recovery.
    const int tick = mo->indexOfSlot("onMinuteTick()");
    QVERIFY2(tick >= 0, "AppGraph invokes onMinuteTick() BY NAME from ClockService::nowUtcChanged");
    QCOMPARE(mo->method(tick).access(), QMetaMethod::Private);

    // The Retry-After parse and enterOutage() are plain C++, not
    // meta-methods: QML can neither feed the loader a Retry-After nor open
    // an outage of its own.
    QVERIFY(mo->indexOfMethod("retryAfterSeconds(QByteArray)") < 0);
    QVERIFY(mo->indexOfMethod("enterOutage(int,int,int)") < 0);
    QVERIFY(mo->indexOfMethod("enterOutage(int,int)") < 0);
    QVERIFY(mo->indexOfMethod("enterOutage(int)") < 0);
}

// The tile channel recovers by itself on the minute tick, reached by name as
// AppGraph does. Time moves only through advanceTestClockMs().

// (a) The pause ends, the tick acts once, and a second tick for the same
//     pause end does nothing (disarm before emitting).
void tst_TileLoader::pauseEndIsActedOnExactlyOnceByTheMinuteTick()
{
    QObject owner;
    // The gate is opened before the loader exists, so onNetworkAllowedChanged
    // never fires and every networkResumed() counted below is the tick's.
    NetworkAccess *net = makeNet(&owner, true);
    TileLoader loader(net);

    QSignalSpy resumed(&loader, &TileLoader::networkResumed);
    TST_VERIFY_SPY(resumed);

    loader.enterOutage();
    QCOMPARE(loader.outagePauseSeconds(), 60);
    QVERIFY(loader.tilesPaused());

    loader.advanceTestClockMs(60 * 1000 + 1);
    QVERIFY(!loader.tilesPaused());

    QVERIFY(QMetaObject::invokeMethod(&loader, "onMinuteTick", Qt::DirectConnection));
    QCOMPARE(resumed.count(), 1);

    // Disarmed: the ticks that follow inside this same pause end are no-ops.
    QVERIFY(QMetaObject::invokeMethod(&loader, "onMinuteTick", Qt::DirectConnection));
    QVERIFY(QMetaObject::invokeMethod(&loader, "onMinuteTick", Qt::DirectConnection));
    QCOMPARE(resumed.count(), 1);

    // Recovery is a signal, not a fetch: nothing here reached the network.
    QCOMPARE(net->requestCount(), 0);
}

// (b) A tick while the pause is still running changes nothing.
void tst_TileLoader::tickBeforeThePauseEndsDoesNothing()
{
    QObject owner;
    NetworkAccess *net = makeNet(&owner, true);
    TileLoader loader(net);

    QSignalSpy resumed(&loader, &TileLoader::networkResumed);
    TST_VERIFY_SPY(resumed);

    loader.enterOutage();
    for (int i = 0; i < 3; ++i) {
        loader.advanceTestClockMs(15 * 1000);       // 15, 30, 45 s into a 60 s pause
        QVERIFY(QMetaObject::invokeMethod(&loader, "onMinuteTick", Qt::DirectConnection));
        QCOMPARE(resumed.count(), 0);
        QVERIFY(loader.tilesPaused());
    }
    QCOMPARE(net->requestCount(), 0);
}

// (c) A tick with the foreground gate closed emits nothing and leaves the
//     recovery armed, so a pause that ended while backgrounded is not
//     silently spent.
void tst_TileLoader::tickWithTheGateClosedKeepsTheRecoveryArmed()
{
    // First, the null-NetworkAccess half: no gate at all, so no recovery.
    {
        TileLoader loader(Q_NULLPTR);
        QSignalSpy resumed(&loader, &TileLoader::networkResumed);
        TST_VERIFY_SPY(resumed);
        loader.enterOutage();
        loader.advanceTestClockMs(60 * 1000 + 1);
        QVERIFY(QMetaObject::invokeMethod(&loader, "onMinuteTick", Qt::DirectConnection));
        QCOMPARE(resumed.count(), 0);
    }

    QObject owner;
    NetworkAccess *net = makeNet(&owner, false);    // gate closed
    TileLoader loader(net);

    QSignalSpy resumed(&loader, &TileLoader::networkResumed);
    TST_VERIFY_SPY(resumed);

    loader.enterOutage();
    loader.advanceTestClockMs(60 * 1000 + 1);
    QVERIFY(QMetaObject::invokeMethod(&loader, "onMinuteTick", Qt::DirectConnection));
    QCOMPARE(resumed.count(), 0);

    // Opening the gate is itself an emitter of networkResumed
    // (onNetworkAllowedChanged), so the tick's emission is counted as the
    // increment over that, not as an absolute.
    net->setNetworkAllowed(true);
    const int afterGate = resumed.count();
    QCOMPARE(afterGate, 1);

    QVERIFY(QMetaObject::invokeMethod(&loader, "onMinuteTick", Qt::DirectConnection));
    QCOMPARE(resumed.count(), afterGate + 1);       // still armed, and now spent

    QVERIFY(QMetaObject::invokeMethod(&loader, "onMinuteTick", Qt::DirectConnection));
    QCOMPARE(resumed.count(), afterGate + 1);
    QCOMPARE(net->requestCount(), 0);
}

// (d) After a recovery the next refusal is charged the doubled pause, and
//     the pause still admits nothing. With the gate closed for the probe, a
//     request the outage refused is answered Blocked, otherwise NoFailure.
void tst_TileLoader::theLadderStillDoublesAfterARecovery()
{
    QObject owner;
    NetworkAccess *net = makeNet(&owner, true);
    TileLoader loader(net);

    int lastClass = -1;
    int answers = 0;
    connect(&loader, &TileLoader::fetched,
            [&](QString, QByteArray, bool ok, int cls) { ++answers; lastClass = cls; QVERIFY(!ok); });

    loader.enterOutage();                            // ladder: 60
    QCOMPARE(loader.outagePauseSeconds(), 60);
    loader.advanceTestClockMs(60 * 1000 + 1);
    QVERIFY(QMetaObject::invokeMethod(&loader, "onMinuteTick", Qt::DirectConnection));

    // Close the gate again so the re-request cannot leave the process, and
    // show that the gate, not the outage, answers it.
    net->setNetworkAllowed(false);
    answers = 0;
    loader.requestFetch(TileLoader::keyFor(14, 8802, 5380), 14, 8802, 5380);
    QCOMPARE(answers, 1);
    QCOMPARE(lastClass, int(TileLoader::NoFailure));

    // Still refusing: the next entry is the doubled pause, not a fresh 60.
    loader.enterOutage();
    QCOMPARE(loader.outagePauseSeconds(), 120);
    QVERIFY(loader.tilesPaused());

    answers = 0;
    for (int viewport = 0; viewport < 10; ++viewport) {
        QVERIFY(QMetaObject::invokeMethod(&loader, "resetViewportFailures", Qt::DirectConnection));
        for (int i = 0; i < 12; ++i) {
            const int x = 9100 + viewport;
            loader.requestFetch(TileLoader::keyFor(14, x, 5370 + i), 14, x, 5370 + i);
        }
    }
    QCOMPARE(answers, 120);
    QCOMPARE(lastClass, int(TileLoader::Blocked));
    QCOMPARE(loader.outagePauseSeconds(), 120);      // no re-entry during the pause
    QCOMPARE(net->requestCount(), 0);
}

// (e) A ladder that has been quiet for kOutageDecaySeconds restarts at
//     kOutageFirstSeconds; one that has not, does not.
void tst_TileLoader::theLadderDecaysOnlyAfterKOutageDecaySeconds()
{
    // Measured from the previous pause's end, the largest gap a
    // still-refusing host can produce is ~75 s (tick latency + guard
    // deadline); 900 is a 12x margin.
    QCOMPARE(int(TileLoader::kOutageDecaySeconds), 900);
    QVERIFY(int(TileLoader::kOutageDecaySeconds) >= 12 * (60 + 15));

    // Each case advances the clock 1 ms before the first enterOutage();
    // theLadderDecaysFromAClockReadingOfZero() covers the case without it.
    // Advances are "the previous pause" + "the quiet period under test".
    {   // quiet for 901 s after a 60 s pause: back to 60
        TileLoader loader(Q_NULLPTR);
        loader.advanceTestClockMs(1);
        loader.enterOutage();
        QCOMPARE(loader.outagePauseSeconds(), 60);
        loader.advanceTestClockMs(qint64(60 + 901) * 1000);   // 60 s pause + 901 s quiet
        loader.enterOutage();
        QCOMPARE(loader.outagePauseSeconds(), 60);
    }
    {   // quiet for only 61 s: the ratchet holds.
        TileLoader loader(Q_NULLPTR);
        loader.advanceTestClockMs(1);
        loader.enterOutage();
        QCOMPARE(loader.outagePauseSeconds(), 60);
        loader.advanceTestClockMs(qint64(61) * 1000);
        loader.enterOutage();
        QCOMPARE(loader.outagePauseSeconds(), 120);
    }
    {   // just inside the window: the comparison is strictly "more than".
        // 899 s, not 900: real elapsed time adds to the test clock offset, so
        // a boundary-exact assertion would be flaky.
        TileLoader loader(Q_NULLPTR);
        loader.advanceTestClockMs(1);
        loader.enterOutage();
        loader.advanceTestClockMs(qint64(899) * 1000);
        loader.enterOutage();
        QCOMPARE(loader.outagePauseSeconds(), 120);
    }
    {   // the ladder already at the cap decays all the way back.
        // The fourth entry's pause is the 300 s cap, so the quiet period
        // starts 300 s after it.
        TileLoader loader(Q_NULLPTR);
        loader.advanceTestClockMs(1);
        loader.enterOutage();
        loader.enterOutage();
        loader.enterOutage();
        loader.enterOutage();
        QCOMPARE(loader.outagePauseSeconds(), 300);
        loader.advanceTestClockMs(qint64(300 + 901) * 1000);  // 300 s pause + 901 s quiet
        loader.enterOutage();
        QCOMPARE(loader.outagePauseSeconds(), 60);
    }
}

// (e2) The decay works from a clock reading of zero, not when the quiet
//      period is too short, and never on a first entry. ("Never entered" is
//      -1, since 0 is a legitimate reading.)
void tst_TileLoader::theLadderDecaysFromAClockReadingOfZero()
{
    {   // entered at a clock reading of zero
        TileLoader loader(Q_NULLPTR);
        loader.enterOutage();                       // nowMs() == 0
        QCOMPARE(loader.outagePauseSeconds(), 60);

        // The quiet period runs from the pause end: the 60 s pause, then
        // 901 s of quiet.
        loader.advanceTestClockMs(qint64(60 + 901) * 1000);
        loader.enterOutage();
        QCOMPARE(loader.outagePauseSeconds(), 60);
    }
    {   // from the same zero reading, a too-short quiet period still holds
        // the ratchet
        TileLoader loader(Q_NULLPTR);
        loader.enterOutage();
        QCOMPARE(loader.outagePauseSeconds(), 60);

        loader.advanceTestClockMs(qint64(61) * 1000);
        loader.enterOutage();
        QCOMPARE(loader.outagePauseSeconds(), 120);
    }
    {   // a fresh loader does not decay on its first entry, however long it
        // has existed
        TileLoader loader(Q_NULLPTR);
        loader.advanceTestClockMs(qint64(5000) * 1000);
        loader.enterOutage();
        QCOMPARE(loader.outagePauseSeconds(), 60);
        loader.advanceTestClockMs(qint64(61) * 1000);
        loader.enterOutage();
        QCOMPARE(loader.outagePauseSeconds(), 120);  // ladder intact, not reset
    }
}

// (e2b) A freshly constructed loader's decay reference point is the "never"
//       sentinel, read through a plain const method (not a meta-method).
void tst_TileLoader::theDecayReferencePointStartsAtTheNeverSentinel()
{
    TileLoader loader(Q_NULLPTR);

    // A freshly constructed loader has never entered an outage, and "never"
    // is -1: every non-negative value is a legitimate reading.
    QCOMPARE(loader.lastOutagePauseEndMs(), qint64(-1));

    // The seam is not a meta-method, so QML cannot read it.
    QVERIFY(TileLoader::staticMetaObject.indexOfMethod("lastOutagePauseEndMs()") < 0);

    // Control: after one entry the member holds a pause end, which is
    // >= kOutageFirstSeconds * 1000 = 60 000.
    loader.enterOutage();
    QVERIFY2(loader.lastOutagePauseEndMs() >= qint64(60) * 1000,
             qPrintable(QString::number(loader.lastOutagePauseEndMs())));
}

// (e3) The quiet period is measured from the end of the previous pause, not
//      from the entry that set it, so a long served Retry-After cannot make a
//      still-refusing host's ladder decay.
void tst_TileLoader::theQuietPeriodIsMeasuredFromThePauseEnd()
{
    {   // (1) 503 Retry-After: 1200 -> ladder 60, pause
        //     1200 s. 1 260 s later the same host refuses again with no
        //     header: only 60 s of that gap was free time, so the ladder
        //     must not decay and the second pause is the schedule's 120 s.
        TileLoader loader(Q_NULLPTR);
        loader.advanceTestClockMs(1);
        loader.enterOutage(TileLoader::OutageHostRefused, 503, 1200);
        QCOMPARE(loader.outagePauseSeconds(), 60);

        loader.advanceTestClockMs(qint64(1260) * 1000);
        loader.enterOutage(TileLoader::OutageHostRefused, 503, 0);
        QCOMPARE(loader.outagePauseSeconds(), 120);
    }
    {   // (2) one isolated 60 s refusal, an unrelated
        //     refusal an hour later: 3 540 s of measured quiet, far past 900,
        //     so the ladder restarts at 60.
        TileLoader loader(Q_NULLPTR);
        loader.advanceTestClockMs(1);
        loader.enterOutage();
        QCOMPARE(loader.outagePauseSeconds(), 60);

        loader.advanceTestClockMs(qint64(3600) * 1000);
        loader.enterOutage();
        QCOMPARE(loader.outagePauseSeconds(), 60);
    }
    {   // (3) The boundary, no-decay side: the
        //     comparison is strictly "more than", so a quiet period at the
        //     window holds the ratchet. 899 s rather than 900 000 ms because
        //     real elapsed time can only push the difference up.
        TileLoader loader(Q_NULLPTR);
        loader.advanceTestClockMs(1);
        loader.enterOutage();                            // pause end: +60 s
        loader.advanceTestClockMs(qint64(60 + 899) * 1000);
        loader.enterOutage();
        QCOMPARE(loader.outagePauseSeconds(), 120);
    }
    {   // (3, decay side) a fresh loader at pause end + 900 001 ms decays.
        TileLoader loader(Q_NULLPTR);
        loader.advanceTestClockMs(1);
        loader.enterOutage();                            // pause end: +60 s
        loader.advanceTestClockMs(qint64(60) * 1000 + 900001);
        loader.enterOutage();
        QCOMPARE(loader.outagePauseSeconds(), 60);
    }
    {   // (4) Two refusals 1 260 s apart, each
        //     serving Retry-After: 1200. The ladder climbs 60 -> 120 (no
        //     decay), and the effective pause is the host's 1 200 s both
        //     times: the ladder never shortens what the host demanded.
        TileLoader loader(Q_NULLPTR);
        loader.advanceTestClockMs(1);
        loader.enterOutage(TileLoader::OutageHostRefused, 503, 1200);
        QCOMPARE(loader.outagePauseSeconds(), 60);

        loader.advanceTestClockMs(qint64(1199) * 1000);
        QVERIFY(loader.tilesPaused());                   // +1 199 s: still paused
        loader.advanceTestClockMs(qint64(2) * 1000);
        QVERIFY(!loader.tilesPaused());                  // +1 201 s: free again

        loader.advanceTestClockMs(qint64(59) * 1000);    // +1 260 s from entry 1
        loader.enterOutage(TileLoader::OutageHostRefused, 503, 1200);
        QCOMPARE(loader.outagePauseSeconds(), 120);

        loader.advanceTestClockMs(qint64(1199) * 1000);
        QVERIFY(loader.tilesPaused());
        loader.advanceTestClockMs(qint64(2) * 1000);
        QVERIFY(!loader.tilesPaused());
    }
    {   // (5) A second entry while a pause is still
        //     running: the ladder doubles, and the pause end is extended,
        //     never moved earlier: the host's Retry-After: 1200 is not cut
        //     short by a headerless re-entry owing only 120 s.
        TileLoader loader(Q_NULLPTR);
        loader.advanceTestClockMs(1);
        loader.enterOutage(TileLoader::OutageHostRefused, 503, 1200);
        QCOMPARE(loader.outagePauseSeconds(), 60);

        loader.advanceTestClockMs(qint64(10) * 1000);    // deep inside the pause
        loader.enterOutage();
        QCOMPARE(loader.outagePauseSeconds(), 120);

        // Both readings are relative to the first entry: the host's 1 200 s
        // survives the re-entry.
        loader.advanceTestClockMs(qint64(1189) * 1000);  // +1 199 s from entry 1
        QVERIFY(loader.tilesPaused());
        loader.advanceTestClockMs(qint64(2) * 1000);     // +1 201 s from entry 1
        QVERIFY(!loader.tilesPaused());
    }
    {   // (6) The retention is a qMax, not "the
        //     first entry wins": a re-entry whose own end lies beyond the
        //     pause in force pushes the end out (+100 s -> +170 s).
        TileLoader loader(Q_NULLPTR);
        loader.advanceTestClockMs(1);
        loader.enterOutage(TileLoader::OutageHostRefused, 503, 100);
        QCOMPARE(loader.outagePauseSeconds(), 60);

        loader.advanceTestClockMs(qint64(50) * 1000);    // inside the +100 s pause
        loader.enterOutage();
        QCOMPARE(loader.outagePauseSeconds(), 120);

        loader.advanceTestClockMs(qint64(119) * 1000);   // +169 s from entry 1
        QVERIFY(loader.tilesPaused());
        loader.advanceTestClockMs(qint64(2) * 1000);     // +171 s from entry 1
        QVERIFY(!loader.tilesPaused());
    }
}

// (g) The one log line a release build always prints on an outage must carry
//     the reason and HTTP status of a host refusal as "(reason=R status=S)".
void tst_TileLoader::outageWarningNamesTheReasonAndTheStatus()
{
    {   // host refusal
        LogCapture capture;
        TileLoader loader(Q_NULLPTR);
        loader.enterOutage(TileLoader::OutageHostRefused, 429);
        QCOMPARE(outageLines(capture), 1);
        const QString line = lastOutageLine(capture);
        QVERIFY2(line.contains(QLatin1String("for 60 s")), qPrintable(line));
        QVERIFY2(line.contains(QLatin1String("(reason=1 status=429)")), qPrintable(line));
        // It carries no %s-shaped text. Checked inside this scope because the
        // next LogCapture clears the captured list.
        const QStringList ours = capture.categoryPrefix("sailtoilet.");
        for (int i = 0; i < ours.size(); ++i)
            QVERIFY(!ours.at(i).contains(QLatin1String("%s")));
    }
    {   // the argument is the ladder, not the
        // effective pause: 503 with Retry-After: 1200 makes the effective
        // pause 1200 s while the ladder is still 60 s, and the log shows the
        // ladder climbing 60 -> 120 -> 240 -> 300.
        LogCapture capture;
        TileLoader loader(Q_NULLPTR);
        loader.enterOutage(TileLoader::OutageHostRefused, 503, 1200);
        QCOMPARE(loader.outagePauseSeconds(), 60);          // the ladder
        QVERIFY(loader.tilesPaused());                      // ...and the pause is the host's 1200 s
        loader.advanceTestClockMs(qint64(1000) * 1000);
        QVERIFY(loader.tilesPaused());
        QCOMPARE(outageLines(capture), 1);
        const QString served = lastOutageLine(capture);
        QVERIFY2(served.contains(QLatin1String("for 60 s")), qPrintable(served));
        QVERIFY2(!served.contains(QLatin1String("for 1200 s")), qPrintable(served));
        QVERIFY2(served.contains(QLatin1String("(reason=1 status=503)")), qPrintable(served));
        const QStringList ours = capture.categoryPrefix("sailtoilet.");
        for (int i = 0; i < ours.size(); ++i)
            QVERIFY(!ours.at(i).contains(QLatin1String("%s")));
    }
    {   // There is no self-imposed limit: however many tiles the host
        // has served, the next request is issued at once and nothing is
        // logged.
        DeadProxy proxy;
        QObject owner;
        NetworkAccess *net = makeNet(&owner, true);
        LogCapture capture;
        TileLoader loader(net);
        for (int i = 0; i < 5000; ++i) noteServedTile(loader);
        const int base = net->requestCount();
        loader.requestFetch(TileLoader::keyFor(14, 8802, 5390), 14, 8802, 5390);
        QCOMPARE(net->requestCount() - base, 1);
        QCOMPARE(outageLines(capture), 0);
        QCOMPARE(capture.countContaining(QLatin1String("tile throttle")), 0);
        loader.cancelAll();
        const QStringList ours = capture.categoryPrefix("sailtoilet.");
        for (int i = 0; i < ours.size(); ++i)
            QVERIFY(!ours.at(i).contains(QLatin1String("%s")));
    }
}

// A self-imposed tile pause is never shorter than the pause the host served,
// so a 429 that said 600 is not re-approached after our own 60.

void tst_TileLoader::retryAfterParse_data()
{
    QTest::addColumn<QByteArray>("raw");
    QTest::addColumn<int>("seconds");
    QTest::newRow("delta")        << QByteArray("600")                            << 600;
    QTest::newRow("padded")       << QByteArray("  120 ")                         << 120;
    QTest::newRow("clamped")      << QByteArray("99999")                          << 3600;
    QTest::newRow("at the clamp") << QByteArray("3600")                           << 3600;
    // The HTTP-date form is legal but treated as absent rather than guessed
    // at: a clock-skewed device would compute a nonsense delay from it.
    QTest::newRow("http-date")    << QByteArray("Wed, 21 Oct 2026 07:28:00 GMT")  << 0;
    QTest::newRow("negative")     << QByteArray("-5")                             << 0;
    QTest::newRow("empty")        << QByteArray("")                               << 0;
    QTest::newRow("nonsense")     << QByteArray("soon")                           << 0;
    QTest::newRow("zero")         << QByteArray("0")                              << 0;
}

void tst_TileLoader::retryAfterParse()
{
    QFETCH(QByteArray, raw);
    QFETCH(int, seconds);
    QCOMPARE(TileLoader::retryAfterSeconds(raw), seconds);
}

void tst_TileLoader::servedRetryAfterMovesOnlyThePauseEnd()
{
    {   // 429 Retry-After: 600 -- the host's demand is longer than our ladder
        TileLoader loader(Q_NULLPTR);
        loader.enterOutage(TileLoader::OutageHostRefused, 429, 600);
        // The ladder is byte-unchanged: only m_outageUntilMs moved.
        QCOMPARE(loader.outagePauseSeconds(), 60);
        loader.advanceTestClockMs(qint64(300) * 1000);
        QVERIFY2(loader.tilesPaused(), "still paused at +300 s: the host said 600");
        loader.advanceTestClockMs(qint64(301) * 1000);   // +601 s
        QVERIFY(!loader.tilesPaused());
    }
    {   // clamped to kRetryAfterMaxSeconds
        QCOMPARE(int(TileLoader::kRetryAfterMaxSeconds), 3600);
        TileLoader loader(Q_NULLPTR);
        loader.enterOutage(TileLoader::OutageHostRefused, 503, 99999);
        QCOMPARE(loader.outagePauseSeconds(), 60);
        loader.advanceTestClockMs(qint64(3599) * 1000);
        QVERIFY(loader.tilesPaused());
        loader.advanceTestClockMs(qint64(2) * 1000);     // +3601 s
        QVERIFY(!loader.tilesPaused());
    }
    {   // a header shorter than the ladder does not shorten the pause
        TileLoader loader(Q_NULLPTR);
        loader.enterOutage(TileLoader::OutageHostRefused, 429, 10);
        loader.advanceTestClockMs(qint64(11) * 1000);
        QVERIFY2(loader.tilesPaused(), "max(ladder, served), never min");
        loader.advanceTestClockMs(qint64(50) * 1000);    // +61 s
        QVERIFY(!loader.tilesPaused());
    }
    {   // no header: the ladder alone
        TileLoader loader(Q_NULLPTR);
        loader.enterOutage(TileLoader::OutageHostRefused, 403,
                           TileLoader::retryAfterSeconds(QByteArray()));
        QCOMPARE(loader.outagePauseSeconds(), 60);
        loader.advanceTestClockMs(qint64(59) * 1000);
        QVERIFY(loader.tilesPaused());
        loader.advanceTestClockMs(qint64(2) * 1000);     // +61 s
        QVERIFY(!loader.tilesPaused());
    }
    {   // a served pause does not disturb the ladder's climb either
        TileLoader loader(Q_NULLPTR);
        loader.enterOutage(TileLoader::OutageHostRefused, 429, 600);
        QCOMPARE(loader.outagePauseSeconds(), 60);
        loader.advanceTestClockMs(qint64(601) * 1000);
        loader.enterOutage(TileLoader::OutageHostRefused, 429, 600);
        QCOMPARE(loader.outagePauseSeconds(), 120);
    }
}

// Both directions in one case: the app's own traffic never enters the outage
// ladder, however large, while the host path still doubles
// 60 -> 120 -> 240 -> 300.
void tst_TileLoader::theLadderIsPinnedInBothDirections()
{
    {   // ---- THE SELF PATH: heavy traffic, no ladder at all ------------
        DeadProxy proxy;
        QObject owner;
        NetworkAccess *net = makeNet(&owner, true);

        LogCapture capture;
        TileLoader loader(net);
        for (int round = 0; round < 5; ++round) {
            for (int i = 0; i < 2000; ++i) {
                noteServedTile(loader);
            }
            for (int i = 0; i < 12; ++i) {
                loader.requestFetch(TileLoader::keyFor(14, 8870 + round, 5370 + i),
                                    14, 8870 + round, 5370 + i);
            }
            // Not once, not at the fifth time of asking.
            QCOMPARE(loader.outagePauseSeconds(), 0);
            QVERIFY(!loader.tilesPaused());
            QCOMPARE(loader.lastFailureClass(), int(TileLoader::NoFailure));
            loader.cancelAll();
        }
        QCOMPARE(loader.outagePauseSeconds(), 0);
        QCOMPARE(outageLines(capture), 0);
    }
    {   // ---- THE HOST PATH: unchanged, and it must stay unchanged ------
        TileLoader loader(Q_NULLPTR);
        loader.enterOutage(TileLoader::OutageHostRefused, 503);
        QCOMPARE(loader.outagePauseSeconds(), 60);
        loader.enterOutage(TileLoader::OutageHostRefused, 503);
        QCOMPARE(loader.outagePauseSeconds(), 120);
        loader.enterOutage(TileLoader::OutageHostRefused, 503);
        QCOMPARE(loader.outagePauseSeconds(), 240);
        loader.enterOutage(TileLoader::OutageHostRefused, 503);
        QCOMPARE(loader.outagePauseSeconds(), 300);
        loader.enterOutage(TileLoader::OutageHostRefused, 503);
        QCOMPARE(loader.outagePauseSeconds(), 300);     // capped
        QVERIFY(loader.tilesPaused());
        QCOMPARE(loader.lastFailureClass(), int(TileLoader::Blocked));
    }
}

// Every queued key leaves by exactly one of three routes (issued, evicted,
// cancelled), and every route calls finish() exactly once: an unanswered
// response leaves the Image stuck in Image.Loading.
namespace {
void setFlickingByName(TileLoader &loader, bool on)
{
    QVERIFY(QMetaObject::invokeMethod(&loader, "setFlicking", Qt::DirectConnection,
                                      Q_ARG(bool, on)));
}
}

void tst_TileLoader::everyQueuedKeyLeavesByExactlyOneOfThreeRoutes()
{
    {   // ---- ROUTE 1: ISSUED -------------------------------------------
        DeadProxy proxy;
        QObject owner;
        NetworkAccess *net = makeNet(&owner, true);
        TileLoader loader(net);
        const int base = net->requestCount();

        QHash<QString, int> answers;
        QHash<QString, int> classes;
        connect(&loader, &TileLoader::fetched,
                [&](QString key, QByteArray, bool, int cls) {
                    answers[key] += 1;
                    classes[key] = cls;
                });

        setFlickingByName(loader, true);
        QVector<QString> keys;
        for (int i = 0; i < 3; ++i) {
            const QString key = TileLoader::keyFor(14, 8890, 5370 + i);
            keys.append(key);
            loader.requestFetch(key, 14, 8890, 5370 + i);
        }
        QCOMPARE(answers.size(), 0);                // queued, not answered
        QCOMPARE(net->requestCount() - base, 0);    // and not issued
        setFlickingByName(loader, false);

        // Each reaches the wire and is answered once by its own reply (a
        // transport failure, since the proxy refuses; not Blocked).
        QTRY_COMPARE_WITH_TIMEOUT(answers.size(), 3, 5000);
        QCOMPARE(net->requestCount() - base, 3);
        for (int i = 0; i < keys.size(); ++i) {
            QCOMPARE(answers.value(keys.at(i)), 1);
            QVERIFY2(classes.value(keys.at(i)) != int(TileLoader::Blocked),
                     qPrintable(keys.at(i)));
        }
    }
    {   // ---- ROUTE 2: EVICTED ------------------------------------------
        QObject owner;
        NetworkAccess *net = makeNet(&owner, true);
        TileLoader loader(net);
        const int base = net->requestCount();

        QHash<QString, int> answers;
        QVector<QString> order;
        connect(&loader, &TileLoader::fetched,
                [&](QString key, QByteArray data, bool ok, int cls) {
                    answers[key] += 1;
                    order.append(key);
                    QVERIFY(!ok);
                    QVERIFY(data.isEmpty());
                    // The same local answer the foreground gate uses: no
                    // FailureClass, the tile falls back to its z-1 parent.
                    QCOMPARE(cls, int(TileLoader::NoFailure));
                });

        setFlickingByName(loader, true);
        const int overflow = 3;
        const int total = int(TileLoader::kMaxPendingTiles) + overflow;
        QVector<QString> keys;
        for (int i = 0; i < total; ++i) {
            const int x = 8900 + i / 12;
            const int y = 5370 + i % 12;
            const QString key = TileLoader::keyFor(14, x, y);
            keys.append(key);
            loader.advanceTestClockMs(1);           // strictly increasing stamps
            loader.requestFetch(key, 14, x, y);
        }
        // Exactly the overflow, and exactly the OLDEST entries, oldest first.
        QCOMPARE(order.size(), overflow);
        for (int i = 0; i < overflow; ++i) {
            QCOMPARE(order.at(i), keys.at(i));
            QCOMPARE(answers.value(keys.at(i)), 1);
        }
        QCOMPARE(net->requestCount() - base, 0);
        loader.cancelAll();
    }
    {   // ---- ROUTE 3: CANCELLED ----------------------------------------
        QObject owner;
        NetworkAccess *net = makeNet(&owner, true);
        TileLoader loader(net);
        const int base = net->requestCount();

        QHash<QString, int> answers;
        connect(&loader, &TileLoader::fetched,
                [&](QString key, QByteArray data, bool ok, int cls) {
                    answers[key] += 1;
                    QVERIFY(!ok);
                    QVERIFY(data.isEmpty());
                    QCOMPARE(cls, int(TileLoader::NoFailure));
                });

        setFlickingByName(loader, true);
        QVector<QString> keys;
        for (int i = 0; i < 24; ++i) {
            const int x = 8940 + i / 12;
            const int y = 5370 + i % 12;
            const QString key = TileLoader::keyFor(14, x, y);
            keys.append(key);
            loader.requestFetch(key, 14, x, y);
        }
        QCOMPARE(answers.size(), 0);                // all 24 are waiting

        loader.cancelAll();
        QCOMPARE(answers.size(), 24);
        for (int i = 0; i < keys.size(); ++i) {
            QCOMPARE(answers.value(keys.at(i)), 1);
        }
        // A second cancelAll() answers nothing: the queue is empty and no
        // key is answered twice.
        loader.cancelAll();
        QCOMPARE(answers.size(), 24);
        for (int i = 0; i < keys.size(); ++i) {
            QCOMPARE(answers.value(keys.at(i)), 1);
        }
        QCOMPARE(net->requestCount() - base, 0);
    }
    {   // ---- cancel(key): correct as it stands --------------------------
        // cancel(key) removes a pending entry without finish(): its only
        // caller has already answered the response.
        QObject owner;
        NetworkAccess *net = makeNet(&owner, true);
        TileLoader loader(net);

        QHash<QString, int> answers;
        connect(&loader, &TileLoader::fetched,
                [&](QString key, QByteArray, bool, int) { answers[key] += 1; });

        setFlickingByName(loader, true);
        const QString key = TileLoader::keyFor(14, 8960, 5370);
        loader.requestFetch(key, 14, 8960, 5370);
        QCOMPARE(answers.size(), 0);

        loader.cancel(key);
        QCOMPARE(answers.value(key), 0);            // deliberately NOT answered here
        loader.cancelAll();
        QCOMPARE(answers.value(key), 0);            // and it really did leave the queue
        QCOMPARE(answers.size(), 0);
    }
}

// Tile::queuedAtMs comes from the monotonic clock. It is checked through the
// orders that depend on it (release newest-first, eviction oldest-first),
// with inserts ten seconds apart on the loader's clock but not on the wall.
void tst_TileLoader::theQueueIsStampedFromTheMonotonicClock()
{
    {   // ---- RELEASE ORDER IS newest-first -----------------------------
        // The gate is closed, so the release answers each key locally the
        // moment the drain reaches it: the answer order IS the drain order.
        QObject owner;
        NetworkAccess *net = makeNet(&owner, false);
        TileLoader loader(net);

        QElapsedTimer wall;
        wall.start();
        setFlickingByName(loader, true);
        QVector<QString> keys;
        for (int i = 0; i < 3; ++i) {
            const QString key = TileLoader::keyFor(14, 8980 + i, 5370);
            keys.append(key);
            loader.requestFetch(key, 14, 8980 + i, 5370);
            loader.advanceTestClockMs(qint64(10) * 1000);
        }
        QVERIFY2(wall.elapsed() < qint64(10) * 1000, qPrintable(QString::number(wall.elapsed())));

        QVector<QString> order;
        connect(&loader, &TileLoader::fetched,
                [&](QString key, QByteArray, bool, int cls) {
                    order.append(key);
                    QCOMPARE(cls, int(TileLoader::NoFailure));
                });
        setFlickingByName(loader, false);
        QTRY_COMPARE_WITH_TIMEOUT(order.size(), 3, 5000);
        QCOMPARE(order.at(0), keys.at(2));           // newest first
        QCOMPARE(order.at(1), keys.at(1));
        QCOMPARE(order.at(2), keys.at(0));
        QCOMPARE(net->requestCount(), 0);            // nothing left the process
    }
    {   // ---- EVICTION ORDER IS oldest-first ----------------------------
        QObject owner;
        NetworkAccess *net = makeNet(&owner, true);
        TileLoader loader(net);

        QVector<QString> order;
        connect(&loader, &TileLoader::fetched,
                [&](QString key, QByteArray, bool, int) { order.append(key); });

        setFlickingByName(loader, true);
        QVector<QString> keys;
        const int overflow = 4;
        const int total = int(TileLoader::kMaxPendingTiles) + overflow;
        for (int i = 0; i < total; ++i) {
            const int x = 9000 + i / 12;
            const int y = 5370 + i % 12;
            const QString key = TileLoader::keyFor(14, x, y);
            keys.append(key);
            loader.advanceTestClockMs(10);           // ten milliseconds apart
            loader.requestFetch(key, 14, x, y);
        }
        QCOMPARE(order.size(), overflow);
        for (int i = 0; i < overflow; ++i) {
            QCOMPARE(order.at(i), keys.at(i));       // oldest first
        }
        loader.cancelAll();
    }
}

QTEST_MAIN(tst_TileLoader)
#include "tst_tileloader.moc"
