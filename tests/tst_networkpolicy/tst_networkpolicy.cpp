#include <QtTest>
#include <QDir>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QLocale>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTranslator>
#include <QUrl>
#include <QVector>

#include "Endpoints.h"
#include "NetworkAccess.h"
#include "NetworkPolicy.h"
#include "support/TestWiring.h"

// The app's outbound admission rules.
//
// NetworkPolicy is pure and takes its clock as an argument, so every rule,
// including the 60-per-hour circuit breaker, runs on a simulated millisecond
// timeline. Nothing sleeps and nothing resolves a hostname.
//
// The NetworkAccess tests need real QNetworkReply objects, so an
// application-wide HTTP proxy at the closed port 127.0.0.1:1 is installed:
// hosts are never resolved and nothing leaves the machine, while the request
// NetworkAccess built stays inspectable through QNetworkReply::request().
namespace {

// Stands in for any in-app language choice (US-21): every lookup, in every
// context, translates to "xx". isEmpty() is false so installTranslator()
// accepts it.
class EverythingTranslator : public QTranslator
{
public:
    explicit EverythingTranslator(QObject *parent = nullptr) : QTranslator(parent) {}
    QString translate(const char *, const char *, const char * = nullptr, int = -1) const override
    {
        return QStringLiteral("xx");
    }
    bool isEmpty() const override { return false; }
};

} // namespace

class TstNetworkPolicy : public QObject
{
    Q_OBJECT

public:
    TstNetworkPolicy() : m_translator(nullptr), m_localeChanged(false) {}

private slots:
    void initTestCase();
    void cleanup();

    // --- scheme, host and URL shape -----------------------------------
    void nonHttpsSchemesAreRefused_data();
    void nonHttpsSchemesAreRefused();
    void hostMustMatchExactly_data();
    void hostMustMatchExactly();
    void userInfoIsRefused();
    void nonDefaultPortIsRefused();
    void fragmentIsRefused();
    void idnConfusablesAreRefused();
    void channelAndHostMustAgree();
    void allowlistIsExactlyTwoHosts();

    // --- caps and gate --------------------------------------------------
    void perChannelAndTotalCapsHold();
    void foregroundGateBlocksEverything();

    // --- circuit breaker ----------------------------------------------
    void circuitBreakerRefusesThe61stRequestWithinTheHour();
    void circuitBreakerAdmitsThe61stRequestAfterTheWindow();
    void circuitBreakerCountdownIsExposed();
    void circuitBreakerDoesNotAffectTiles();
    void circuitBreakerUsesTheInjectedClock();

    // --- NetworkAccess: User-Agent and cache attributes ---------------
    void userAgentIsExactlyTheConstructorString();
    void acceptLanguageIsFixed_data();
    void acceptLanguageIsFixed();
    void qtKeepsAnAppSetAcceptLanguage();
    void cacheAttributesArePerChannel();
    void declinedRequestsReturnNullAndAreNotCounted();
    void closingTheGateAbortsTilesAndLetsTheSearchFinish();

    // --- tile-cache clearing and by-name wiring -----------------------
    void clearTileCacheIsAnInvokableMetaMethod();
    void wiringPinsAreLoadBearing();

private:
    // Sends one plain-http GET through a raw, proxy-less QNAM to an
    // in-process server on 127.0.0.1 and returns the Accept-Language value
    // as it arrived on the wire (empty if absent). Fails the test on timeout.
    void sendAndCaptureAcceptLanguage(bool setHeader, QByteArray *value, int *lineCount);
    static int acceptLanguageCount(const QNetworkRequest &request);

    EverythingTranslator *m_translator;
    QLocale m_savedLocale;
    bool m_localeChanged;

    static QUrl overpassUrl() { return QUrl(QString::fromLatin1(Endpoints::kOverpassUrl)); }
    static QUrl tileUrl() { return QUrl(QStringLiteral("https://tile.openstreetmap.org/14/8800/5373.png")); }
    static NetworkPolicy openPolicy()
    {
        NetworkPolicy p;
        p.setNetworkAllowed(true);
        return p;
    }
};

void TstNetworkPolicy::initTestCase()
{
    TST_INSTALL_WIRING_MESSAGE_HANDLER();
    // Nothing in this test may reach the internet. With an HTTP proxy the
    // target host is resolved by the proxy, not by us, so pointing at a
    // closed local port means the allowlisted names are never looked up.
    QNetworkProxy::setApplicationProxy(
        QNetworkProxy(QNetworkProxy::HttpProxy, QStringLiteral("127.0.0.1"), 1));
}

