// ClockService: its QML surface (empty allowlist) and the minute tick's
// start/stop behaviour driven by the private application-state slot.

#include <QtTest>
#include <QSignalSpy>

#include "app/ClockService.h"
#include "qmlsurface/QmlSurfaceAllowlist.h"
#include "support/TestWiring.h"

class tst_clockservice : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { TST_INSTALL_WIRING_MESSAGE_HANDLER(); }
    void qmlSurfaceIsExactlyTheAllowlist();
    void setApplicationActiveIsAPrivateSlotReachableByName();
    void activePropertyIsReadOnly();
    void applicationStateDrivesTheTick();
};

// ClockService exposes no public meta-methods and no writable properties.
void tst_clockservice::qmlSurfaceIsExactlyTheAllowlist()
{
    QString why;
    QVERIFY2(assertQmlSurface(ClockService::staticMetaObject, &why), qPrintable(why));
}

// AppGraph calls setApplicationActive(bool) by name; a by-name miss is silent,
// so the name and its private access are pinned here.
void tst_clockservice::setApplicationActiveIsAPrivateSlotReachableByName()
{
    const QMetaObject &mo = ClockService::staticMetaObject;
    const int idx = mo.indexOfSlot("setApplicationActive(bool)");
    QVERIFY2(idx >= 0, "AppGraph dispatches setApplicationActive(bool) BY NAME; it must stay a slot");
    QCOMPARE(mo.method(idx).access(), QMetaMethod::Private);

    ClockService clock;
    QVERIFY2(QMetaObject::invokeMethod(&clock, "setApplicationActive", Qt::DirectConnection,
                                       Q_ARG(bool, false)),
             "setApplicationActive(bool) is not reachable by name -- AppGraph's dispatch would be a no-op");
    QCOMPARE(clock.active(), false);
}

// `active` is read-only, so QML cannot assign it.
void tst_clockservice::activePropertyIsReadOnly()
{
    const QMetaObject &mo = ClockService::staticMetaObject;
    const int idx = mo.indexOfProperty("active");
    QVERIFY(idx >= 0);
    QVERIFY2(!mo.property(idx).isWritable(), "ClockService.active must be read-only (MIT-INP-09(c))");

    // setActive() is not a meta-method.
    QCOMPARE(mo.indexOfMethod("setActive(bool)"), -1);
    QCOMPARE(mo.indexOfSlot("setActive(bool)"), -1);
}

// The minute tick stops while the app is inactive and ticks immediately on
// resume.
void tst_clockservice::applicationStateDrivesTheTick()
{
    ClockService clock;
    QCOMPARE(clock.active(), true);

    QSignalSpy activeSpy(&clock, SIGNAL(activeChanged()));
    TST_VERIFY_SPY(activeSpy);
    QSignalSpy tickSpy(&clock, SIGNAL(nowUtcChanged()));
    TST_VERIFY_SPY(tickSpy);

    QVERIFY(QMetaObject::invokeMethod(&clock, "setApplicationActive", Qt::DirectConnection,
                                      Q_ARG(bool, false)));
    QCOMPARE(clock.active(), false);
    QCOMPARE(activeSpy.count(), 1);
    QCOMPARE(tickSpy.count(), 0);      // stopping emits nothing

    QVERIFY(QMetaObject::invokeMethod(&clock, "setApplicationActive", Qt::DirectConnection,
                                      Q_ARG(bool, true)));
    QCOMPARE(clock.active(), true);
    QCOMPARE(activeSpy.count(), 2);
    QCOMPARE(tickSpy.count(), 1);      // resume ticks immediately

    // Idempotent: the same state twice is not a second decision.
    QVERIFY(QMetaObject::invokeMethod(&clock, "setApplicationActive", Qt::DirectConnection,
                                      Q_ARG(bool, true)));
    QCOMPARE(activeSpy.count(), 2);
    QCOMPARE(tickSpy.count(), 1);

    // nowUtc is computed fresh, never cached, so a paused clock is not stale.
    QVERIFY(QMetaObject::invokeMethod(&clock, "setApplicationActive", Qt::DirectConnection,
                                      Q_ARG(bool, false)));
    const qint64 now = QDateTime::currentMSecsSinceEpoch() / 1000;
    QVERIFY(qAbs(clock.nowUtc() - now) <= 1);
}

QTEST_MAIN(tst_clockservice)
#include "tst_clockservice.moc"
