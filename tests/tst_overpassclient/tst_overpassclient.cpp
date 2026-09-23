#include <QtTest>
#include <QMetaMethod>
#include <QMetaObject>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QSignalSpy>
#include <QStringList>
#include <QUrl>

#include "HttpRequestGuard.h"
#include "NetworkAccess.h"
#include "OverpassClient.h"
#include "support/TestWiring.h"

// OverpassClient::retryAfterSeconds(const QByteArray &) is a public static,
// like its tile twin TileLoader::retryAfterSeconds, so the Retry-After parse
// is tested by calling it directly.

// Capturing "device not open".
//
// QNetworkReply::abort() closes the device and then emits finished()
// synchronously. A guard still Pending would re-enter drain() and call
// readAll() on the closed device, and the only symptom is a Qt warning:
//
//     QIODevice::read (QNetworkReplyHttpImpl): device not open
//
// So the check has to be on the message. MessageCapture chains to the
// previously installed handler (TestWiring's) and restores it on destruction.
namespace {

class MessageCapture
{
public:
    MessageCapture()
        : m_previous(Q_NULLPTR)
    {
        current() = this;
        m_previous = qInstallMessageHandler(&MessageCapture::hook);
    }
    ~MessageCapture()
    {
        qInstallMessageHandler(m_previous);
        current() = Q_NULLPTR;
    }

    bool sawDeviceNotOpen() const
    {
        for (int i = 0; i < m_messages.size(); ++i) {
            if (m_messages.at(i).contains(QLatin1String("device not open"))) {
                return true;
            }
        }
        return false;
    }
    // The guard's own abort logs this line from abortWith(); a foreign
    // reply->abort() cannot. So it shows whether a call site went through
    // the guard.
    bool sawGuardAbort(HttpRequestGuard::Outcome outcome) const
    {
        const QString needle =
            QStringLiteral("HttpRequestGuard: aborting reply, outcome=%1").arg(int(outcome));
        for (int i = 0; i < m_messages.size(); ++i) {
            if (m_messages.at(i).contains(needle)) {
                return true;
            }
        }
        return false;
    }
    QString joined() const { return m_messages.join(QLatin1String(" | ")); }

private:
    static MessageCapture *&current()
    {
        static MessageCapture *instance = Q_NULLPTR;
        return instance;
    }
    static void hook(QtMsgType type, const QMessageLogContext &ctx, const QString &msg)
    {
        MessageCapture *c = current();
        if (!c) {
            return;
        }
        c->m_messages.append(msg);
        if (c->m_previous) {
            c->m_previous(type, ctx, msg);
        }
    }

    QtMessageHandler m_previous;
    QStringList m_messages;
};

// A real, running reply on the Overpass channel. It never reaches the network
// (initTestCase points the application proxy at the closed port 127.0.0.1:1),
// but it carries a genuine HttpRequestGuard as a child, invisible to whoever
// holds this pointer.
QNetworkReply *liveOverpassReply(NetworkAccess &net)
{
    return net.post(QUrl(QStringLiteral("https://overpass-api.de/api/interpreter")),
                    NetworkPolicy::OverpassChannel, QByteArray("x"), 1024, 30000);
}

} // namespace

// OverpassClient's single-flight contract and its silence rules: nothing but
// an ErrorClass and an integer leaves this class.
//
// No traffic leaves the machine: an application-wide HTTP proxy at the closed
// port 127.0.0.1:1 means the host is never resolved, while the QNetworkReply
// objects are real and abortable.
class TstOverpassClient : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    void invalidBoxNeverBecomesARequest();
    void aDeclinedRequestReturnsFalseAndEmitsNothing();
    void sameKeyInFlightIsANoOp();
    void differentKeyAbortsTheOldOneSilently();
    void cancelEmitsNothing();
    void foregroundGateLetsTheSearchFinishAndAnAbortAppearsAsCancelled();
    void onlyAnErrorClassAndAnIntegerLeaveTheClass();

    // A refusal is named to the caller through a plain const member only.
    void refusingVerdictsSurfaceThroughLastRefusal();
    void lastRefusalAndLastVerdictAreAbsentFromBothMetaObjects();

    void wiringPinsAreLoadBearing();

    // Retry-After parsing reports what the host said, unclamped
    void theParserReportsWhatTheHostSaid_data();
    void theParserReportsWhatTheHostSaid();
    void theOverflowGuardIsNotPartOfTheClampAndSurvivesItsRemoval();

    // The guard owns the abort and survives a close it did not start.
    void aForeignAbortIsSurvivedByTheGuard();
    void abortReplyClassifiesTheReplyItAborts();
    void abortReplyIsIdempotentAndNullSafe();
    void cancelDoesNotMakeTheGuardReadAClosedDevice();
    void aNetworkAbortDoesNotMakeTheGuardReadAClosedDevice();

