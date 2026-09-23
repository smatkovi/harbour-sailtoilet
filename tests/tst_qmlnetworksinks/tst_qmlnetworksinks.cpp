// Proves, against the real QML engine, that every QML construct that can
// reach the network (Image, BorderImage, AnimatedImage, rich/styled-text
// <img>, remote Loader) is routed through the engine's deny-all factory, so
// installing the factory is sufficient. tst_denyallqmlnet tests the factory
// in isolation; this suite tests the integration.
//
// No test may contact a real host: every URL is 127.0.0.1:1 or .invalid, and
// the factory refuses before the transport is touched.

#include <QtTest>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QUrl>

#include "DenyAllQmlNetworkFactory.h"
#include "support/TestWiring.h"

namespace {

// Shaped like a tracking beacon someone could put into an OSM tag value.
const char *const kBeacon = "https://127.0.0.1:1/beacon.png";

} // namespace

class tst_qmlnetworksinks : public QObject
{
    Q_OBJECT

private:
    // Builds `qml` in an engine carrying the factory, as AppGraph does.
    // Returns null on a QML error (reported in *errors).
    QObject *instantiate(QQmlEngine *engine, const QByteArray &qml, QString *errors)
    {
        QQmlComponent component(engine);
        component.setData(qml, QUrl(QStringLiteral("qrc:/tst_qmlnetworksinks.qml")));
        QObject *obj = component.create();
        if (!component.errors().isEmpty() && errors) {
            *errors = component.errorString();
        }
        return obj;
    }

    // Spins the event loop until the denied counter reaches `atLeast` or `ms`
    // elapses. The deny reply emits from a zero-timer, so a bare
    // processEvents() is not enough.
    bool waitForDenials(int atLeast, int ms = 3000)
    {
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < ms) {
            if (DenyAllQmlNetworkFactory::deniedCount() >= atLeast) {
                return true;
            }
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            QTest::qWait(10);
        }
        return DenyAllQmlNetworkFactory::deniedCount() >= atLeast;
    }

private slots:
    void initTestCase() { TST_INSTALL_WIRING_MESSAGE_HANDLER(); }
    void init();

    void engineWithoutTheFactoryIsTheControl();
    void imageSourceIsDenied();
    void borderImageSourceIsDenied();
    void animatedImageSourceIsDenied();
    void richTextImgTagIsDenied();
    void styledTextImgTagIsDenied();
    void remoteLoaderSourceIsDenied();
    void plainTextImgTagFetchesNothingAtAll();
    void themeStyleImageProviderIsNotRoutedThroughTheFactory();
};

void tst_qmlnetworksinks::init()
{
    DenyAllQmlNetworkFactory::resetDeniedCount();
}

// Control case: with no factory the denial counter stays at zero even
// though the Image tries to load, so the counter tracks the factory.
void tst_qmlnetworksinks::engineWithoutTheFactoryIsTheControl()
{
    QQmlEngine engine;   // deliberately bare
    QString errors;
    QScopedPointer<QObject> obj(instantiate(&engine,
        QByteArray("import QtQuick 2.0\nImage { source: \"") + kBeacon + "\" }", &errors));
    QVERIFY2(!obj.isNull(), qPrintable(errors));

    QTest::qWait(300);
    QCOMPARE(DenyAllQmlNetworkFactory::deniedCount(), 0);
}

// Image { source: <remote> } is denied.
void tst_qmlnetworksinks::imageSourceIsDenied()
{
    // The engine does not own its factory; declare the factory first so it
    // outlives the engine.
    DenyAllQmlNetworkFactory factory;
    QQmlEngine engine;
    engine.setNetworkAccessManagerFactory(&factory);

    QString errors;
    QScopedPointer<QObject> obj(instantiate(&engine,
        QByteArray("import QtQuick 2.0\nImage { source: \"") + kBeacon + "\" }", &errors));
    QVERIFY2(!obj.isNull(), qPrintable(errors));

    QVERIFY2(waitForDenials(1),
             "MIT-NET-04: a QML Image with a remote source was not routed through the "
             "deny-all factory");

    // A denied fetch must leave the image in Error, never Ready.
    QQuickItem *item = qobject_cast<QQuickItem *>(obj.data());
    QVERIFY(item);
    QTRY_VERIFY(item->property("status").toInt() != 0 /* Null */);
    QTRY_COMPARE(item->property("status").toInt(), 3 /* Image.Error */);
}

void tst_qmlnetworksinks::borderImageSourceIsDenied()
{
    DenyAllQmlNetworkFactory factory;
    QQmlEngine engine;
    engine.setNetworkAccessManagerFactory(&factory);

    QString errors;
    QScopedPointer<QObject> obj(instantiate(&engine,
        QByteArray("import QtQuick 2.0\nBorderImage { source: \"") + kBeacon + "\" }", &errors));
    QVERIFY2(!obj.isNull(), qPrintable(errors));
    QVERIFY2(waitForDenials(1), "MIT-NET-04: BorderImage bypassed the deny-all factory");
}