void TstNetworkPolicy::cleanup()
{
    // Runs after every test function, failed ones included.
    if (m_translator) {
        QCoreApplication::removeTranslator(m_translator);
        delete m_translator;
        m_translator = nullptr;
    }
    if (m_localeChanged) {
        QLocale::setDefault(m_savedLocale);
        m_localeChanged = false;
    }
}

// ---------------------------------------------- scheme, host and URL shape --

void TstNetworkPolicy::nonHttpsSchemesAreRefused_data()
{
    QTest::addColumn<QString>("url");
    QTest::newRow("http")   << QStringLiteral("http://overpass-api.de/api/interpreter");
    QTest::newRow("HTTP")   << QStringLiteral("HTTP://overpass-api.de/api/interpreter");
    QTest::newRow("ftp")    << QStringLiteral("ftp://overpass-api.de/api/interpreter");
    QTest::newRow("file")   << QStringLiteral("file:///etc/passwd");
    QTest::newRow("data")   << QStringLiteral("data:text/plain,hello");
    QTest::newRow("no scheme") << QStringLiteral("//overpass-api.de/api/interpreter");
    QTest::newRow("relative")  << QStringLiteral("/api/interpreter");
}

void TstNetworkPolicy::nonHttpsSchemesAreRefused()
{
    QFETCH(QString, url);
    NetworkPolicy p = openPolicy();
    QCOMPARE(p.admit(QUrl(url), NetworkPolicy::OverpassChannel, 0), NetworkPolicy::BadScheme);
}

void TstNetworkPolicy::hostMustMatchExactly_data()
{
    QTest::addColumn<QString>("url");
    QTest::addColumn<int>("channel");

    // Suffix, prefix and label tricks against both hosts.
    QTest::newRow("suffix .evil.com")
        << QStringLiteral("https://overpass-api.de.evil.com/api/interpreter") << 0;
    QTest::newRow("prefix notoverpass")
        << QStringLiteral("https://notoverpass-api.de/api/interpreter") << 0;
    QTest::newRow("subdomain")
        << QStringLiteral("https://evil.overpass-api.de/api/interpreter") << 0;
    QTest::newRow("trailing dot")
        << QStringLiteral("https://overpass-api.de./api/interpreter") << 0;
    QTest::newRow("uppercase evil")
        << QStringLiteral("https://OVERPASS-API.DE.EVIL.COM/api/interpreter") << 0;
    QTest::newRow("tile suffix")
        << QStringLiteral("https://tile.openstreetmap.org.evil.com/1/0/0.png") << 1;
    QTest::newRow("tile sharded a.")
        << QStringLiteral("https://a.tile.openstreetmap.org/1/0/0.png") << 1;
    QTest::newRow("bare openstreetmap.org")
        << QStringLiteral("https://openstreetmap.org/1/0/0.png") << 1;
    QTest::newRow("ip literal")
        << QStringLiteral("https://192.0.2.1/api/interpreter") << 0;
    QTest::newRow("no host")
        << QStringLiteral("https:///api/interpreter") << 0;
}

void TstNetworkPolicy::hostMustMatchExactly()
{
    QFETCH(QString, url);
    QFETCH(int, channel);
    NetworkPolicy p = openPolicy();
    QCOMPARE(p.admit(QUrl(url), static_cast<NetworkPolicy::Channel>(channel), 0),
             NetworkPolicy::BadHost);

    // The uppercase form of the real host is still admitted: the match is
    // case-insensitive by way of QUrl's normalisation, not case-sensitive.
    QCOMPARE(p.admit(QUrl(QStringLiteral("https://OVERPASS-API.DE/api/interpreter")),
                     NetworkPolicy::OverpassChannel, 0),
             NetworkPolicy::Admitted);
}

void TstNetworkPolicy::userInfoIsRefused()
{
    NetworkPolicy p = openPolicy();
    // Classic: the host really is overpass-api.de, but the credential-looking
    // prefix is what a human (and some parsers) read as the destination.
    QCOMPARE(p.admit(QUrl(QStringLiteral("https://evil@overpass-api.de/api/interpreter")),
                     NetworkPolicy::OverpassChannel, 0),
             NetworkPolicy::BadHost);
    QCOMPARE(p.admit(QUrl(QStringLiteral("https://user:pass@overpass-api.de/api/interpreter")),
                     NetworkPolicy::OverpassChannel, 0),
             NetworkPolicy::BadHost);
    QCOMPARE(p.admit(QUrl(QStringLiteral("https://tile.openstreetmap.org@evil.com/1/0/0.png")),
                     NetworkPolicy::TileChannel, 0),
             NetworkPolicy::BadHost);
}