private:
    static BBox berlinBox() { return BBox(52.51, 13.39, 52.53, 13.41); }
};

void TstOverpassClient::initTestCase()
{
    TST_INSTALL_WIRING_MESSAGE_HANDLER();
    QNetworkProxy::setApplicationProxy(
        QNetworkProxy(QNetworkProxy::HttpProxy, QStringLiteral("127.0.0.1"), 1));
    qRegisterMetaType<OverpassClient::ErrorClass>("OverpassClient::ErrorClass");
    // QueryKey is a typedef for QString and moc records the signal parameter
    // under the typedef name, so it needs its own registration before a
    // QSignalSpy or queued connection can carry it. AppGraph does the same.
    qRegisterMetaType<QueryKey>("QueryKey");
}

void TstOverpassClient::invalidBoxNeverBecomesARequest()
{
    NetworkAccess net(QStringLiteral("ua/1"), QString());
    net.setNetworkAllowed(true);
    OverpassClient client(&net);

    QSignalSpy failedSpy(&client, SIGNAL(failed(QueryKey, OverpassClient::ErrorClass, int)));
    TST_VERIFY_SPY(failedSpy);
    QVERIFY(!client.request(QStringLiteral("g:1:2:r1000"), BBox()));
    QVERIFY(!client.request(QStringLiteral("g:1:2:r1000"), BBox(52.6, 13.0, 52.5, 13.1)));
    QVERIFY(!client.busy());
    QCOMPARE(net.requestCount(), 0);
    QCOMPARE(failedSpy.count(), 0);   // a caller bug is not a network error
}

void TstOverpassClient::aDeclinedRequestReturnsFalseAndEmitsNothing()
{
    NetworkAccess net(QStringLiteral("ua/1"), QString());
    // Gate closed (the app is covered): no request, no failed() — the caller
    // reads the reason from NetworkPolicy, so no server-shaped error class
    // is invented for a local decision.
    OverpassClient client(&net);
    QSignalSpy failedSpy(&client, SIGNAL(failed(QueryKey, OverpassClient::ErrorClass, int)));
    TST_VERIFY_SPY(failedSpy);

    QVERIFY(!client.request(QStringLiteral("g:1:2:r1000"), berlinBox()));
    QVERIFY(!client.busy());
    QCOMPARE(net.requestCount(), 0);
    QCOMPARE(failedSpy.count(), 0);

    // Same for the circuit breaker.
    net.setNetworkAllowed(true);
    for (int i = 0; i < NetworkPolicy::overpassWindowLimit(); ++i) {
        net.policy()->noteStarted(NetworkPolicy::OverpassChannel, 0);
        net.policy()->noteFinished(NetworkPolicy::OverpassChannel);
    }
    QVERIFY(!client.request(QStringLiteral("g:1:2:r1000"), berlinBox()));
    QCOMPARE(net.requestCount(), 0);
    QCOMPARE(failedSpy.count(), 0);
    QVERIFY(net.policy()->secondsUntilOverpassSlot() > 0);
}

void TstOverpassClient::sameKeyInFlightIsANoOp()
{
    NetworkAccess net(QStringLiteral("ua/1"), QString());
    net.setNetworkAllowed(true);
    OverpassClient client(&net);
    QSignalSpy busySpy(&client, SIGNAL(busyChanged()));
    TST_VERIFY_SPY(busySpy);

    QVERIFY(client.request(QStringLiteral("g:1:2:r1000"), berlinBox()));
    QVERIFY(client.busy());
    QCOMPARE(client.currentKey(), QStringLiteral("g:1:2:r1000"));
    QCOMPARE(net.requestCount(), 1);
    QCOMPARE(busySpy.count(), 1);

    // The same key while in flight does not spend a second request.
    QVERIFY(client.request(QStringLiteral("g:1:2:r1000"), berlinBox()));
    QCOMPARE(net.requestCount(), 1);
    QCOMPARE(busySpy.count(), 1);

    client.cancel();
}

