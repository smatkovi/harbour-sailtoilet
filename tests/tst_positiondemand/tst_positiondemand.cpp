// PositionDemand is the only demand holder, and its acquire/release stay
// strictly balanced across completion, every `active` change and destruction.
//
// A stub PositionService is registered as the harbour.sailtoilet 1.0
// singleton and counts calls. The real component is loaded from disk and
// driven through `active`, as pages do. A message handler proves the `who`
// string is never logged.

#include <QtTest>
#include <QFile>
#include <QJSEngine>
#include <QPointer>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QUrl>
#include "support/BakedPaths.h"   // guards the baked QML path
#include "support/TestWiring.h"

class StubPositionService : public QObject
{
    Q_OBJECT
public:
    explicit StubPositionService(QObject *parent = nullptr) : QObject(parent) {}

    // Models only acquire(who)/release(who), the real service's whole callable
    // surface. Its properties, enum and signals are not modelled: PositionDemand
    // reaches the service through these two calls only.
    Q_INVOKABLE void acquire(const QString &who) {
        ++s_acquires;
        ++s_held;
        if (s_held > s_maxHeld) s_maxHeld = s_held;
        s_whos << who;
    }
    Q_INVOKABLE void release(const QString &who) {
        ++s_releases;
        --s_held;
        if (s_held < s_minHeld) s_minHeld = s_held;
        s_whos << who;
    }

    static void reset() {
        s_acquires = s_releases = s_held = s_maxHeld = s_minHeld = 0;
        s_whos.clear();
    }

    static int s_acquires;
    static int s_releases;
    static int s_held;        // acquires - releases, live
    static int s_maxHeld;
    static int s_minHeld;     // must never go below 0
    static QStringList s_whos;
};

int StubPositionService::s_acquires = 0;
int StubPositionService::s_releases = 0;
int StubPositionService::s_held = 0;
int StubPositionService::s_maxHeld = 0;
int StubPositionService::s_minHeld = 0;
QStringList StubPositionService::s_whos;

static QObject *stubProvider(QQmlEngine *, QJSEngine *)
{
    return new StubPositionService;
}

namespace {

const char *const kWho = "who-sentinel-8f3a";   // distinctive, so a log leak is unmistakable

QStringList g_messages;
QtMessageHandler g_previous = nullptr;

void captureHandler(QtMsgType type, const QMessageLogContext &ctx, const QString &msg)
{
    g_messages << msg;
    if (g_previous) g_previous(type, ctx, msg);
}

QString componentPath()
{
    return QStringLiteral(SAILTOILET_QML_DIR) + QStringLiteral("/components/PositionDemand.qml");
}

} // namespace

class tst_positiondemand : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();

    void componentImportsNoSilica();
    void completionWithActiveTrueAcquiresOnce();
    void completionWithActiveFalseAcquiresNothing();
    void toggleIsStrictlyBalanced();
    void destructionWhileHeldReleasesOnce();
    void destructionWhileNotHeldReleasesNothing();
    void rapidDoubleTrueAcquiresOnce();
    void whoIsPassedThroughAndNeverLogged();
    void rendersNothing();

private:
    // Instantiates the real component with `who`/`active` set before
    // Component.onCompleted runs — exactly what a page's declaration does.
    QObject *create(bool active, QString *errors);

    QQmlEngine *m_engine;
};

void tst_positiondemand::initTestCase()
{
    TST_INSTALL_WIRING_MESSAGE_HANDLER();
    // The shipped component is read from a qmake-baked directory; assert it
    // belongs to the tree this binary lives in (tests/support/BakedPaths.h).
    TST_VERIFY_BAKED_DIR(SAILTOILET_QML_DIR, "qml");
    qmlRegisterSingletonType<StubPositionService>("harbour.sailtoilet", 1, 0, "PositionService", stubProvider);
    m_engine = new QQmlEngine(this);
    QVERIFY2(QFile::exists(componentPath()), qPrintable(componentPath()));
}