void TstNetworkPolicy::nonDefaultPortIsRefused()
{
    NetworkPolicy p = openPolicy();
    QCOMPARE(p.admit(QUrl(QStringLiteral("https://overpass-api.de:8443/api/interpreter")),
                     NetworkPolicy::OverpassChannel, 0),
             NetworkPolicy::BadHost);
    QCOMPARE(p.admit(QUrl(QStringLiteral("https://overpass-api.de:80/api/interpreter")),
                     NetworkPolicy::OverpassChannel, 0),
             NetworkPolicy::BadHost);
    // The explicit default port is fine.
    QCOMPARE(p.admit(QUrl(QStringLiteral("https://overpass-api.de:443/api/interpreter")),
                     NetworkPolicy::OverpassChannel, 0),
             NetworkPolicy::Admitted);
}

void TstNetworkPolicy::fragmentIsRefused()
{
    NetworkPolicy p = openPolicy();
    QCOMPARE(p.admit(QUrl(QStringLiteral("https://overpass-api.de/api/interpreter#x")),
                     NetworkPolicy::OverpassChannel, 0),
             NetworkPolicy::BadHost);
}

void TstNetworkPolicy::idnConfusablesAreRefused()
{
    NetworkPolicy p = openPolicy();
    // Cyrillic о (U+043E) in place of the leading ASCII o. It renders
    // identically in most fonts; in ACE form it is xn--..., which cannot
    // compare equal to the ASCII literal.
    QString confusable = QStringLiteral("https://");
    confusable += QChar(0x043E);
    confusable += QStringLiteral("verpass-api.de/api/interpreter");
    QCOMPARE(p.admit(QUrl(confusable), NetworkPolicy::OverpassChannel, 0),
             NetworkPolicy::BadHost);

    // The same thing pre-punycoded, in case a caller does the conversion.
    QCOMPARE(p.admit(QUrl(QStringLiteral("https://xn--verpass-api-2fg.de/api/interpreter")),
                     NetworkPolicy::OverpassChannel, 0),
             NetworkPolicy::BadHost);

    // Fullwidth full stop as a label separator (U+FF0E) — IDNA maps it to
    // '.', which would make the host a subdomain of evil.com.
    QString fullwidth = QStringLiteral("https://overpass-api");
    fullwidth += QChar(0xFF0E);
    fullwidth += QStringLiteral("de.evil.com/api/interpreter");
    QCOMPARE(p.admit(QUrl(fullwidth), NetworkPolicy::OverpassChannel, 0),
             NetworkPolicy::BadHost);
}

void TstNetworkPolicy::channelAndHostMustAgree()
{
    NetworkPolicy p = openPolicy();
    // A tile fetched on the Overpass channel would eat the single Overpass
    // slot; an Overpass query on the tile channel would get the disk cache
    // and two slots. Both are refused.
    QCOMPARE(p.admit(tileUrl(), NetworkPolicy::OverpassChannel, 0),
             NetworkPolicy::ChannelMismatch);
    QCOMPARE(p.admit(overpassUrl(), NetworkPolicy::TileChannel, 0),
             NetworkPolicy::ChannelMismatch);
    QCOMPARE(p.admit(overpassUrl(), NetworkPolicy::OverpassChannel, 0),
             NetworkPolicy::Admitted);
    QCOMPARE(p.admit(tileUrl(), NetworkPolicy::TileChannel, 0),
             NetworkPolicy::Admitted);
}

void TstNetworkPolicy::allowlistIsExactlyTwoHosts()
{
    QVERIFY(NetworkPolicy::isHostAllowed(QString::fromLatin1(Endpoints::kOverpassHostName)));
    QVERIFY(NetworkPolicy::isHostAllowed(QString::fromLatin1(Endpoints::kTileHostName)));
    // Every selectable Overpass instance, and only those.
    for (int i = 0; i < Endpoints::kOverpassCount; ++i) {
        QVERIFY(NetworkPolicy::isHostAllowed(QString::fromLatin1(Endpoints::kOverpassHostNames[i])));
        QCOMPARE(NetworkPolicy::channelForHost(QString::fromLatin1(Endpoints::kOverpassHostNames[i])),
                 NetworkPolicy::OverpassChannel);
    }
    QVERIFY(!NetworkPolicy::isHostAllowed(QStringLiteral("nominatim.openstreetmap.org")));
    QVERIFY(!NetworkPolicy::isHostAllowed(QStringLiteral("www.openstreetmap.org")));
    QVERIFY(!NetworkPolicy::isHostAllowed(QString()));
    QCOMPARE(NetworkPolicy::channelForHost(QString::fromLatin1(Endpoints::kOverpassHostName)),
             NetworkPolicy::OverpassChannel);
    QCOMPARE(NetworkPolicy::channelForHost(QString::fromLatin1(Endpoints::kTileHostName)),
             NetworkPolicy::TileChannel);
}

// ------------------------------------------------------- caps and gate --

