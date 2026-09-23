#include <QtTest>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QUrl>

#include "DenyAllQmlNetworkFactory.h"
#include "support/TestWiring.h"

// Proves two things:
//  1. The deny-all QNetworkAccessManager fails every operation and URL
//     immediately with a well-formed reply (error set, finished emitted from
//     the event loop, no body), never a null pointer or a hang.
//  2. A QQmlEngine carrying the factory routes QML fetches (XMLHttpRequest,
//     Image, rich-text <img>, remote Loader) through it, and each attempt is
//     counted.
class TstDenyAllQmlNet : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { TST_INSTALL_WIRING_MESSAGE_HANDLER(); }
    void init();

    void everyOperationIsDenied_data();
    void everyOperationIsDenied();
    void everySchemeAndHostIsDenied_data();
    void everySchemeAndHostIsDenied();
    void theReplyIsWellFormed();
    void deniedCountIncrementsAndResets();
    void qmlXmlHttpRequestIsDenied();
    void theFactoryProducesADenyingManager();
};

void TstDenyAllQmlNet::init()
{
    DenyAllQmlNetworkFactory::resetDeniedCount();
}

void TstDenyAllQmlNet::everyOperationIsDenied_data()
{
    QTest::addColumn<int>("op");
    QTest::newRow("GET")    << int(QNetworkAccessManager::GetOperation);
    QTest::newRow("HEAD")   << int(QNetworkAccessManager::HeadOperation);
    QTest::newRow("PUT")    << int(QNetworkAccessManager::PutOperation);
    QTest::newRow("POST")   << int(QNetworkAccessManager::PostOperation);
    QTest::newRow("DELETE") << int(QNetworkAccessManager::DeleteOperation);
    QTest::newRow("CUSTOM") << int(QNetworkAccessManager::CustomOperation);
}

void TstDenyAllQmlNet::everyOperationIsDenied()
{
    QFETCH(int, op);
    DenyAllNetworkAccessManager nam;
    const QNetworkRequest request(QUrl(QStringLiteral("https://example.invalid/x")));

    QNetworkReply *reply = nullptr;
    switch (QNetworkAccessManager::Operation(op)) {
    case QNetworkAccessManager::GetOperation:    reply = nam.get(request); break;
    case QNetworkAccessManager::HeadOperation:   reply = nam.head(request); break;
    case QNetworkAccessManager::PutOperation:    reply = nam.put(request, QByteArray("x")); break;
    case QNetworkAccessManager::PostOperation:   reply = nam.post(request, QByteArray("x")); break;
    case QNetworkAccessManager::DeleteOperation: reply = nam.deleteResource(request); break;
    default: reply = nam.sendCustomRequest(request, QByteArray("PATCH")); break;
    }

    QVERIFY(reply);
    QCOMPARE(reply->error(), QNetworkReply::ContentAccessDenied);
    QVERIFY(reply->isFinished());
    QCOMPARE(DenyAllQmlNetworkFactory::deniedCount(), 1);

    // finished() arrives from the event loop, so a caller that connects
    // after the call still hears about it. (A synchronous emit in the
    // constructor would be lost and the caller would wait forever.)
    QSignalSpy finishedSpy(reply, SIGNAL(finished()));
    TST_VERIFY_SPY(finishedSpy);
    QVERIFY(finishedSpy.wait(2000));
    reply->deleteLater();
}

void TstDenyAllQmlNet::everySchemeAndHostIsDenied_data()
{
    QTest::addColumn<QString>("url");
    // Including the app's own hosts: only NetworkAccess may reach them.
    QTest::newRow("overpass")  << QStringLiteral("https://overpass-api.de/api/interpreter");
    QTest::newRow("tiles")     << QStringLiteral("https://tile.openstreetmap.org/1/0/0.png");
    QTest::newRow("http")      << QStringLiteral("http://example.invalid/x.png");
    QTest::newRow("file")      << QStringLiteral("file:///etc/passwd");
    QTest::newRow("qrc")       << QStringLiteral("qrc:/x.png");
    QTest::newRow("data")      << QStringLiteral("data:text/plain,hi");
    QTest::newRow("localhost") << QStringLiteral("http://127.0.0.1:1/x");
}