void tst_qmlnetworksinks::animatedImageSourceIsDenied()
{
    DenyAllQmlNetworkFactory factory;
    QQmlEngine engine;
    engine.setNetworkAccessManagerFactory(&factory);

    QString errors;
    QScopedPointer<QObject> obj(instantiate(&engine,
        QByteArray("import QtQuick 2.0\nAnimatedImage { source: \"")
        + kBeacon + "\" }", &errors));
    if (obj.isNull()) {
        // AnimatedImage lives in QtQuick on this baseline, but if a host Qt
        // ever splits it out, say so rather than passing vacuously.
        QSKIP("AnimatedImage is not available in this Qt build");
    }
    QVERIFY2(waitForDenials(1), "MIT-NET-04: AnimatedImage bypassed the deny-all factory");
}

// What a Label without `textFormat: Text.PlainText` would do with an OSM
// `description` containing an <img>: without the factory the engine would
// fetch that URL from the user's IP, bypassing NetworkAccess.
void tst_qmlnetworksinks::richTextImgTagIsDenied()
{
    DenyAllQmlNetworkFactory factory;
    QQmlEngine engine;
    engine.setNetworkAccessManagerFactory(&factory);

    QString errors;
    QScopedPointer<QObject> obj(instantiate(&engine,
        QByteArray("import QtQuick 2.0\n"
                   "Text {\n"
                   "    textFormat: Text.RichText\n"
                   "    text: '<b>toilet</b><img src=\"") + kBeacon + "\">'\n"
                   "}", &errors));
    QVERIFY2(!obj.isNull(), qPrintable(errors));

    QVERIFY2(waitForDenials(1),
             "MIT-NET-04/T-N03: a rich-text <img> reached the network -- the deny-all "
             "factory is the last line of defence behind MIT-QML-01 and it did not fire");
}

// Text.StyledText also honours <img>, and is the format people reach for
// when they only wanted bold.
void tst_qmlnetworksinks::styledTextImgTagIsDenied()
{
    DenyAllQmlNetworkFactory factory;
    QQmlEngine engine;
    engine.setNetworkAccessManagerFactory(&factory);

    QString errors;
    QScopedPointer<QObject> obj(instantiate(&engine,
        QByteArray("import QtQuick 2.0\n"
                   "Text {\n"
                   "    textFormat: Text.StyledText\n"
                   "    text: '<img src=\"") + kBeacon + "\">'\n"
                   "}", &errors));
    QVERIFY2(!obj.isNull(), qPrintable(errors));
    QVERIFY2(waitForDenials(1), "MIT-NET-04: a StyledText <img> bypassed the deny-all factory");
}

// A remote Loader would execute attacker-supplied QML. The app has no Loader
// (the QML baseline gate enforces that); this proves the engine-level
// backstop.
void tst_qmlnetworksinks::remoteLoaderSourceIsDenied()
{
    DenyAllQmlNetworkFactory factory;
    QQmlEngine engine;
    engine.setNetworkAccessManagerFactory(&factory);

    QString errors;
    QScopedPointer<QObject> obj(instantiate(&engine,
        QByteArray("import QtQuick 2.0\n"
                   "Loader { source: \"https://127.0.0.1:1/Evil.qml\" }"), &errors));
    QVERIFY2(!obj.isNull(), qPrintable(errors));

    QVERIFY2(waitForDenials(1), "MIT-NET-04: a remote Loader source bypassed the deny-all factory");
    QCOMPARE(obj->property("item").value<QObject *>(), static_cast<QObject *>(nullptr));
    QCOMPARE(obj->property("status").toInt(), 3 /* Loader.Error */);
}

// Positive control for the PlainText rule every record-bound Label follows:
// the same payload produces no request at all.
void tst_qmlnetworksinks::plainTextImgTagFetchesNothingAtAll()
{
    DenyAllQmlNetworkFactory factory;
    QQmlEngine engine;
    engine.setNetworkAccessManagerFactory(&factory);

    QString errors;
    QScopedPointer<QObject> obj(instantiate(&engine,
        QByteArray("import QtQuick 2.0\n"
                   "Text {\n"
                   "    textFormat: Text.PlainText\n"
                   "    text: '<b>toilet</b><img src=\"") + kBeacon + "\">'\n"
                   "}", &errors));
    QVERIFY2(!obj.isNull(), qPrintable(errors));

    QTest::qWait(500);
    QCOMPARE(DenyAllQmlNetworkFactory::deniedCount(), 0);

    // ...and the markup is shown verbatim rather than rendered.
    QVERIFY(obj->property("text").toString().contains(QStringLiteral("<b>toilet</b>")));
}

// Map tiles reach QML through the "sailtoilet-tiles" image provider, which
// never uses a QNetworkAccessManager. The factory must not intercept
// image:// URLs or the map would go blank.
void tst_qmlnetworksinks::themeStyleImageProviderIsNotRoutedThroughTheFactory()
{
    DenyAllQmlNetworkFactory factory;
    QQmlEngine engine;
    engine.setNetworkAccessManagerFactory(&factory);

    QString errors;
    QScopedPointer<QObject> obj(instantiate(&engine,
        QByteArray("import QtQuick 2.0\n"
                   "Image { source: \"image://sailtoilet-tiles/14/8800/5370\" }"), &errors));
    QVERIFY2(!obj.isNull(), qPrintable(errors));

    QTest::qWait(300);
    // No provider is registered in this suite, so the load fails -- but it
    // must fail as a missing provider, never as a denied network request.
    QCOMPARE(DenyAllQmlNetworkFactory::deniedCount(), 0);
}

QTEST_MAIN(tst_qmlnetworksinks)
#include "tst_qmlnetworksinks.moc"