void TstNetworkPolicy::perChannelAndTotalCapsHold()
{
    QCOMPARE(NetworkPolicy::channelCap(NetworkPolicy::OverpassChannel), 1);
    QCOMPARE(NetworkPolicy::channelCap(NetworkPolicy::TileChannel), 2);
    QCOMPARE(NetworkPolicy::totalCap(), 3);

    NetworkPolicy p = openPolicy();
    p.noteStarted(NetworkPolicy::OverpassChannel, 0);
    QCOMPARE(p.admit(overpassUrl(), NetworkPolicy::OverpassChannel, 0),
             NetworkPolicy::ChannelBusy);
    // A tile still gets through: the channels do not starve each other.
    QCOMPARE(p.admit(tileUrl(), NetworkPolicy::TileChannel, 0), NetworkPolicy::Admitted);

    p.noteStarted(NetworkPolicy::TileChannel, 0);
    p.noteStarted(NetworkPolicy::TileChannel, 0);
    QCOMPARE(p.inFlight(NetworkPolicy::TileChannel), 2);
    QCOMPARE(p.totalInFlight(), 3);
    QCOMPARE(p.admit(tileUrl(), NetworkPolicy::TileChannel, 0), NetworkPolicy::ChannelBusy);

    // Draining a tile frees both its channel slot and a total slot.
    p.noteFinished(NetworkPolicy::TileChannel);
    QCOMPARE(p.admit(tileUrl(), NetworkPolicy::TileChannel, 0), NetworkPolicy::Admitted);

    // noteFinished never goes negative even if over-called.
    p.noteFinished(NetworkPolicy::TileChannel);
    p.noteFinished(NetworkPolicy::TileChannel);
    p.noteFinished(NetworkPolicy::TileChannel);
    QCOMPARE(p.inFlight(NetworkPolicy::TileChannel), 0);
}

void TstNetworkPolicy::foregroundGateBlocksEverything()
{
    NetworkPolicy p;   // default-constructed: the gate is closed (safe default)
    QVERIFY(!p.networkAllowed());
    QCOMPARE(p.admit(overpassUrl(), NetworkPolicy::OverpassChannel, 0),
             NetworkPolicy::GateClosed);
    QCOMPARE(p.admit(tileUrl(), NetworkPolicy::TileChannel, 0),
             NetworkPolicy::GateClosed);

    p.setNetworkAllowed(true);
    QCOMPARE(p.admit(tileUrl(), NetworkPolicy::TileChannel, 0), NetworkPolicy::Admitted);
    p.setNetworkAllowed(false);
    QCOMPARE(p.admit(tileUrl(), NetworkPolicy::TileChannel, 0), NetworkPolicy::GateClosed);

    // A bad destination is still reported as such rather than being masked
    // by the gate, so a caller bug is not hidden by a lifecycle state.
    QCOMPARE(p.admit(QUrl(QStringLiteral("http://evil.com/")), NetworkPolicy::TileChannel, 0),
             NetworkPolicy::BadScheme);
}

// ------------------------------------------------------- circuit breaker --

void TstNetworkPolicy::circuitBreakerRefusesThe61stRequestWithinTheHour()
{
    QCOMPARE(NetworkPolicy::overpassWindowLimit(), 60);
    QCOMPARE(NetworkPolicy::overpassWindowMs(), qint64(3600000));

    NetworkPolicy p = openPolicy();
    // 60 requests, each admitted and completed, at t = 0.
    for (int i = 0; i < 60; ++i) {
        QCOMPARE(p.admit(overpassUrl(), NetworkPolicy::OverpassChannel, 0),
                 NetworkPolicy::Admitted);
        p.noteStarted(NetworkPolicy::OverpassChannel, 0);
        p.noteFinished(NetworkPolicy::OverpassChannel);
    }
    QCOMPARE(p.overpassRequestsInWindow(0), 60);

    // The 61st, anywhere inside the rolling hour, is refused.
    QCOMPARE(p.admit(overpassUrl(), NetworkPolicy::OverpassChannel, 0),
             NetworkPolicy::CircuitOpen);
    QCOMPARE(p.admit(overpassUrl(), NetworkPolicy::OverpassChannel, 1),
             NetworkPolicy::CircuitOpen);
    QCOMPARE(p.admit(overpassUrl(), NetworkPolicy::OverpassChannel, 1800000),
             NetworkPolicy::CircuitOpen);
    QCOMPARE(p.admit(overpassUrl(), NetworkPolicy::OverpassChannel, 3599999),
             NetworkPolicy::CircuitOpen);
}