void TstOverpassClient::differentKeyAbortsTheOldOneSilently()
{
    NetworkAccess net(QStringLiteral("ua/1"), QString());
    net.setNetworkAllowed(true);
    OverpassClient client(&net);
    QSignalSpy failedSpy(&client, SIGNAL(failed(QueryKey, OverpassClient::ErrorClass, int)));
    TST_VERIFY_SPY(failedSpy);

    QVERIFY(client.request(QStringLiteral("g:1:2:r1000"), berlinBox()));
    QCOMPARE(net.requestCount(), 1);

    // The user moved / changed radius: the old query is obsolete, not
    // failed. It must be aborted (freeing the single Overpass slot) without
    // a banner appearing for it.
    QVERIFY(client.request(QStringLiteral("g:9:9:r2000"), BBox(52.41, 13.29, 52.43, 13.31)));
    QCOMPARE(client.currentKey(), QStringLiteral("g:9:9:r2000"));
    QCOMPARE(net.requestCount(), 2);
    QCOMPARE(failedSpy.count(), 0);

    client.cancel();
    QCOMPARE(failedSpy.count(), 0);
}

void TstOverpassClient::cancelEmitsNothing()
{
    NetworkAccess net(QStringLiteral("ua/1"), QString());
    net.setNetworkAllowed(true);
    OverpassClient client(&net);
    QSignalSpy failedSpy(&client, SIGNAL(failed(QueryKey, OverpassClient::ErrorClass, int)));
    TST_VERIFY_SPY(failedSpy);
    QSignalSpy okSpy(&client, SIGNAL(succeeded(QueryKey, QByteArray, qint64)));
    TST_VERIFY_SPY(okSpy);

    QVERIFY(client.request(QStringLiteral("g:1:2:r1000"), berlinBox()));
    client.cancel();
    QVERIFY(!client.busy());
    QVERIFY(client.currentKey().isEmpty());
    QTest::qWait(50);
    QCOMPARE(failedSpy.count(), 0);
    QCOMPARE(okSpy.count(), 0);

    // cancel() on an idle client is harmless.
    client.cancel();
    QVERIFY(!client.busy());
}

void TstOverpassClient::foregroundGateLetsTheSearchFinishAndAnAbortAppearsAsCancelled()
{
    NetworkAccess net(QStringLiteral("ua/1"), QString());
    net.setNetworkAllowed(true);
    OverpassClient client(&net);
    QSignalSpy failedSpy(&client, SIGNAL(failed(QueryKey, OverpassClient::ErrorClass, int)));
    TST_VERIFY_SPY(failedSpy);

    QVERIFY(client.request(QStringLiteral("g:1:2:r1000"), berlinBox()));
    // The app is covered: the search already on the wire is not aborted, so
    // the cover can show its results.
    net.setNetworkAllowed(false);
    QVERIFY(client.busy());
    QCOMPARE(failedSpy.count(), 0);

    // An abort by NetworkAccess (shutdown, proxy-auth challenge) is still
    // reported, but as Cancelled rather than a server failure, so no backoff
    // is charged.
    net.abortAll();
    QVERIFY(failedSpy.count() == 1 || failedSpy.wait(2000));
    QCOMPARE(failedSpy.count(), 1);
    const QList<QVariant> args = failedSpy.takeFirst();
    QCOMPARE(args.at(0).toString(), QStringLiteral("g:1:2:r1000"));
    QCOMPARE(args.at(1).value<OverpassClient::ErrorClass>(), OverpassClient::Cancelled);
    QCOMPARE(args.at(2).toInt(), 0);
    QVERIFY(!client.busy());
}

