// PositionService: the demand x application-state truth table, the demand
// clamp, and sample acceptance. A fake QGeoPositionInfoSource is injected via
// setSourceFactory(), so nothing touches geoclue.
//
// setApplicationActive(bool) is a private slot (no QML page may call it);
// AppGraph and this suite reach it by name through SET_APP_ACTIVE, which
// asserts the lookup succeeded so no truth-table row passes vacuously.

#include <QtTest>
#include <QMetaEnum>
#include <QMetaMethod>
#include <QMetaObject>
#include <QSet>
#include <QSignalSpy>

#include "location/PositionService.h"
#include "qmlsurface/QmlSurfaceAllowlist.h"
#include "support/TestWiring.h"

#define SET_APP_ACTIVE(ps, on) \
    QVERIFY2(QMetaObject::invokeMethod((ps), "setApplicationActive", Qt::DirectConnection, \
                                       Q_ARG(bool, (on))), \
             "setApplicationActive(bool) is not reachable by name -- the truth table would be vacuous")

class FakeSource : public QGeoPositionInfoSource
{
    Q_OBJECT
public:
    explicit FakeSource(QObject *parent = nullptr)
        : QGeoPositionInfoSource(parent), m_running(false), m_startCount(0), m_stopCount(0)
    {
        ++s_alive;
        ++s_created;
    }
    ~FakeSource() override { --s_alive; }

    QGeoPositionInfo lastKnownPosition(bool) const override { return QGeoPositionInfo(); }
    PositioningMethods supportedPositioningMethods() const override { return AllPositioningMethods; }
    int minimumUpdateInterval() const override { return 1000; }
    Error error() const override { return NoError; }

    void startUpdates() override { m_running = true; ++m_startCount; }
    void stopUpdates() override { m_running = false; ++m_stopCount; }
    void requestUpdate(int) override {}

    void emitPosition(const QGeoPositionInfo &info) { emit positionUpdated(info); }
    void emitError(QGeoPositionInfoSource::Error e) { emit QGeoPositionInfoSource::error(e); }

    bool m_running;
    int m_startCount;
    int m_stopCount;

    static int s_alive;
    static int s_created;
};

int FakeSource::s_alive = 0;
int FakeSource::s_created = 0;

namespace {

QGeoPositionInfo infoAt(double lat, double lon, double acc, int ageSec = 0)
{
    QGeoPositionInfo i(QGeoCoordinate(lat, lon),
                       QDateTime::currentDateTime().addSecs(-ageSec));
    if (acc == acc) {          // not NaN
        i.setAttribute(QGeoPositionInfo::HorizontalAccuracy, acc);
    }
    return i;
}

} // namespace

class tst_positionservice : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { TST_INSTALL_WIRING_MESSAGE_HANDLER(); }
    void qmlSurfaceIsExactlyTheAllowlist();

    void init();

    void neverStartsWithoutDemand();
    void neverStartsWhenInactive();
    void truthTable_data();
    void truthTable();
    void inactiveDeletesSourceDespiteDemand();
    void demandNeverGoesNegative();
    void balancedAcquireRelease();
    void acceptsGoodSample();
    void rejectsBadSamples_data();
    void rejectsBadSamples();
    void unknownAccuracyIsNaNAndNotCoarse();
    void courseOnlyWithDirectionAttribute();
    void nonTerminalErrorDoesNotAbort();
    void accessErrorDisables();

    void qmlCallableSurfaceIsExactlyAcquireAndRelease();
    void setApplicationActiveIsAPrivateSlotReachableByName();
    void stateEnumMatchesTheSearchControllerTable();

private:
    PositionService *make();
    FakeSource *lastSource() const { return m_last; }
    mutable FakeSource *m_last;
};

void tst_positionservice::init()
{
    m_last = nullptr;
    FakeSource::s_alive = 0;
    FakeSource::s_created = 0;
}

PositionService *tst_positionservice::make()
{
    PositionService *ps = new PositionService(this);
    ps->setSourceFactory([this](QObject *parent) -> QGeoPositionInfoSource * {
        FakeSource *s = new FakeSource(parent);
        m_last = s;
        return s;
    });
    return ps;
}

void tst_positionservice::neverStartsWithoutDemand()
{
    PositionService *ps = make();
    SET_APP_ACTIVE(ps, true);
    QCOMPARE(ps->demand(), 0);
    QCOMPARE(FakeSource::s_created, 0);
    QVERIFY(!ps->active());
    delete ps;
}