void TstNetworkPolicy::circuitBreakerAdmitsThe61stRequestAfterTheWindow()
{
    NetworkPolicy p = openPolicy();
    for (int i = 0; i < 60; ++i) {
        p.noteStarted(NetworkPolicy::OverpassChannel, 0);
        p.noteFinished(NetworkPolicy::OverpassChannel);
    }
    // 3601 s after the batch, every one of the 60 has left the window.
    QCOMPARE(p.overpassRequestsInWindow(3601000), 0);
    QCOMPARE(p.admit(overpassUrl(), NetworkPolicy::OverpassChannel, 3601000),
             NetworkPolicy::Admitted);

    // Sliding window, not a fixed bucket: with the 60 spread over the hour,
    // each slot reopens exactly one hour after the request that used it.
    NetworkPolicy q = openPolicy();
    for (int i = 0; i < 60; ++i) {
        q.noteStarted(NetworkPolicy::OverpassChannel, qint64(i) * 60000);   // one per minute
        q.noteFinished(NetworkPolicy::OverpassChannel);
    }
    // At t = 59 min the window still holds all 60.
    QCOMPARE(q.admit(overpassUrl(), NetworkPolicy::OverpassChannel, 3540000),
             NetworkPolicy::CircuitOpen);
    // One hour after the FIRST of them, that one has aged out.
    QCOMPARE(q.admit(overpassUrl(), NetworkPolicy::OverpassChannel, 3600000),
             NetworkPolicy::Admitted);
}

void TstNetworkPolicy::circuitBreakerCountdownIsExposed()
{
    NetworkPolicy p = openPolicy();
    QCOMPARE(p.secondsUntilOverpassSlot(0), 0);   // nothing used yet

    for (int i = 0; i < 60; ++i) {
        p.noteStarted(NetworkPolicy::OverpassChannel, 0);
        p.noteFinished(NetworkPolicy::OverpassChannel);
    }
    // The oldest request was at t = 0, so a slot opens at t = 3600 s.
    QCOMPARE(p.secondsUntilOverpassSlot(0), 3600);
    QCOMPARE(p.secondsUntilOverpassSlot(600000), 3000);
    QCOMPARE(p.secondsUntilOverpassSlot(3599500), 1);      // rounded up
    QCOMPARE(p.secondsUntilOverpassSlot(3600000), 0);

    // The UTC form is "now plus the countdown" (for the QML countdown), and
    // 0 when a slot is free. It reads the monotonic clock for the countdown
    // and uses wall time only as the origin, so drive it with an injected
    // clock to pin both branches.
    qint64 fakeNow = 0;
    p.setClock([&fakeNow]() { return fakeNow; });
    QCOMPARE(p.overpassRetryAvailableAtUtc(1000000000), qint64(1000003600));
    fakeNow = 3600000;
    QCOMPARE(p.overpassRetryAvailableAtUtc(1000000000), qint64(0));
}

void TstNetworkPolicy::circuitBreakerDoesNotAffectTiles()
{
    NetworkPolicy p = openPolicy();
    for (int i = 0; i < 60; ++i) {
        p.noteStarted(NetworkPolicy::OverpassChannel, 0);
        p.noteFinished(NetworkPolicy::OverpassChannel);
    }
    QCOMPARE(p.admit(overpassUrl(), NetworkPolicy::OverpassChannel, 0),
             NetworkPolicy::CircuitOpen);
    // The map must keep working when the data channel is fused.
    QCOMPARE(p.admit(tileUrl(), NetworkPolicy::TileChannel, 0), NetworkPolicy::Admitted);
}

void TstNetworkPolicy::circuitBreakerUsesTheInjectedClock()
{
    // The no-argument entry points must consult the injected clock, never
    // wall time — otherwise an NTP step or a user changing the date could
    // open or close the breaker.
    qint64 fakeNow = 0;
    NetworkPolicy p = openPolicy();
    p.setClock([&fakeNow]() { return fakeNow; });

    for (int i = 0; i < 60; ++i) {
        QCOMPARE(p.admit(overpassUrl(), NetworkPolicy::OverpassChannel),
                 NetworkPolicy::Admitted);
        p.noteStarted(NetworkPolicy::OverpassChannel);
        p.noteFinished(NetworkPolicy::OverpassChannel);
    }
    QCOMPARE(p.admit(overpassUrl(), NetworkPolicy::OverpassChannel),
             NetworkPolicy::CircuitOpen);
    QCOMPARE(p.secondsUntilOverpassSlot(), 3600);

    fakeNow = 3601000;
    QCOMPARE(p.admit(overpassUrl(), NetworkPolicy::OverpassChannel),
             NetworkPolicy::Admitted);
    QCOMPARE(p.secondsUntilOverpassSlot(), 0);
}

// ------------------------------------------- NetworkAccess request shape --