void tst_positiondemand::init()
{
    StubPositionService::reset();
}

QObject *tst_positiondemand::create(bool active, QString *errors)
{
    QQmlComponent component(m_engine, QUrl::fromLocalFile(componentPath()));
    if (component.isError()) {
        if (errors) *errors = component.errorString();
        return nullptr;
    }
    QObject *obj = component.beginCreate(m_engine->rootContext());
    if (!obj) {
        if (errors) *errors = component.errorString();
        return nullptr;
    }
    obj->setProperty("who", QString::fromLatin1(kWho));
    obj->setProperty("active", active);
    component.completeCreate();                       // -> Component.onCompleted
    if (component.isError() && errors) *errors = component.errorString();
    return obj;
}

// PositionDemand imports no Silica, which is what makes it host-testable.
void tst_positiondemand::componentImportsNoSilica()
{
    QFile f(componentPath());
    QVERIFY(f.open(QIODevice::ReadOnly | QIODevice::Text));
    const QStringList lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
    QStringList imports;
    for (int i = 0; i < lines.size(); ++i) {
        const QString t = lines.at(i).trimmed();
        if (t.startsWith(QLatin1String("import "))) imports << t;
    }
    QCOMPARE(imports, QStringList() << QStringLiteral("import QtQuick 2.0")
                                    << QStringLiteral("import harbour.sailtoilet 1.0"));
    // And no console.* calls.
    for (int i = 0; i < lines.size(); ++i) {
        QVERIFY2(!lines.at(i).contains(QLatin1String("console.")), qPrintable(lines.at(i)));
    }
}

void tst_positiondemand::completionWithActiveTrueAcquiresOnce()
{
    QString errors;
    QScopedPointer<QObject> obj(create(true, &errors));
    QVERIFY2(!obj.isNull(), qPrintable(errors));
    QCOMPARE(StubPositionService::s_acquires, 1);
    QCOMPARE(StubPositionService::s_releases, 0);
    QCOMPARE(obj->property("_held").toBool(), true);
    // Settling the loop changes nothing: the binding is not re-fired.
    QTest::qWait(20);
    QCOMPARE(StubPositionService::s_acquires, 1);
}

void tst_positiondemand::completionWithActiveFalseAcquiresNothing()
{
    QString errors;
    QScopedPointer<QObject> obj(create(false, &errors));
    QVERIFY2(!obj.isNull(), qPrintable(errors));
    QCOMPARE(StubPositionService::s_acquires, 0);
    QCOMPARE(StubPositionService::s_releases, 0);
    QCOMPARE(obj->property("_held").toBool(), false);
}

void tst_positiondemand::toggleIsStrictlyBalanced()
{
    QString errors;
    QScopedPointer<QObject> obj(create(true, &errors));
    QVERIFY2(!obj.isNull(), qPrintable(errors));
    QCOMPARE(StubPositionService::s_acquires, 1);

    obj->setProperty("active", false);                // page deactivates
    QCOMPARE(StubPositionService::s_acquires, 1);
    QCOMPARE(StubPositionService::s_releases, 1);
    QCOMPARE(obj->property("_held").toBool(), false);

    obj->setProperty("active", true);                 // page comes back
    QCOMPARE(StubPositionService::s_acquires, 2);
    QCOMPARE(StubPositionService::s_releases, 1);
    QCOMPARE(obj->property("_held").toBool(), true);

    // A longer sequence stays balanced and never dips below zero.
    for (int i = 0; i < 10; ++i) {
        obj->setProperty("active", false);
        obj->setProperty("active", true);
    }
    QCOMPARE(StubPositionService::s_acquires, 12);
    QCOMPARE(StubPositionService::s_releases, 11);
    QCOMPARE(StubPositionService::s_held, 1);
    QCOMPARE(StubPositionService::s_maxHeld, 1);      // never two at once from one component
    QVERIFY(StubPositionService::s_minHeld >= 0);     // never negative
}