void tst_positionservice::neverStartsWhenInactive()
{
    PositionService *ps = make();
    SET_APP_ACTIVE(ps, false);
    ps->acquire(QStringLiteral("main"));
    ps->acquire(QStringLiteral("map"));
    QCOMPARE(ps->demand(), 2);
    QCOMPARE(FakeSource::s_created, 0);
    QVERIFY(!ps->active());
    delete ps;
}

void tst_positionservice::truthTable_data()
{
    QTest::addColumn<int>("demand");
    QTest::addColumn<bool>("appActive");
    QTest::addColumn<bool>("shouldRun");

    QTest::newRow("0/inactive") << 0 << false << false;
    QTest::newRow("0/active")   << 0 << true  << false;
    QTest::newRow("1/inactive") << 1 << false << false;
    QTest::newRow("1/active")   << 1 << true  << true;
    QTest::newRow("2/inactive") << 2 << false << false;
    QTest::newRow("2/active")   << 2 << true  << true;
    QTest::newRow("3/inactive") << 3 << false << false;
    QTest::newRow("3/active")   << 3 << true  << true;
}

void tst_positionservice::truthTable()
{
    QFETCH(int, demand);
    QFETCH(bool, appActive);
    QFETCH(bool, shouldRun);

    PositionService *ps = make();
    SET_APP_ACTIVE(ps, appActive);
    for (int i = 0; i < demand; ++i) {
        ps->acquire(QStringLiteral("page"));
    }
    QCOMPARE(ps->demand(), demand);
    QCOMPARE(ps->active(), shouldRun);
    QCOMPARE(FakeSource::s_alive, shouldRun ? 1 : 0);
    if (shouldRun) {
        QVERIFY(lastSource()->m_running);
        QCOMPARE(lastSource()->updateInterval(), PositionService::kUpdateIntervalMs);
    }
    delete ps;
}

void tst_positionservice::inactiveDeletesSourceDespiteDemand()
{
    PositionService *ps = make();
    SET_APP_ACTIVE(ps, true);
    ps->acquire(QStringLiteral("main"));
    QVERIFY(ps->active());
    FakeSource *src = lastSource();

    // Cover slides over / screen blanks: stopUpdates AND delete, even
    // though the page still wants a position.
    SET_APP_ACTIVE(ps, false);
    QCOMPARE(ps->demand(), 1);
    QVERIFY(!ps->active());
    QCOMPARE(src->m_stopCount, 1);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCOMPARE(FakeSource::s_alive, 0);

    // Coming back creates a new source; it is never kept warm.
    SET_APP_ACTIVE(ps, true);
    QVERIFY(ps->active());
    QCOMPARE(FakeSource::s_created, 2);
    delete ps;
}

void tst_positionservice::demandNeverGoesNegative()
{
    PositionService *ps = make();
    SET_APP_ACTIVE(ps, true);
    ps->release(QStringLiteral("never-acquired"));
    ps->release(QStringLiteral("never-acquired"));
    ps->release(QStringLiteral("never-acquired"));
    QCOMPARE(ps->demand(), 0);
    QVERIFY(!ps->active());

    // And the clamp does not leave the counter broken afterwards.
    ps->acquire(QStringLiteral("main"));
    QCOMPARE(ps->demand(), 1);
    QVERIFY(ps->active());
    ps->release(QStringLiteral("main"));
    QCOMPARE(ps->demand(), 0);
    QVERIFY(!ps->active());
    delete ps;
}

void tst_positionservice::balancedAcquireRelease()
{
    PositionService *ps = make();
    SET_APP_ACTIVE(ps, true);
    ps->acquire(QStringLiteral("main"));
    ps->acquire(QStringLiteral("detail"));
    QVERIFY(ps->active());
    ps->release(QStringLiteral("detail"));
    QVERIFY(ps->active());              // main still wants it
    ps->release(QStringLiteral("main"));
    QVERIFY(!ps->active());             // page popped -> session over
    delete ps;
}

void tst_positionservice::acceptsGoodSample()
{
    PositionService *ps = make();
    SET_APP_ACTIVE(ps, true);
    ps->acquire(QStringLiteral("main"));
    QSignalSpy spy(ps, SIGNAL(fixAccepted(double,double,double,qint64)));
    TST_VERIFY_SPY(spy);

    lastSource()->emitPosition(infoAt(52.52, 13.405, 12.0));
    QCOMPARE(spy.count(), 1);
    QVERIFY(ps->hasFix());
    QCOMPARE(ps->state(), int(PositionService::Fixed));
    QCOMPARE(ps->latitude(), 52.52);
    QCOMPARE(ps->longitude(), 13.405);
    QCOMPARE(ps->horizontalAccuracyM(), 12.0);
    QVERIFY(!ps->coarse());

    const PositionSample s = ps->lastSample();
    QVERIFY(s.valid);
    QCOMPARE(s.lat, 52.52);

    lastSource()->emitPosition(infoAt(52.52, 13.405, 500.0));
    QVERIFY(ps->coarse());
    delete ps;
}