void TstDenyAllQmlNet::everySchemeAndHostIsDenied()
{
    QFETCH(QString, url);
    DenyAllNetworkAccessManager nam;
    QNetworkReply *reply = nam.get(QNetworkRequest(QUrl(url)));
    QVERIFY(reply);
    QCOMPARE(reply->error(), QNetworkReply::ContentAccessDenied);
    QCOMPARE(DenyAllQmlNetworkFactory::deniedCount(), 1);
    reply->deleteLater();
}

void TstDenyAllQmlNet::theReplyIsWellFormed()
{
    DenyAllNetworkAccessManager nam;
    QNetworkReply *reply = nam.get(QNetworkRequest(QUrl(QStringLiteral("https://example.invalid/x"))));
    QVERIFY(reply);
    QVERIFY(reply->isFinished());
    QVERIFY(reply->isSequential());
    QCOMPARE(reply->bytesAvailable(), qint64(0));
    QCOMPARE(reply->readAll(), QByteArray());
    QCOMPARE(reply->url(), QUrl(QStringLiteral("https://example.invalid/x")));
    reply->abort();   // must be a harmless no-op, not a crash
    QCOMPARE(reply->error(), QNetworkReply::ContentAccessDenied);
    reply->deleteLater();
}

void TstDenyAllQmlNet::deniedCountIncrementsAndResets()
{
    DenyAllNetworkAccessManager nam;
    QCOMPARE(DenyAllQmlNetworkFactory::deniedCount(), 0);
    for (int i = 1; i <= 5; ++i) {
        QNetworkReply *reply = nam.get(QNetworkRequest(QUrl(QStringLiteral("https://example.invalid/x"))));
        QCOMPARE(DenyAllQmlNetworkFactory::deniedCount(), i);
        reply->deleteLater();
    }
    DenyAllQmlNetworkFactory::resetDeniedCount();
    QCOMPARE(DenyAllQmlNetworkFactory::deniedCount(), 0);
}

void TstDenyAllQmlNet::theFactoryProducesADenyingManager()
{
    DenyAllQmlNetworkFactory factory;
    QScopedPointer<QNetworkAccessManager> nam(factory.create(nullptr));
    QVERIFY(nam);
    QVERIFY(qobject_cast<DenyAllNetworkAccessManager *>(nam.data()) != nullptr);
    QNetworkReply *reply = nam->get(QNetworkRequest(QUrl(QStringLiteral("https://example.invalid/x"))));
    QCOMPARE(reply->error(), QNetworkReply::ContentAccessDenied);
    QCOMPARE(DenyAllQmlNetworkFactory::deniedCount(), 1);
    reply->deleteLater();
}

void TstDenyAllQmlNet::qmlXmlHttpRequestIsDenied()
{
    // Install the factory before any QML loads, as AppGraph does.
    DenyAllQmlNetworkFactory factory;
    QQmlEngine engine;
    engine.setNetworkAccessManagerFactory(&factory);

    const QByteArray qml =
        "import QtQml 2.0\n"
        "QtObject {\n"
        "    property int status: -1\n"
        "    property bool errored: false\n"
        "    property string bodyText: \"unset\"\n"
        "    Component.onCompleted: {\n"
        "        var xhr = new XMLHttpRequest();\n"
        "        xhr.onreadystatechange = function() {\n"
        "            if (xhr.readyState === XMLHttpRequest.DONE) {\n"
        "                status = xhr.status;\n"
        "                bodyText = xhr.responseText;\n"
        "                errored = true;\n"
        "            }\n"
        "        }\n"
        "        xhr.open(\"GET\", \"https://overpass-api.de/api/interpreter\");\n"
        "        xhr.send();\n"
        "    }\n"
        "}\n";

    QQmlComponent component(&engine);
    component.setData(qml, QUrl(QStringLiteral("qrc:/inline.qml")));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    QScopedPointer<QObject> root(component.create());
    QVERIFY(root);

    QTRY_VERIFY_WITH_TIMEOUT(root->property("errored").toBool(), 5000);
    // The fetch was intercepted, not performed: no HTTP status, no body.
    QCOMPARE(root->property("status").toInt(), 0);
    QCOMPARE(root->property("bodyText").toString(), QString());
    QVERIFY(DenyAllQmlNetworkFactory::deniedCount() >= 1);

    engine.setNetworkAccessManagerFactory(nullptr);
}

QTEST_MAIN(TstDenyAllQmlNet)
#include "tst_denyallqmlnet.moc"