void tst_positiondemand::destructionWhileHeldReleasesOnce()
{
    QString errors;
    QObject *obj = create(true, &errors);
    QVERIFY2(obj, qPrintable(errors));
    QCOMPARE(StubPositionService::s_acquires, 1);
    delete obj;                                       // page popped
    QCOMPARE(StubPositionService::s_releases, 1);
    QCOMPARE(StubPositionService::s_held, 0);
    QVERIFY(StubPositionService::s_minHeld >= 0);
}

void tst_positiondemand::destructionWhileNotHeldReleasesNothing()
{
    QString errors;
    QObject *obj = create(true, &errors);
    QVERIFY2(obj, qPrintable(errors));
    obj->setProperty("active", false);                // released already
    QCOMPARE(StubPositionService::s_releases, 1);
    delete obj;
    QCOMPARE(StubPositionService::s_releases, 1);     // not a second time
    QCOMPARE(StubPositionService::s_held, 0);

    QObject *never = create(false, &errors);
    QVERIFY2(never, qPrintable(errors));
    delete never;
    QCOMPARE(StubPositionService::s_acquires, 1);
    QCOMPARE(StubPositionService::s_releases, 1);
}

// The `_held` guard: the same value set twice (a status flapping
// Activating -> Active) is one acquire.
void tst_positiondemand::rapidDoubleTrueAcquiresOnce()
{
    QString errors;
    QScopedPointer<QObject> obj(create(true, &errors));
    QVERIFY2(!obj.isNull(), qPrintable(errors));
    obj->setProperty("active", true);
    obj->setProperty("active", true);
    QCOMPARE(StubPositionService::s_acquires, 1);
    // Even forcing the sync function directly cannot double-acquire.
    QVERIFY(QMetaObject::invokeMethod(obj.data(), "_sync"));
    QVERIFY(QMetaObject::invokeMethod(obj.data(), "_sync"));
    QCOMPARE(StubPositionService::s_acquires, 1);
    QCOMPARE(StubPositionService::s_releases, 0);
    // And the same for false.
    obj->setProperty("active", false);
    obj->setProperty("active", false);
    QVERIFY(QMetaObject::invokeMethod(obj.data(), "_sync"));
    QCOMPARE(StubPositionService::s_releases, 1);
    QCOMPARE(StubPositionService::s_maxHeld, 1);
    QVERIFY(StubPositionService::s_minHeld >= 0);
}

void tst_positiondemand::whoIsPassedThroughAndNeverLogged()
{
    g_messages.clear();
    g_previous = qInstallMessageHandler(captureHandler);
    {
        QString errors;
        QObject *obj = create(true, &errors);
        QVERIFY2(obj, qPrintable(errors));
        obj->setProperty("active", false);
        obj->setProperty("active", true);
        delete obj;
    }
    qInstallMessageHandler(g_previous);
    g_previous = nullptr;

    // Passed through verbatim on every call...
    QCOMPARE(StubPositionService::s_whos.size(), 4);
    for (int i = 0; i < StubPositionService::s_whos.size(); ++i) {
        QCOMPARE(StubPositionService::s_whos.at(i), QString::fromLatin1(kWho));
    }
    // ...and never logged by the component.
    for (int i = 0; i < g_messages.size(); ++i) {
        QVERIFY2(!g_messages.at(i).contains(QLatin1String(kWho)), qPrintable(g_messages.at(i)));
    }
}

void tst_positiondemand::rendersNothing()
{
    QString errors;
    QScopedPointer<QObject> obj(create(true, &errors));
    QVERIFY2(!obj.isNull(), qPrintable(errors));
    QQuickItem *item = qobject_cast<QQuickItem *>(obj.data());
    QVERIFY2(item, "PositionDemand must be an Item so it can sit inside any Page");
    QCOMPARE(item->width(), 0.0);
    QCOMPARE(item->height(), 0.0);
    QVERIFY(!item->isVisible());
    QCOMPARE(item->childItems().size(), 0);
}

QTEST_MAIN(tst_positiondemand)
#include "tst_positiondemand.moc"