void TstOverpassClient::onlyAnErrorClassAndAnIntegerLeaveTheClass()
{
    // failed() carries a key, an enum and an int; succeeded() carries the raw
    // body only (which goes to the parser, never the UI). No signal, property
    // or getter can carry an Overpass `remark`, HTTP reason phrase or
    // errorString() to QML.
    const QMetaObject &mo = OverpassClient::staticMetaObject;
    bool sawFailed = false;
    for (int i = mo.methodOffset(); i < mo.methodCount(); ++i) {
        const QMetaMethod m = mo.method(i);
        if (m.methodType() != QMetaMethod::Signal) {
            continue;
        }
        const QByteArray name = m.name();
        if (name == "failed") {
            sawFailed = true;
            QCOMPARE(m.parameterCount(), 3);
            QCOMPARE(QByteArray(m.parameterTypes().at(1)), QByteArray("OverpassClient::ErrorClass"));
            QCOMPARE(QByteArray(m.parameterTypes().at(2)), QByteArray("int"));
        }
    }
    QVERIFY(sawFailed);
    // No Q_PROPERTY at all: nothing here is bindable from QML.
    QCOMPARE(mo.propertyCount() - mo.propertyOffset(), 0);

    // retryAfterSeconds() is a plain public static, not a slot or
    // Q_INVOKABLE, so it stays outside the meta-object and out of QML's reach.
    QVERIFY(mo.indexOfMethod("retryAfterSeconds(QByteArray)") < 0);
    for (int i = 0; i < mo.methodCount(); ++i) {
        const QByteArray n = mo.method(i).name();
        QVERIFY2(n != "retryAfterSeconds" && n != "parseRetryAfter", n.constData());
    }
}

// Every refusing NetworkPolicy::Verdict a real NetworkAccess can produce with
// the compile-time endpoint. BadScheme / BadHost / ChannelMismatch cannot
// happen through this client and TotalBusy sits above the per-channel caps;
// tst_networkpolicy covers those on the policy directly.
void TstOverpassClient::refusingVerdictsSurfaceThroughLastRefusal()
{
    NetworkAccess net(QStringLiteral("ua/1"), QString());
    OverpassClient client(&net);
    QSignalSpy failedSpy(&client, SIGNAL(failed(QueryKey, OverpassClient::ErrorClass, int)));
    TST_VERIFY_SPY(failedSpy);

    // Before any refusal: Admitted (nothing to name).
    QCOMPARE(client.lastRefusal(), NetworkPolicy::Admitted);

    // GateClosed (the default: the foreground gate starts shut).
    QVERIFY(!client.request(QStringLiteral("g:1:2:r1000"), berlinBox()));
    QCOMPARE(client.lastRefusal(), NetworkPolicy::GateClosed);
    QCOMPARE(net.lastVerdict(), NetworkPolicy::GateClosed);
    QCOMPARE(net.requestCount(), 0);
    QVERIFY(!client.busy());

    // ChannelBusy: the single Overpass slot is held by a reply this client
    // does not own.
    net.setNetworkAllowed(true);
    QNetworkReply *occupant = net.post(QUrl(QStringLiteral("https://overpass-api.de/api/interpreter")),
                                       NetworkPolicy::OverpassChannel, QByteArray("x"), 1024, 30000);
    QVERIFY(occupant);
    QCOMPARE(net.lastVerdict(), NetworkPolicy::Admitted);
    QVERIFY(!client.request(QStringLiteral("g:1:2:r1000"), berlinBox()));
    QCOMPARE(client.lastRefusal(), NetworkPolicy::ChannelBusy);
    QCOMPARE(net.lastVerdict(), NetworkPolicy::ChannelBusy);
    QCOMPARE(net.requestCount(), 1);
    occupant->abort();

    // An admitted request afterwards does not reset lastRefusal (it names the
    // last refusal; NetworkAccess::lastVerdict() names the last decision).
    QVERIFY(client.request(QStringLiteral("g:1:2:r1000"), berlinBox()));
    QCOMPARE(net.lastVerdict(), NetworkPolicy::Admitted);
    QCOMPARE(client.lastRefusal(), NetworkPolicy::ChannelBusy);
    client.cancel();

    // CircuitOpen.
    for (int i = 0; i < NetworkPolicy::overpassWindowLimit(); ++i) {
        net.policy()->noteStarted(NetworkPolicy::OverpassChannel);
        net.policy()->noteFinished(NetworkPolicy::OverpassChannel);
    }
    QVERIFY(!client.request(QStringLiteral("g:1:2:r1000"), berlinBox()));
    QCOMPARE(client.lastRefusal(), NetworkPolicy::CircuitOpen);
    QCOMPARE(net.lastVerdict(), NetworkPolicy::CircuitOpen);

    // An invalid box is the caller's bug, not a policy verdict: lastRefusal
    // is untouched by it.
    QVERIFY(!client.request(QStringLiteral("g:1:2:r1000"), BBox()));
    QCOMPARE(client.lastRefusal(), NetworkPolicy::CircuitOpen);

    // None of this is a network failure: failed() never fired.
    QCOMPARE(failedSpy.count(), 0);
}