void tst_positionservice::rejectsBadSamples_data()
{
    // An int selector rather than a QGeoPositionInfo column: the type is
    // not a registered metatype on the Qt 5.6 API baseline, and declaring
    // it here would clash on hosts where a newer QtPositioning does.
    QTest::addColumn<int>("kind");

    QTest::newRow("invalid")      << 0;
    QTest::newRow("nan lat")      << 1;
    QTest::newRow("nan lon")      << 2;
    QTest::newRow("lat out")      << 3;
    QTest::newRow("lon out")      << 4;
    QTest::newRow("stale 61 s")   << 5;
    QTest::newRow("stale 1 h")    << 6;
    QTest::newRow("no timestamp") << 7;
    QTest::newRow("future 1 h")   << 8;
}

void tst_positionservice::rejectsBadSamples()
{
    QFETCH(int, kind);

    QGeoPositionInfo info;
    switch (kind) {
    case 0: break;                                              // default-constructed
    case 1: info = infoAt(qQNaN(), 13.405, 10.0); break;
    case 2: info = infoAt(52.52, qQNaN(), 10.0); break;
    case 3: info = infoAt(91.0, 13.405, 10.0); break;
    case 4: info = infoAt(52.52, 181.0, 10.0); break;
    case 5: info = infoAt(52.52, 13.405, 10.0, 61); break;
    case 6: info = infoAt(52.52, 13.405, 10.0, 3600); break;
    case 7: info.setCoordinate(QGeoCoordinate(52.52, 13.405)); break;
    case 8: info = infoAt(52.52, 13.405, 10.0, -3600); break;
    default: break;
    }

    PositionService *ps = make();
    SET_APP_ACTIVE(ps, true);
    ps->acquire(QStringLiteral("main"));
    QSignalSpy spy(ps, SIGNAL(fixAccepted(double,double,double,qint64)));
    TST_VERIFY_SPY(spy);

    lastSource()->emitPosition(info);
    QCOMPARE(spy.count(), 0);
    QVERIFY(!ps->hasFix());
    QVERIFY(!ps->lastSample().valid);
    delete ps;
}

void tst_positionservice::unknownAccuracyIsNaNAndNotCoarse()
{
    PositionService *ps = make();
    SET_APP_ACTIVE(ps, true);
    ps->acquire(QStringLiteral("main"));

    // No HorizontalAccuracy attribute at all.
    QGeoPositionInfo i(QGeoCoordinate(52.52, 13.405), QDateTime::currentDateTime());
    lastSource()->emitPosition(i);
    QVERIFY(ps->hasFix());
    QVERIFY(qIsNaN(ps->horizontalAccuracyM()));
    QVERIFY(!ps->coarse());                 // unknown is not "approximate"
    QVERIFY(qIsNaN(ps->lastSample().accuracyM));

    // A non-finite attribute is also "unknown", not "perfect".
    QGeoPositionInfo bad(QGeoCoordinate(52.52, 13.405), QDateTime::currentDateTime());
    bad.setAttribute(QGeoPositionInfo::HorizontalAccuracy, qInf());
    lastSource()->emitPosition(bad);
    QVERIFY(qIsNaN(ps->horizontalAccuracyM()));
    delete ps;
}

void tst_positionservice::courseOnlyWithDirectionAttribute()
{
    PositionService *ps = make();
    SET_APP_ACTIVE(ps, true);
    ps->acquire(QStringLiteral("main"));

    lastSource()->emitPosition(infoAt(52.52, 13.405, 10.0));
    QVERIFY(qIsNaN(ps->courseDeg()));

    QGeoPositionInfo withDir = infoAt(52.52, 13.405, 10.0);
    withDir.setAttribute(QGeoPositionInfo::Direction, 137.0);
    lastSource()->emitPosition(withDir);
    QCOMPARE(ps->courseDeg(), 137.0);

    QGeoPositionInfo badDir = infoAt(52.52, 13.405, 10.0);
    badDir.setAttribute(QGeoPositionInfo::Direction, qQNaN());
    lastSource()->emitPosition(badDir);
    QVERIFY(qIsNaN(ps->courseDeg()));
    delete ps;
}