void TstNetworkPolicy::userAgentIsExactlyTheConstructorString()
{
    // The string AppGraph builds; nothing device-, user-, locale- or
    // settings-derived may be appended.
    const QString ua = QStringLiteral(
        "harbour-sailtoilet/1.0.0 (SailfishOS; +https://gitea.com/Linuxman/harbour-sailtoilet)");
    NetworkAccess na(ua, QString());
    na.setNetworkAllowed(true);

    QNetworkReply *reply = na.get(tileUrl(), NetworkPolicy::TileChannel, 4096, 5000);
    QVERIFY(reply);
    QCOMPARE(QString::fromUtf8(reply->request().rawHeader("User-Agent")), ua);
    // No credential-bearing header is ever attached.
    QVERIFY(!reply->request().hasRawHeader("Authorization"));
    QVERIFY(!reply->request().hasRawHeader("Cookie"));

    QNetworkReply *reply2 = na.post(overpassUrl(), NetworkPolicy::OverpassChannel,
                                    QByteArray("data=x"), 4096, 5000);
    QVERIFY(reply2);
    QCOMPARE(QString::fromUtf8(reply2->request().rawHeader("User-Agent")), ua);
    QCOMPARE(reply2->request().header(QNetworkRequest::ContentTypeHeader).toString(),
             QStringLiteral("application/x-www-form-urlencoded"));

    na.abortAll();
}

void TstNetworkPolicy::acceptLanguageIsFixed_data()
{
    QTest::addColumn<QString>("locale");
    QTest::addColumn<QString>("expectedName");
    QTest::newRow("C")     << QStringLiteral("C")     << QStringLiteral("C");
    QTest::newRow("sv_SE") << QStringLiteral("sv_SE") << QStringLiteral("sv_SE");
    QTest::newRow("ru_RU") << QStringLiteral("ru_RU") << QStringLiteral("ru_RU");
}

void TstNetworkPolicy::acceptLanguageIsFixed()
{
    // AC-21.14 / MIT-NET-13(a): the language header is the fixed "en" on both
    // channels, whatever the locale and whatever translator is installed.
    QFETCH(QString, locale);
    QFETCH(QString, expectedName);

    m_savedLocale = QLocale();
    m_localeChanged = true;
    QLocale::setDefault(QLocale(locale));
    // Positive control: the locale really changed.
    QCOMPARE(QLocale().name(), expectedName);

    m_translator = new EverythingTranslator;
    QVERIFY(QCoreApplication::installTranslator(m_translator));
    // Positive control: the translator really is active.
    QCOMPARE(QCoreApplication::translate("AnyContext", "Hello"), QStringLiteral("xx"));

    NetworkAccess na(QStringLiteral("ua/1"), QString());
    na.setNetworkAllowed(true);

    QNetworkReply *tile = na.get(tileUrl(), NetworkPolicy::TileChannel, 4096, 5000);
    QVERIFY(tile);
    QCOMPARE(tile->request().rawHeader("Accept-Language"), QByteArray("en"));
    // MIT-NET-13(a): the header is in the request exactly once.
    QCOMPARE(acceptLanguageCount(tile->request()), 1);
    QCOMPARE(tile->request().rawHeader("User-Agent"), QByteArray("ua/1"));

    QNetworkReply *search = na.post(overpassUrl(), NetworkPolicy::OverpassChannel,
                                    QByteArray("data=x"), 4096, 5000);
    QVERIFY(search);
    QCOMPARE(search->request().rawHeader("Accept-Language"), QByteArray("en"));
    QCOMPARE(acceptLanguageCount(search->request()), 1);
    QCOMPARE(search->request().rawHeader("User-Agent"), QByteArray("ua/1"));

    na.abortAll();
}

int TstNetworkPolicy::acceptLanguageCount(const QNetworkRequest &request)
{
    int n = 0;
    const QList<QByteArray> names = request.rawHeaderList();
    for (int i = 0; i < names.size(); ++i) {
        if (names.at(i).toLower() == "accept-language")
            ++n;
    }
    return n;
}