// No verdict number exists in either meta-object, so QML can neither bind nor
// call it.
void TstOverpassClient::lastRefusalAndLastVerdictAreAbsentFromBothMetaObjects()
{
    const QMetaObject *mos[] = { &NetworkAccess::staticMetaObject, &OverpassClient::staticMetaObject };
    for (unsigned k = 0; k < 2; ++k) {
        const QMetaObject &mo = *mos[k];
        QCOMPARE(mo.indexOfProperty("lastVerdict"), -1);
        QCOMPARE(mo.indexOfProperty("lastRefusal"), -1);
        QCOMPARE(mo.indexOfMethod("lastVerdict()"), -1);
        QCOMPARE(mo.indexOfMethod("lastRefusal()"), -1);
        QCOMPARE(mo.indexOfEnumerator("Verdict"), -1);
        for (int i = 0; i < mo.methodCount(); ++i) {
            const QByteArray n = mo.method(i).name();
            QVERIFY2(n != "lastVerdict" && n != "lastRefusal", mo.className());
        }
    }
    // The client's meta-object exposes exactly one enum (ErrorClass) and
    // NetworkAccess exposes none.
    QCOMPARE(OverpassClient::staticMetaObject.enumeratorCount()
             - OverpassClient::staticMetaObject.enumeratorOffset(), 1);
    QCOMPARE(NetworkAccess::staticMetaObject.enumeratorCount()
             - NetworkAccess::staticMetaObject.enumeratorOffset(), 0);
}

// onReplyFinished() is reached only through a string-based connect in
// request() and disconnect in cancel(). A rename would make both fail: the
// client would stay busy forever and cancel() would leave the classifier
// wired to a discarded reply.
void TstOverpassClient::wiringPinsAreLoadBearing()
{
    const QMetaObject *mo = &OverpassClient::staticMetaObject;
    QVERIFY2(mo->indexOfSlot("onReplyFinished()") >= 0,
             "OverpassClient::onReplyFinished() is not a slot; the connect in "
             "request() and the disconnect in cancel() resolve it by name");
}

// The parser reports what the host said. The clamp lives once, at the point
// of use (QueryPolicy::backoffSeconds), so 99999 leaves this class as 99999.
void TstOverpassClient::theParserReportsWhatTheHostSaid_data()
{
    QTest::addColumn<QByteArray>("header");
    QTest::addColumn<int>("expected");

    // Absent / unparseable / negative -> 0, never -1.
    QTest::newRow("absent")        << QByteArray()                              << 0;
    QTest::newRow("empty")         << QByteArray("")                            << 0;
    QTest::newRow("date form")     << QByteArray("Wed, 21 Oct 2015 07:28:00 GMT") << 0;
    QTest::newRow("words")         << QByteArray("soon")                        << 0;
    QTest::newRow("-5")            << QByteArray("-5")                          << 0;
    QTest::newRow("-1")            << QByteArray("-1")                          << 0;
    QTest::newRow("0")             << QByteArray("0")                           << 0;
    QTest::newRow("trailing junk") << QByteArray("120s")                        << 0;

    // Parsed values pass through unclamped, well past 300 s.
    QTest::newRow("1")             << QByteArray("1")     << 1;
    QTest::newRow("120")           << QByteArray("120")   << 120;
    QTest::newRow("whitespace")    << QByteArray("  120 ") << 120;
    QTest::newRow("300")           << QByteArray("300")   << 300;
    QTest::newRow("301")           << QByteArray("301")   << 301;
    QTest::newRow("1200")          << QByteArray("1200")  << 1200;
    QTest::newRow("3600")          << QByteArray("3600")  << 3600;
    QTest::newRow("99999")         << QByteArray("99999") << 99999;
}

void TstOverpassClient::theParserReportsWhatTheHostSaid()
{
    QFETCH(QByteArray, header);
    QFETCH(int, expected);

    // No NetworkAccess, no OverpassClient instance, no reply: the parse is a
    // plain public static, so the case is just a call.
    QCOMPARE(OverpassClient::retryAfterSeconds(header), expected);
}