void tst_positionservice::nonTerminalErrorDoesNotAbort()
{
    // geoclue reports a transient error while warming up; the session must
    // survive it.
    PositionService *ps = make();
    SET_APP_ACTIVE(ps, true);
    ps->acquire(QStringLiteral("main"));
    FakeSource *src = lastSource();

    src->emitError(QGeoPositionInfoSource::UnknownSourceError);
    QVERIFY(ps->active());
    QCOMPARE(FakeSource::s_alive, 1);

    src->emitPosition(infoAt(52.52, 13.405, 10.0));
    QVERIFY(ps->hasFix());
    delete ps;
}

void tst_positionservice::accessErrorDisables()
{
    PositionService *ps = make();
    SET_APP_ACTIVE(ps, true);
    ps->acquire(QStringLiteral("main"));
    lastSource()->emitError(QGeoPositionInfoSource::AccessError);
    QCOMPARE(ps->state(), int(PositionService::Disabled));
    QVERIFY(!ps->active());
    delete ps;
}

// The public slots / Q_INVOKABLEs are exactly {acquire, release}; anything
// else would be callable from any QML page.
void tst_positionservice::qmlCallableSurfaceIsExactlyAcquireAndRelease()
{
    QSet<QByteArray> expected;
    expected << "acquire" << "release";
    const QMetaObject &mo = PositionService::staticMetaObject;
    QSet<QByteArray> actual;
    for (int i = mo.methodOffset(); i < mo.methodCount(); ++i) {
        const QMetaMethod m = mo.method(i);
        if (m.access() != QMetaMethod::Public) continue;
        if (m.methodType() != QMetaMethod::Slot && m.methodType() != QMetaMethod::Method) continue;
        actual.insert(m.name());
    }
    QStringList extra;
    foreach (const QByteArray &n, actual - expected) extra << QString::fromLatin1(n);
    QVERIFY2(extra.isEmpty(),
             qPrintable(QStringLiteral("MIT-INP-09: QML can call method(s) not on the allowlist: ")
                        + extra.join(QStringLiteral(", "))));
    QCOMPARE(actual.size(), 2);
    QVERIFY(actual.contains("acquire"));
    QVERIFY(actual.contains("release"));
}

void tst_positionservice::setApplicationActiveIsAPrivateSlotReachableByName()
{
    const QMetaObject &mo = PositionService::staticMetaObject;
    const int idx = mo.indexOfSlot("setApplicationActive(bool)");
    QVERIFY2(idx >= 0, "AppGraph dispatches setApplicationActive(bool) BY NAME; it must stay a slot");
    QCOMPARE(mo.method(idx).access(), QMetaMethod::Private);

    // And reaching it by name really drives reconcile() (not a vacuous no-op).
    PositionService *ps = make();
    ps->acquire(QStringLiteral("main"));
    QVERIFY(!ps->active());                             // app state unknown-until-told: not running
    SET_APP_ACTIVE(ps, true);
    QVERIFY(ps->active());
    SET_APP_ACTIVE(ps, false);
    QVERIFY(!ps->active());
    delete ps;
}

// SearchController.cpp hardcodes these state numbers because it must not
// include this header. tst_searchcontroller checks the controller against
// this same table; this test checks the table against the real enum.
void tst_positionservice::stateEnumMatchesTheSearchControllerTable()
{
    struct Row { const char *name; int value; };
    const Row table[] = {
        { "Idle",        0 },
        { "Acquiring",   1 },
        { "Fixed",       2 },
        { "Unavailable", 3 },
        { "Disabled",    4 },
    };
    const QMetaObject &mo = PositionService::staticMetaObject;
    const int idx = mo.indexOfEnumerator("State");
    QVERIFY(idx >= 0);
    const QMetaEnum e = mo.enumerator(idx);
    QCOMPARE(e.keyCount(), 5);
    for (int i = 0; i < 5; ++i) {
        QCOMPARE(QByteArray(e.key(i)), QByteArray(table[i].name));
        QCOMPARE(e.value(i), table[i].value);
        QCOMPARE(e.keyToValue(table[i].name), table[i].value);
    }
}

// The QML-visible surface of PositionService is exactly the allowlisted one
// (tests/qmlsurface/QmlSurfaceAllowlist.h).
void tst_positionservice::qmlSurfaceIsExactlyTheAllowlist()
{
    {
        QString why;
        QVERIFY2(assertQmlSurface(PositionService::staticMetaObject, &why), qPrintable(why));
    }
}

QTEST_MAIN(tst_positionservice)
#include "tst_positionservice.moc"