void TstNetworkPolicy::sendAndCaptureAcceptLanguage(bool setHeader, QByteArray *value, int *lineCount)
{
    *value = QByteArray();
    *lineCount = 0;

    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));

    QByteArray received;
    bool headersComplete = false;
    QTcpSocket *peer = nullptr;
    connect(&server, &QTcpServer::newConnection, [&]() {
        peer = server.nextPendingConnection();
        if (!peer) return;
        connect(peer, &QTcpSocket::readyRead, [&]() {
            received += peer->readAll();
            if (!headersComplete && received.contains("\r\n\r\n")) {
                headersComplete = true;
                peer->write("HTTP/1.0 204 No Content\r\nConnection: close\r\n\r\n");
                peer->flush();
                peer->disconnectFromHost();
            }
        });
    });

    QNetworkAccessManager nam;
    // The suite installs an application-wide proxy; this QNAM must not use
    // it, nor any proxy from the environment.
    nam.setProxy(QNetworkProxy(QNetworkProxy::NoProxy));

    QNetworkRequest request(QUrl(QStringLiteral("http://127.0.0.1:%1/").arg(server.serverPort())));
    if (setHeader)
        request.setRawHeader("Accept-Language", "en");
    QNetworkReply *reply = nam.get(request);
    QVERIFY(reply);
    QSignalSpy finished(reply, SIGNAL(finished()));
    QVERIFY(finished.isValid());

    QTRY_VERIFY_WITH_TIMEOUT(headersComplete, 10000);
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 10000);
    delete reply;

    const QList<QByteArray> lines = received.left(received.indexOf("\r\n\r\n")).split('\n');
    for (int i = 1; i < lines.size(); ++i) {
        const QByteArray line = lines.at(i).trimmed();
        const int colon = line.indexOf(':');
        if (colon <= 0) continue;
        if (line.left(colon).trimmed().toLower() == "accept-language") {
            *value = line.mid(colon + 1).trimmed();
            ++*lineCount;
        }
    }
}

void TstNetworkPolicy::qtKeepsAnAppSetAcceptLanguage()
{
    // MIT-NET-13(c): a regression test of Qt, not of the app. Qt keeps an
    // application-set language header as is, and fills an unset one itself
    // (which is why NetworkAccess must set it). Exactly ONE header line must
    // arrive: Qt appending its own value next to the app's would give two.
    QByteArray value;
    int lines = 0;

    sendAndCaptureAcceptLanguage(true, &value, &lines);
    if (QTest::currentTestFailed()) return;
    QCOMPARE(lines, 1);
    QCOMPARE(value, QByteArray("en"));

    sendAndCaptureAcceptLanguage(false, &value, &lines);
    if (QTest::currentTestFailed()) return;
    QCOMPARE(lines, 1);
    QVERIFY(!value.isEmpty());
}

void TstNetworkPolicy::cacheAttributesArePerChannel()
{
    // An Overpass response is never read from or written to the disk cache;
    // tiles are.
    NetworkAccess na(QStringLiteral("ua/1"), QString());
    na.setNetworkAllowed(true);

    QNetworkReply *overpass = na.post(overpassUrl(), NetworkPolicy::OverpassChannel,
                                      QByteArray("data=x"), 4096, 5000);
    QVERIFY(overpass);
    QCOMPARE(overpass->request().attribute(QNetworkRequest::CacheLoadControlAttribute).toInt(),
             int(QNetworkRequest::AlwaysNetwork));
    QCOMPARE(overpass->request().attribute(QNetworkRequest::CacheSaveControlAttribute).toBool(),
             false);

    QNetworkReply *tile = na.get(tileUrl(), NetworkPolicy::TileChannel, 4096, 5000);
    QVERIFY(tile);
    QCOMPARE(tile->request().attribute(QNetworkRequest::CacheLoadControlAttribute).toInt(),
             int(QNetworkRequest::PreferNetwork));
    QCOMPARE(tile->request().attribute(QNetworkRequest::CacheSaveControlAttribute).toBool(),
             true);

    // Neither request enables redirect following: the attributes are never
    // set, so they read back as invalid.
    QVERIFY(!overpass->request().attribute(QNetworkRequest::FollowRedirectsAttribute).isValid());
    QVERIFY(!tile->request().attribute(QNetworkRequest::FollowRedirectsAttribute).isValid());

    na.abortAll();
}

void TstNetworkPolicy::declinedRequestsReturnNullAndAreNotCounted()
{
    NetworkAccess na(QStringLiteral("ua/1"), QString());
    QCOMPARE(na.requestCount(), 0);

    // Gate closed by default: a backgrounded app cannot fetch.
    QVERIFY(!na.networkAllowed());
    QVERIFY(na.get(tileUrl(), NetworkPolicy::TileChannel, 4096, 5000) == nullptr);
    QCOMPARE(na.requestCount(), 0);

    na.setNetworkAllowed(true);
    QVERIFY(na.get(QUrl(QStringLiteral("https://evil.com/x.png")),
                   NetworkPolicy::TileChannel, 4096, 5000) == nullptr);
    QVERIFY(na.get(QUrl(QStringLiteral("http://tile.openstreetmap.org/1/0/0.png")),
                   NetworkPolicy::TileChannel, 4096, 5000) == nullptr);
    QVERIFY(na.get(overpassUrl(), NetworkPolicy::TileChannel, 4096, 5000) == nullptr);
    QCOMPARE(na.requestCount(), 0);

    QVERIFY(na.get(tileUrl(), NetworkPolicy::TileChannel, 4096, 5000) != nullptr);
    QCOMPARE(na.requestCount(), 1);
    na.abortAll();
}