// The overflow guard is separate from the clamp: toInt(&ok) fails on a value
// too large for an int, and the !ok branch returns 0, so an absurd header is
// treated as absent rather than as a huge or negative delay.
void TstOverpassClient::theOverflowGuardIsNotPartOfTheClampAndSurvivesItsRemoval()
{
    const char *absurd[] = {
        "99999999999",            // > INT_MAX
        "2147483648",             // INT_MAX + 1
        "-2147483649",            // INT_MIN - 1
        "9223372036854775808",    // > qint64 max
        "999999999999999999999999999999"
    };
    for (unsigned i = 0; i < sizeof(absurd) / sizeof(absurd[0]); ++i) {
        const int got = OverpassClient::retryAfterSeconds(QByteArray(absurd[i]));
        QVERIFY2(got == 0, qPrintable(QStringLiteral("\"%1\" parsed as %2, expected 0")
                                          .arg(QLatin1String(absurd[i])).arg(got)));
    }

    // The largest value that does parse is reported in full and non-negative.
    QCOMPARE(OverpassClient::retryAfterSeconds(QByteArray("2147483647")), 2147483647);
    QVERIFY(OverpassClient::retryAfterSeconds(QByteArray("2147483647")) > 0);
}

// The guard owns the abort.
//
// NetworkAccess::issue() attaches an HttpRequestGuard as a child of the reply
// without telling the caller, so the caller has an invisible second receiver
// of finished(). abort() closes the device and delivers finished()
// synchronously; abortReply() is the entry point that sets the guard's
// outcome first.

// (a) A guarded reply aborted the wrong way on purpose (reply->abort()
// directly), as a future call site might. Only the `!m_reply->isOpen()` check
// at the top of drain() protects this path; removing it fails this case and
// no other.
void TstOverpassClient::aForeignAbortIsSurvivedByTheGuard()
{
    NetworkAccess net(QStringLiteral("ua/1"), QString());
    net.setNetworkAllowed(true);

    QNetworkReply *reply = liveOverpassReply(net);
    QVERIFY(reply);
    QVERIFY(reply->isRunning());
    QCOMPARE(HttpRequestGuard::outcomeFor(reply), HttpRequestGuard::Pending);

    MessageCapture capture;
    reply->abort();   // deliberately not HttpRequestGuard::abortReply()

    QVERIFY2(!capture.sawDeviceNotOpen(), qPrintable(capture.joined()));
    // The abort really bypassed abortWith(), so the reply was Pending when
    // the device closed.
    QVERIFY(!capture.sawGuardAbort(HttpRequestGuard::Aborted));
    // The guard still classified it, via classifyFinished()'s
    // OperationCanceledError branch.
    QCOMPARE(HttpRequestGuard::outcomeFor(reply), HttpRequestGuard::Aborted);
    QVERIFY(HttpRequestGuard::bodyFor(reply).isEmpty());
    reply->deleteLater();
}

// (b) The abort carries a classification, and the outcome argument matters:
// NetworkAccess's sslErrors handler must be able to name TlsFailed rather
// than default to Aborted.
void TstOverpassClient::abortReplyClassifiesTheReplyItAborts()
{
    NetworkAccess net(QStringLiteral("ua/1"), QString());
    net.setNetworkAllowed(true);

    QNetworkReply *reply = liveOverpassReply(net);
    QVERIFY(reply);
    QVERIFY(reply->isRunning());
    QCOMPARE(HttpRequestGuard::outcomeFor(reply), HttpRequestGuard::Pending);

    MessageCapture capture;
    HttpRequestGuard::abortReply(reply, HttpRequestGuard::TlsFailed);

    // The guard was reached even though nothing here holds a pointer to it.
    QCOMPARE(HttpRequestGuard::outcomeFor(reply), HttpRequestGuard::TlsFailed);
    // ...and the synchronous finished() did not re-enter drain() on the
    // closed device.
    QVERIFY2(!capture.sawDeviceNotOpen(), qPrintable(capture.joined()));
    // A non-Ok outcome carries no body.
    QVERIFY(HttpRequestGuard::bodyFor(reply).isEmpty());
    reply->deleteLater();

    // The default argument is Aborted.
    QNetworkReply *second = liveOverpassReply(net);
    QVERIFY(second);
    HttpRequestGuard::abortReply(second);
    QCOMPARE(HttpRequestGuard::outcomeFor(second), HttpRequestGuard::Aborted);
    second->deleteLater();
}

// Once an outcome is set abortWith() ignores everything, so a second caller
// cannot relabel a reply, and null or already-finished replies are safe.
void TstOverpassClient::abortReplyIsIdempotentAndNullSafe()
{
    HttpRequestGuard::abortReply(Q_NULLPTR);
    HttpRequestGuard::abortReply(Q_NULLPTR, HttpRequestGuard::TlsFailed);

    NetworkAccess net(QStringLiteral("ua/1"), QString());
    net.setNetworkAllowed(true);
    QNetworkReply *reply = liveOverpassReply(net);
    QVERIFY(reply);

    HttpRequestGuard::abortReply(reply, HttpRequestGuard::TlsFailed);
    QCOMPARE(HttpRequestGuard::outcomeFor(reply), HttpRequestGuard::TlsFailed);

    MessageCapture capture;
    // Second caller, different outcome: a no-op, so a TLS failure is not
    // downgraded to Aborted by whichever handler runs second.
    HttpRequestGuard::abortReply(reply, HttpRequestGuard::Aborted);
    QCOMPARE(HttpRequestGuard::outcomeFor(reply), HttpRequestGuard::TlsFailed);
    // Third call on a reply that has already finished: still a no-op, and
    // still no read of the closed device.
    HttpRequestGuard::abortReply(reply);
    QCOMPARE(HttpRequestGuard::outcomeFor(reply), HttpRequestGuard::TlsFailed);
    QVERIFY2(!capture.sawDeviceNotOpen(), qPrintable(capture.joined()));

    reply->deleteLater();
}

// End to end through cancel(): cancel() disconnects its own finished()
// receiver by name; the guard is the receiver it cannot see.
void TstOverpassClient::cancelDoesNotMakeTheGuardReadAClosedDevice()
{
    NetworkAccess net(QStringLiteral("ua/1"), QString());
    net.setNetworkAllowed(true);
    OverpassClient client(&net);
    QSignalSpy failedSpy(&client, SIGNAL(failed(QueryKey, OverpassClient::ErrorClass, int)));
    TST_VERIFY_SPY(failedSpy);

    QVERIFY(client.request(QStringLiteral("g:1:2:r1000"), berlinBox()));
    QVERIFY(client.busy());

    MessageCapture capture;
    client.cancel();
    QVERIFY2(!capture.sawDeviceNotOpen(), qPrintable(capture.joined()));
    // cancel() reached the guard: a plain reply->abort() could not have
    // produced abortWith()'s log line.
    QVERIFY2(capture.sawGuardAbort(HttpRequestGuard::Aborted), qPrintable(capture.joined()));

    // The silence contract still holds.
    QVERIFY(!client.busy());
    QTest::qWait(50);
    QCOMPARE(failedSpy.count(), 0);
}

// The other NetworkAccess call site: abortAll() (shutdown or proxy-auth
// challenge). The reply is still reported as Cancelled; this adds that no
// guard read a closed device on the way.
void TstOverpassClient::aNetworkAbortDoesNotMakeTheGuardReadAClosedDevice()
{
    NetworkAccess net(QStringLiteral("ua/1"), QString());
    net.setNetworkAllowed(true);
    OverpassClient client(&net);
    QSignalSpy failedSpy(&client, SIGNAL(failed(QueryKey, OverpassClient::ErrorClass, int)));
    TST_VERIFY_SPY(failedSpy);

    QVERIFY(client.request(QStringLiteral("g:1:2:r1000"), berlinBox()));

    MessageCapture capture;
    net.abortAll();
    QVERIFY2(!capture.sawDeviceNotOpen(), qPrintable(capture.joined()));
    // abortAll() went through the guard.
    QVERIFY2(capture.sawGuardAbort(HttpRequestGuard::Aborted), qPrintable(capture.joined()));

    QVERIFY(failedSpy.count() == 1 || failedSpy.wait(2000));
    QCOMPARE(failedSpy.count(), 1);
    const QList<QVariant> args = failedSpy.takeFirst();
    QCOMPARE(args.at(1).value<OverpassClient::ErrorClass>(), OverpassClient::Cancelled);
    QVERIFY(!client.busy());
}

QTEST_MAIN(TstOverpassClient)
#include "tst_overpassclient.moc"