void TstNetworkPolicy::closingTheGateAbortsTilesAndLetsTheSearchFinish()
{
    // abort() delivers finished() synchronously, so aborting while iterating
    // the live container of in-flight replies would walk a freed hash node.
    // This drives that transition (a batch on the wire when the app is covered).
    NetworkAccess na(QStringLiteral("ua/1"), QString());
    na.setNetworkAllowed(true);

    QVector<QNetworkReply *> replies;
    replies.append(na.post(overpassUrl(), NetworkPolicy::OverpassChannel,
                           QByteArray("data=x"), 4096, 5000));
    replies.append(na.get(tileUrl(), NetworkPolicy::TileChannel, 4096, 5000));
    replies.append(na.get(QUrl(QStringLiteral("https://tile.openstreetmap.org/14/8801/5373.png")),
                          NetworkPolicy::TileChannel, 4096, 5000));
    for (int i = 0; i < replies.size(); ++i) {
        QVERIFY(replies.at(i) != nullptr);
    }
    QCOMPARE(na.requestCount(), 3);
    // The caps are saturated, so a fourth is refused.
    QVERIFY(na.get(QUrl(QStringLiteral("https://tile.openstreetmap.org/14/8802/5373.png")),
                   NetworkPolicy::TileChannel, 4096, 5000) == nullptr);

    QVERIFY(replies.at(0)->isRunning());
    na.setNetworkAllowed(false);
    QVERIFY(!na.networkAllowed());
    // Tile replies are aborted; the search already on the wire may finish.
    QVERIFY(replies.at(0)->isRunning());
    for (int i = 1; i < replies.size(); ++i) {
        QVERIFY(!replies.at(i)->isRunning());
    }
    // Nothing is admitted while the gate is shut -- on either channel.
    QVERIFY(na.get(tileUrl(), NetworkPolicy::TileChannel, 4096, 5000) == nullptr);
    QVERIFY(na.post(overpassUrl(), NetworkPolicy::OverpassChannel,
                    QByteArray("data=x"), 4096, 5000) == nullptr);

    // abortAll() (shutdown, proxy-auth challenge) still ends everything,
    // through the same snapshot-and-recheck loop.
    na.abortAll();
    for (int i = 0; i < replies.size(); ++i) {
        QVERIFY(!replies.at(i)->isRunning());
    }

    for (int i = 0; i < replies.size(); ++i) {
        replies.at(i)->deleteLater();
    }
}

// StorageWorker runs on the storage thread and cannot touch the GUI-owned
// QNetworkDiskCache, so AppGraph injects a cleaner that calls
// invokeMethod(net, "clearTileCache", ...) by name. If clearTileCache stops
// being a meta-method the call fails silently and the tile cache (a record of
// which areas the user viewed) survives "Clear all data".
void TstNetworkPolicy::clearTileCacheIsAnInvokableMetaMethod()
{
    const QMetaObject *mo = &NetworkAccess::staticMetaObject;
    QVERIFY2(mo->indexOfMethod("clearTileCache()") >= 0,
             "NetworkAccess::clearTileCache() is not a meta-method; the "
             "MIT-STO-03 tile-cache hop from StorageWorker resolves it by "
             "name and will fail silently");

    // ... and it must be reachable the exact way AppGraph reaches it.
    NetworkAccess net(QStringLiteral("harbour-sailtoilet/test"), QString());
    QVERIFY2(QMetaObject::invokeMethod(&net, "clearTileCache", Qt::DirectConnection),
             "invokeMethod(\"clearTileCache\") failed");
}

// Three slots NetworkAccess connects by name. A rename would make the
// connect fail and the control never run:
//   onAuthenticationRequired / onProxyAuthenticationRequired: an auth
//       challenge must be aborted, never answered;
//   onReplyFinished: completion accounting for active replies and the policy.
// The strings are moc's normalised signatures.
void TstNetworkPolicy::wiringPinsAreLoadBearing()
{
    const QMetaObject *mo = &NetworkAccess::staticMetaObject;

    const char *const wiredSlots[] = {
        "onAuthenticationRequired(QNetworkReply*,QAuthenticator*)",
        "onProxyAuthenticationRequired(QNetworkProxy,QAuthenticator*)",
        "onReplyFinished()"
    };

    for (int i = 0; i < 3; ++i) {
        QVERIFY2(mo->indexOfSlot(wiredSlots[i]) >= 0, wiredSlots[i]);
    }
}

QTEST_MAIN(TstNetworkPolicy)
#include "tst_networkpolicy.moc"
