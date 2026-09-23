#include <QtTest>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkProxy>
#include <QNetworkRequest>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QAuthenticator>

#include <QMetaMethod>
#include <QMetaObject>

#include "HttpRequestGuard.h"
#include "support/LogCapture.h"
#include "support/TestWiring.h"

using TestLog::LogCapture;

// HttpRequestGuard: the response size cap, the total deadline, status and
// content-type checks, and 3xx treated as an error rather than followed.
//
// A QTcpServer on 127.0.0.1 produces each pathological response, fetched by a
// bare QNetworkAccessManager (the guard is independent of NetworkPolicy).
// No real host is contacted; one case resolves the reserved, never-resolving
// name `sailtoilet.invalid` with no proxy.
//
// The abort cases check two properties:
//   (a) the guard never reads a closed device: abort() closes the device and
//       then emits finished() synchronously, and drain()'s !isOpen() check
//       stops a Pending guard reading it (the evidence is a Qt warning, so
//       LogCapture records every category);
//   (b) every abort site in src/ goes through HttpRequestGuard::abortReply(),
//       which latches the outcome before the close.

class TestHttpServer : public QTcpServer
{
    Q_OBJECT
public:
    enum Mode {
        FixedResponse,      // headers + body, then close
        NoLengthFlood,      // headers with no Content-Length, then megabytes
        FloodThenStall,     // same flood, but the connection is never closed
        HugeContentLength,  // headers claiming 99999999 bytes, then a trickle
        Trickle             // headers, then one byte every 200 ms forever
    };

    explicit TestHttpServer(QObject *parent = nullptr)
        : QTcpServer(parent), mode(FixedResponse), floodBytes(0) {}

    Mode mode;
    QByteArray headers;     // full status line + headers, ending in a blank line
    QByteArray body;
    qint64 floodBytes;

    QUrl url() const
    {
        return QUrl(QStringLiteral("http://127.0.0.1:%1/x").arg(serverPort()));
    }

protected:
    void incomingConnection(qintptr handle) override
    {
        QTcpSocket *socket = new QTcpSocket(this);
        socket->setSocketDescriptor(handle);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
            if (!socket->property("served").toBool()
                && socket->peek(65536).contains("\r\n\r\n")) {
                socket->setProperty("served", true);
                serve(socket);
            }
        });
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    }

private:
    void serve(QTcpSocket *socket)
    {
        socket->write(headers);
        switch (mode) {
        case FixedResponse:
            socket->write(body);
            socket->flush();
            socket->disconnectFromHost();
            break;
        case FloodThenStall:
        case NoLengthFlood: {
            // 3 MiB in 64 KiB chunks, connection-close delimited so there is
            // no Content-Length for the guard to short-circuit on: the abort
            // has to come from the readyRead byte accounting.
            const QByteArray chunk(64 * 1024, 'a');
            qint64 written = 0;
            while (written < floodBytes && socket->state() == QAbstractSocket::ConnectedState) {
                socket->write(chunk);
                socket->flush();
                written += chunk.size();
            }
            if (mode == NoLengthFlood) {
                socket->disconnectFromHost();
            }
            // FloodThenStall: deliberately no close and nothing further. The
            // reply can only end because the guard ended it.
            break;
        }
        case HugeContentLength:
            socket->write(QByteArray(16, 'a'));
            socket->flush();
            // Deliberately no close: the guard must abort on the header
            // alone, before the body arrives.
            break;
        case Trickle: {
            QTimer *timer = new QTimer(socket);
            connect(timer, &QTimer::timeout, socket, [socket]() {
                if (socket->state() == QAbstractSocket::ConnectedState) {
                    socket->write("a");
                    socket->flush();
                }
            });
            timer->start(200);
            break;
        }
        }
    }
};

class TstHttpGuard : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { TST_INSTALL_WIRING_MESSAGE_HANDLER(); }
    void init();
    void cleanup();

    void threeMegabytesInChunksIsAbortedTooLarge();
    void floodThenStallIsAbortedTooLargePromptly();
    void oversizeContentLengthIsAbortedBeforeTheBody();
    void trickleIsAbortedAtTheDeadline();
    void deadlineIsTotalNotPerChunk();
    void textHtmlIsBadContentType();
    void jsonWithCharsetIsAccepted();
    void jpegOnTheTileChannelIsRejected();
    void pngWithParametersOnTheTileChannelIsAccepted();
    void redirectsAreNotFollowed_data();
    void redirectsAreNotFollowed();
    void nonOkStatusIsBadStatus();
    void readBufferSizeIsBounded();
    void outcomeForIsPendingWithoutAGuard();
    void wiringPinsAreLoadBearing();

    // --- HostReach: did the request ever leave the device ----------------
    void hostReachIsPendingWithoutAGuardOrBeforeTheEnd();
    void reachedAndNeverReachedTransportErrorsClassifyOppositely();
    void hostReachIsLatchedBeforeTheAbortCloses();
    void theThreeNewSymbolsAreNotMetaMethods();

    // --- aborting a guarded reply ---------------------------------------
    // (b) each abort site in src/, in its own call shape.
    void abortAllShapeIsGuardOwned();
    void sslErrorsShapeKeepsTheTlsFailedClassification();
    void authenticationChallengeShapeAbortsFromInsideAQtEmission();
    void overpassCancelShapeDisconnectsItsOwnReceiverFirst();
    void tileEnterOutageShapeDisconnectsEveryOwnReceiverFirst();
    void tileCancelAllShapeAbortsSeveralRepliesInOneLoop();
    // (a) a raw abort that bypasses the guard.
    void rawAbortBypassingTheGuardNeverReadsAClosedDevice();
    // The counterpart: a normally finished reply is still drained.
    void shortBodyFirstSeenAtFinishedIsStillDrained();
    // abortReply()'s stated edge cases.
    void abortReplyIsIdempotentAndKeepsTheFirstOutcome();
    void abortReplyOnAFinishedReplyKeepsItsClassification();
    void abortReplyIsSafeOnAnUnguardedReplyAndOnNull();

private:
    QNetworkAccessManager *m_nam;
    TestHttpServer *m_server;

    QNetworkReply *fetch(NetworkPolicy::Channel channel, qint64 maxBytes, int timeoutMs)
    {
        QNetworkRequest request(m_server->url());
        QNetworkReply *reply = m_nam->get(request);
        HttpRequestGuard::attach(reply, channel, maxBytes, timeoutMs);
        return reply;
    }

    static HttpRequestGuard::Outcome await(QNetworkReply *reply, int ms = 8000)
    {
        QSignalSpy spy(reply, SIGNAL(finished()));
        TST_VERIFY_SPY(spy);
        spy.wait(ms);
        return HttpRequestGuard::outcomeFor(reply);
    }

    // Waits for the response headers only, so a test can abort a live reply
    // before any body arrives. It checks the state as well as the signal,
    // because when several replies are awaited in a loop the signal may have
    // fired before the spy existed.
    static void awaitHeaders(QNetworkReply *reply, int ms = 8000)
    {
        QSignalSpy spy(reply, SIGNAL(metaDataChanged()));
        TST_VERIFY_SPY(spy);
        QElapsedTimer waited;
        waited.start();
        while (spy.isEmpty()
               && !reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).isValid()
               && !reply->isFinished()
               && waited.elapsed() < ms) {
            spy.wait(50);
        }
    }

    // The allowlist for the abort cases. Deliberately short: anything else,
    // above all Qt's "QIODevice::read (QNetworkReply): device not open",
    // fails the test.
    static void allowTheAbortLine(LogCapture &capture)
    {
        capture.allow("sailtoilet.net", "HttpRequestGuard: aborting reply, outcome=",
                      "abortWith()'s own MIT-LOG-01 line (enum + byte count, no URL). "
                      "It is EXPECTED on every abort path these cases drive, and each "
                      "case asserts its presence or absence positively rather than "
                      "leaving it to this entry.");
    }

    // What every abort shape must satisfy, with the read-after-close check
    // stated twice: by Qt's exact wording and by the allowlist, so the check
    // does not depend on Qt keeping the same sentence.
    static void assertAbortedCleanly(QNetworkReply *reply,
                                     HttpRequestGuard::Outcome expected,
                                     const LogCapture &capture)
    {
        QCOMPARE(HttpRequestGuard::outcomeFor(reply), expected);
        QVERIFY(HttpRequestGuard::bodyFor(reply).isEmpty());
        QCOMPARE(capture.countContaining(QLatin1String("QIODevice::read")), 0);
        QCOMPARE(capture.countContaining(QLatin1String("device not open")), 0);
        TST_VERIFY_NO_UNEXPECTED_LOG(capture);
    }

    static QByteArray headers(const char *status, const char *contentType,
                              int contentLength = -1)
    {
        QByteArray h = QByteArray("HTTP/1.1 ") + status + "\r\n";
        if (contentType) {
            h += QByteArray("Content-Type: ") + contentType + "\r\n";
        }
        if (contentLength >= 0) {
            h += "Content-Length: " + QByteArray::number(contentLength) + "\r\n";
        }
        h += "\r\n";
        return h;
    }
};

void TstHttpGuard::init()
{
    m_nam = new QNetworkAccessManager(this);
    m_server = new TestHttpServer(this);
    QVERIFY(m_server->listen(QHostAddress::LocalHost, 0));
}

void TstHttpGuard::cleanup()
{
    delete m_server;
    m_server = nullptr;
    delete m_nam;
    m_nam = nullptr;
}

// ------------------------------------------------------------- size cap --

void TstHttpGuard::threeMegabytesInChunksIsAbortedTooLarge()
{
    // No Content-Length: only counting the bytes the guard drains can stop
    // this. (The count is taken after Qt's transparent gzip inflation, so a
    // small compressed body that expands past the cap is caught here too.)
    m_server->mode = TestHttpServer::NoLengthFlood;
    m_server->headers = headers("200 OK", "application/json");
    m_server->floodBytes = 3 * 1024 * 1024;

    QElapsedTimer elapsed;
    elapsed.start();
    QNetworkReply *reply = fetch(NetworkPolicy::OverpassChannel, 2 * 1024 * 1024, 8000);
    QCOMPARE(await(reply), HttpRequestGuard::TooLarge);
    QCOMPARE(reply->error(), QNetworkReply::OperationCanceledError);
    // Promptly, not at the deadline: if the body were left in the reply's
    // buffer the socket would stall at setReadBufferSize() and the reply
    // would die of the deadline as TimedOut instead of TooLarge.
    QVERIFY2(elapsed.elapsed() < 4000, qPrintable(QString::number(elapsed.elapsed())));
    // The body is discarded: a consumer of a TooLarge reply gets nothing.
    HttpRequestGuard *guard = reply->findChild<HttpRequestGuard *>();
    QVERIFY(guard);
    QVERIFY(guard->bytesReceived() > 2 * 1024 * 1024);
    QVERIFY(guard->body().isEmpty());
    QVERIFY(HttpRequestGuard::bodyFor(reply).isEmpty());
    reply->deleteLater();
}

void TstHttpGuard::floodThenStallIsAbortedTooLargePromptly()
{
    // A server that pushes past the cap and then stops without closing must
    // be cut off on the byte count; a TimedOut here means the cap is not
    // enforced.
    m_server->mode = TestHttpServer::FloodThenStall;
    m_server->headers = headers("200 OK", "application/json");
    m_server->floodBytes = 3 * 1024 * 1024;

    QElapsedTimer elapsed;
    elapsed.start();
    QNetworkReply *reply = fetch(NetworkPolicy::OverpassChannel, 2 * 1024 * 1024, 8000);
    QCOMPARE(await(reply), HttpRequestGuard::TooLarge);
    QVERIFY2(elapsed.elapsed() < 4000, qPrintable(QString::number(elapsed.elapsed())));
    reply->deleteLater();
}

void TstHttpGuard::oversizeContentLengthIsAbortedBeforeTheBody()
{
    m_server->mode = TestHttpServer::HugeContentLength;
    m_server->headers = headers("200 OK", "application/json", 99999999);

    QNetworkReply *reply = fetch(NetworkPolicy::OverpassChannel, 2 * 1024 * 1024, 8000);
    QCOMPARE(await(reply), HttpRequestGuard::TooLarge);
    HttpRequestGuard *guard = reply->findChild<HttpRequestGuard *>();
    QVERIFY(guard);
    // Aborted on the header, so essentially nothing was read.
    QVERIFY(guard->bytesReceived() < 1024);
    reply->deleteLater();
}

// ------------------------------------------------------------- deadline --

void TstHttpGuard::trickleIsAbortedAtTheDeadline()
{
    // One byte every 200 ms, forever. An inactivity timeout (such as
    // QNetworkRequest::setTransferTimeout, not available on Qt 5.6) would
    // never fire here.
    m_server->mode = TestHttpServer::Trickle;
    m_server->headers = headers("200 OK", "application/json");

    QElapsedTimer elapsed;
    elapsed.start();
    QNetworkReply *reply = fetch(NetworkPolicy::OverpassChannel, 2 * 1024 * 1024, 700);
    QCOMPARE(await(reply), HttpRequestGuard::TimedOut);
    QVERIFY(elapsed.elapsed() < 4000);
    reply->deleteLater();
}

void TstHttpGuard::deadlineIsTotalNotPerChunk()
{
    // Same server, a deadline shorter than the time the trickle would need
    // to deliver anything meaningful: the reply dies on schedule regardless
    // of how much data kept arriving.
    m_server->mode = TestHttpServer::Trickle;
    m_server->headers = headers("200 OK", "application/json");

    QElapsedTimer elapsed;
    elapsed.start();
    QNetworkReply *reply = fetch(NetworkPolicy::OverpassChannel, 2 * 1024 * 1024, 1200);
    QCOMPARE(await(reply), HttpRequestGuard::TimedOut);
    const qint64 took = elapsed.elapsed();
    QVERIFY2(took >= 1000, qPrintable(QString::number(took)));
    QVERIFY2(took < 4000, qPrintable(QString::number(took)));
    reply->deleteLater();
}

// ----------------------------------------------- status and content type --

void TstHttpGuard::textHtmlIsBadContentType()
{
    // The captive-portal case: HTTP 200 with a login page.
    m_server->mode = TestHttpServer::FixedResponse;
    m_server->body = QByteArray("<html><body>Sign in</body></html>");
    m_server->headers = headers("200 OK", "text/html; charset=utf-8", m_server->body.size());

    QNetworkReply *reply = fetch(NetworkPolicy::OverpassChannel, 2 * 1024 * 1024, 8000);
    QCOMPARE(await(reply), HttpRequestGuard::BadContentType);
    reply->deleteLater();
}

void TstHttpGuard::jsonWithCharsetIsAccepted()
{
    m_server->mode = TestHttpServer::FixedResponse;
    m_server->body = QByteArray("{\"elements\":[]}");
    m_server->headers = headers("200 OK", "application/json; charset=utf-8", m_server->body.size());

    QNetworkReply *reply = fetch(NetworkPolicy::OverpassChannel, 2 * 1024 * 1024, 8000);
    QCOMPARE(await(reply), HttpRequestGuard::Ok);
    // The guard drained the reply, so the body comes from bodyFor(), and
    // the reply's own buffer is empty by now.
    QCOMPARE(HttpRequestGuard::bodyFor(reply), m_server->body);
    QCOMPARE(reply->bytesAvailable(), qint64(0));
    reply->deleteLater();
}

void TstHttpGuard::jpegOnTheTileChannelIsRejected()
{
    m_server->mode = TestHttpServer::FixedResponse;
    m_server->body = QByteArray("\xFF\xD8\xFF\xE0not a png", 13);
    m_server->headers = headers("200 OK", "image/jpeg", m_server->body.size());

    QNetworkReply *reply = fetch(NetworkPolicy::TileChannel, 256 * 1024, 8000);
    QCOMPARE(await(reply), HttpRequestGuard::BadContentType);
    reply->deleteLater();

    // ...and JSON is not a tile either, even though it is fine on the other
    // channel: the acceptable type is per channel, not global.
    m_server->body = QByteArray("{}");
    m_server->headers = headers("200 OK", "application/json", m_server->body.size());
    QNetworkReply *reply2 = fetch(NetworkPolicy::TileChannel, 256 * 1024, 8000);
    QCOMPARE(await(reply2), HttpRequestGuard::BadContentType);
    reply2->deleteLater();
}

void TstHttpGuard::pngWithParametersOnTheTileChannelIsAccepted()
{
    m_server->mode = TestHttpServer::FixedResponse;
    m_server->body = QByteArray("\x89PNG\r\n\x1A\n", 8);
    m_server->headers = headers("200 OK", "image/png;charset=binary", m_server->body.size());

    QNetworkReply *reply = fetch(NetworkPolicy::TileChannel, 256 * 1024, 8000);
    QCOMPARE(await(reply), HttpRequestGuard::Ok);
    reply->deleteLater();
}

// ------------------------------------------------------------ redirects --

void TstHttpGuard::redirectsAreNotFollowed_data()
{
    QTest::addColumn<QByteArray>("status");
    QTest::newRow("301") << QByteArray("301 Moved Permanently");
    QTest::newRow("302") << QByteArray("302 Found");
    QTest::newRow("307") << QByteArray("307 Temporary Redirect");
    QTest::newRow("308") << QByteArray("308 Permanent Redirect");
}

void TstHttpGuard::redirectsAreNotFollowed()
{
    QFETCH(QByteArray, status);
    m_server->mode = TestHttpServer::FixedResponse;
    m_server->body = QByteArray();
    m_server->headers = QByteArray("HTTP/1.1 ") + status + "\r\n"
                        + "Location: https://evil.example/somewhere\r\n"
                        + "Content-Type: application/json\r\n"
                        + "Content-Length: 0\r\n\r\n";

    QNetworkReply *reply = fetch(NetworkPolicy::OverpassChannel, 2 * 1024 * 1024, 8000);
    QCOMPARE(await(reply), HttpRequestGuard::Redirected);
    // Nothing was fetched from the Location: the request that was made is
    // still the one we asked for.
    QCOMPARE(reply->url().host(), QStringLiteral("127.0.0.1"));
    reply->deleteLater();
}

void TstHttpGuard::nonOkStatusIsBadStatus()
{
    m_server->mode = TestHttpServer::FixedResponse;
    m_server->body = QByteArray("Too Many Requests");
    m_server->headers = QByteArray("HTTP/1.1 429 Too Many Requests\r\n"
                                   "Retry-After: 42\r\n"
                                   "Content-Type: application/json\r\n"
                                   "Content-Length: 17\r\n\r\n");

    QNetworkReply *reply = fetch(NetworkPolicy::OverpassChannel, 2 * 1024 * 1024, 8000);
    QCOMPARE(await(reply), HttpRequestGuard::BadStatus);
    QCOMPARE(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), 429);
    QCOMPARE(reply->rawHeader("Retry-After"), QByteArray("42"));
    reply->deleteLater();
}

// -------------------------------------------------------------- details --

void TstHttpGuard::readBufferSizeIsBounded()
{
    // Qt may never buffer an unbounded amount while we decide whether to
    // abort.
    m_server->mode = TestHttpServer::FixedResponse;
    m_server->body = QByteArray("{}");
    m_server->headers = headers("200 OK", "application/json", 2);

    QNetworkReply *reply = fetch(NetworkPolicy::TileChannel, 256 * 1024, 8000);
    QCOMPARE(reply->readBufferSize(), qint64(256 * 1024 + 64 * 1024));
    await(reply);
    reply->deleteLater();
}

void TstHttpGuard::outcomeForIsPendingWithoutAGuard()
{
    QCOMPARE(HttpRequestGuard::outcomeFor(nullptr), HttpRequestGuard::Pending);

    m_server->mode = TestHttpServer::FixedResponse;
    m_server->body = QByteArray("{}");
    m_server->headers = headers("200 OK", "application/json", 2);
    QNetworkReply *bare = m_nam->get(QNetworkRequest(m_server->url()));
    QCOMPARE(HttpRequestGuard::outcomeFor(bare), HttpRequestGuard::Pending);
    QSignalSpy spy(bare, SIGNAL(finished()));
    TST_VERIFY_SPY(spy);
    spy.wait(8000);
    QCOMPARE(HttpRequestGuard::outcomeFor(bare), HttpRequestGuard::Pending);

    // attach() is idempotent: a second call returns the same guard rather
    // than double-counting bytes or starting a second deadline.
    QNetworkReply *guarded = fetch(NetworkPolicy::OverpassChannel, 4096, 8000);
    HttpRequestGuard *first = HttpRequestGuard::attach(guarded, NetworkPolicy::OverpassChannel,
                                                       4096, 8000);
    HttpRequestGuard *second = HttpRequestGuard::attach(guarded, NetworkPolicy::OverpassChannel,
                                                        4096, 8000);
    QCOMPARE(first, second);
    await(guarded);
    bare->deleteLater();
    guarded->deleteLater();
}

// The guard's five slots are connected by name in its constructor, so a
// rename would silently disable a check. They must also stay private.
void TstHttpGuard::wiringPinsAreLoadBearing()
{
    const QMetaObject *mo = &HttpRequestGuard::staticMetaObject;

    const char *const wiredSlots[] = {
        "onMetaDataChanged()",
        "onReadyRead()",
        "onFinished()",
        "onSslErrors()",
        "onDeadline()"
    };

    for (int i = 0; i < 5; ++i) {
        const int index = mo->indexOfSlot(wiredSlots[i]);
        QVERIFY2(index >= 0, wiredSlots[i]);
        QCOMPARE(mo->method(index).access(), QMetaMethod::Private);
    }
}

// A guarded reply is aborted only through the guard, and the guard never
// reads a closed device.
//
// (b) Each abort site in its own call shape: no QIODevice::read warning, the
// expected Outcome, an empty body, and nothing else in the log.
//
//   NetworkAccess::abortAll()                 -> Aborted
//   NetworkAccess sslErrors lambda            -> TlsFailed
//   NetworkAccess::onAuthenticationRequired() -> Aborted
//   OverpassClient::cancel()                  -> Aborted
//   TileLoader::enterOutage()                 -> Aborted
//   TileLoader::cancelAll()                   -> Aborted

// NetworkAccess::abortAll(). Aborted mid-transfer after the guard has already
// drained bytes: the partial body must be dropped.
void TstHttpGuard::abortAllShapeIsGuardOwned()
{
    LogCapture capture;
    allowTheAbortLine(capture);

    // A cap well above what the server sends, so only our abort can end this
    // reply.
    m_server->mode = TestHttpServer::FloodThenStall;
    m_server->headers = headers("200 OK", "application/json");
    m_server->floodBytes = 512 * 1024;

    QNetworkReply *reply = fetch(NetworkPolicy::OverpassChannel, 8 * 1024 * 1024, 8000);
    HttpRequestGuard *guard = reply->findChild<HttpRequestGuard *>();
    QVERIFY(guard);
    QTRY_VERIFY(guard->bytesReceived() > 0);
    QVERIFY(!guard->body().isEmpty());          // there IS a partial body to lose

    // abortAll() iterates a snapshot and calls this on each live reply.
    HttpRequestGuard::abortReply(reply);

    // abort() emits finished() synchronously, so the outcome is already
    // latched here with no event loop in between.
    assertAbortedCleanly(reply, HttpRequestGuard::Aborted, capture);
    QVERIFY(guard->body().isEmpty());
    QCOMPARE(capture.countContaining(QLatin1String("aborting reply, outcome=")), 1);
    reply->deleteLater();
}

// The sslErrors lambda, the one site that passes a non-default outcome. Qt
// records OperationCanceledError either way, so only the TlsFailed argument,
// latched before the close, keeps the TLS classification.
void TstHttpGuard::sslErrorsShapeKeepsTheTlsFailedClassification()
{
    LogCapture capture;
    allowTheAbortLine(capture);

    m_server->mode = TestHttpServer::Trickle;
    m_server->headers = headers("200 OK", "application/json");

    QNetworkReply *reply = fetch(NetworkPolicy::OverpassChannel, 2 * 1024 * 1024, 8000);
    awaitHeaders(reply);
    QVERIFY(reply->isRunning());
    HttpRequestGuard::abortReply(reply, HttpRequestGuard::TlsFailed);

    assertAbortedCleanly(reply, HttpRequestGuard::TlsFailed, capture);
    // Qt says "cancelled", the guard says "TLS". Drop the argument at the call
    // site and this flips to Aborted.
    QCOMPARE(reply->error(), QNetworkReply::OperationCanceledError);
    reply->deleteLater();
}

// NetworkAccess::onAuthenticationRequired(), driven through QNAM's real
// signal, so the abort happens inside Qt's handling of the 401. The
// challenge is never answered.
void TstHttpGuard::authenticationChallengeShapeAbortsFromInsideAQtEmission()
{
    LogCapture capture;
    allowTheAbortLine(capture);

    m_server->mode = TestHttpServer::FixedResponse;
    m_server->body = QByteArray();
    m_server->headers = QByteArray("HTTP/1.1 401 Unauthorized\r\n"
                                   "WWW-Authenticate: Basic realm=\"sailtoilet\"\r\n"
                                   "Content-Type: application/json\r\n"
                                   "Content-Length: 0\r\n\r\n");

    QNetworkReply *reply = fetch(NetworkPolicy::OverpassChannel, 2 * 1024 * 1024, 8000);
    int challenges = 0;
    // Pointer-to-member connect, not by name.
    QVERIFY(connect(m_nam, &QNetworkAccessManager::authenticationRequired, this,
                    [&challenges](QNetworkReply *challenged, QAuthenticator *) {
        ++challenges;
        if (challenged && challenged->isRunning()) {
            HttpRequestGuard::abortReply(challenged);
        }
    }));
    QSignalSpy finishedSpy(reply, SIGNAL(finished()));
    TST_VERIFY_SPY(finishedSpy);
    finishedSpy.wait(8000);

    QCOMPARE(challenges, 1);
    // The 401 never becomes the classification: the reply was aborted before
    // finished() could classify it.
    assertAbortedCleanly(reply, HttpRequestGuard::Aborted, capture);
    reply->deleteLater();
}

// OverpassClient::cancel(): it first disconnects its own finished() receiver
// by name, then aborts. That disconnect cannot reach the guard, a child of
// the reply. Our slot must not run, and the guard's must.
void TstHttpGuard::overpassCancelShapeDisconnectsItsOwnReceiverFirst()
{
    LogCapture capture;
    allowTheAbortLine(capture);

    m_server->mode = TestHttpServer::Trickle;
    m_server->headers = headers("200 OK", "application/json");

    QNetworkReply *reply = fetch(NetworkPolicy::OverpassChannel, 2 * 1024 * 1024, 8000);
    int ourFinishedCalls = 0;
    QMetaObject::Connection ours =
        connect(reply, &QNetworkReply::finished, this, [&ourFinishedCalls]() {
            ++ourFinishedCalls;
        });
    QVERIFY(ours);
    awaitHeaders(reply);

    QVERIFY(disconnect(ours));          // "our receiver is gone"
    HttpRequestGuard::abortReply(reply);

    QCOMPARE(ourFinishedCalls, 0);      // ...and it really was
    assertAbortedCleanly(reply, HttpRequestGuard::Aborted, capture);
    // The guard ran anyway: it is the second, invisible receiver.
    QCOMPARE(capture.countContaining(QLatin1String("aborting reply, outcome=")), 1);
    reply->deleteLater();
}

// TileLoader::enterOutage(): reply->disconnect(this) drops every receiver
// this object owns, which still does not include the guard. The reply is
// deleteLater()'d straight after, taking the guard with it.
void TstHttpGuard::tileEnterOutageShapeDisconnectsEveryOwnReceiverFirst()
{
    LogCapture capture;
    allowTheAbortLine(capture);

    m_server->mode = TestHttpServer::Trickle;
    m_server->headers = headers("200 OK", "image/png");

    QNetworkReply *reply = fetch(NetworkPolicy::TileChannel, 256 * 1024, 8000);
    int ourFinishedCalls = 0;
    QVERIFY(connect(reply, &QNetworkReply::finished, this, [&ourFinishedCalls]() {
        ++ourFinishedCalls;
    }));
    awaitHeaders(reply);

    reply->disconnect(this);
    HttpRequestGuard::abortReply(reply);

    QCOMPARE(ourFinishedCalls, 0);
    assertAbortedCleanly(reply, HttpRequestGuard::Aborted, capture);
    reply->deleteLater();
    // The guard dies with the reply; this only runs the deletion.
    QTest::qWait(1);
}

// TileLoader::cancelAll(): several in-flight replies aborted in one loop.
// One abort's synchronous finished() must not disturb the others.
void TstHttpGuard::tileCancelAllShapeAbortsSeveralRepliesInOneLoop()
{
    LogCapture capture;
    allowTheAbortLine(capture);

    m_server->mode = TestHttpServer::Trickle;
    m_server->headers = headers("200 OK", "image/png");

    QList<QNetworkReply *> replies;
    for (int i = 0; i < 3; ++i) {
        QNetworkReply *reply = fetch(NetworkPolicy::TileChannel, 256 * 1024, 8000);
        QVERIFY(connect(reply, &QNetworkReply::finished, this, []() {}));
        replies << reply;
    }
    for (int i = 0; i < replies.size(); ++i) {
        awaitHeaders(replies.at(i));
    }

    for (int i = 0; i < replies.size(); ++i) {
        QNetworkReply *reply = replies.at(i);
        reply->disconnect(this);
        HttpRequestGuard::abortReply(reply);
    }

    for (int i = 0; i < replies.size(); ++i) {
        assertAbortedCleanly(replies.at(i), HttpRequestGuard::Aborted, capture);
    }
    QCOMPARE(capture.countContaining(QLatin1String("aborting reply, outcome=")), 3);
    for (int i = 0; i < replies.size(); ++i) {
        replies.at(i)->deleteLater();
    }
}

// (a) A raw reply->abort() that bypasses abortReply(): drain()'s !isOpen()
// check is the only thing preventing QIODevice's warning, and removing it
// fails this test on the capture.
void TstHttpGuard::rawAbortBypassingTheGuardNeverReadsAClosedDevice()
{
    LogCapture capture;
    // No allowlist entry: a raw abort never reaches abortWith(), so nothing
    // may be logged at all.

    m_server->mode = TestHttpServer::FloodThenStall;
    m_server->headers = headers("200 OK", "application/json");
    m_server->floodBytes = 512 * 1024;

    QNetworkReply *reply = fetch(NetworkPolicy::OverpassChannel, 8 * 1024 * 1024, 8000);
    HttpRequestGuard *guard = reply->findChild<HttpRequestGuard *>();
    QVERIFY(guard);
    QTRY_VERIFY(guard->bytesReceived() > 0);

    QVERIFY(reply->isOpen());
    reply->abort();                       // a raw abort, bypassing the guard
    QVERIFY(!reply->isOpen());            // ...and the device really is closed

    QCOMPARE(guard->outcome(), HttpRequestGuard::Aborted);
    QVERIFY(guard->body().isEmpty());
    QCOMPARE(capture.countContaining(QLatin1String("QIODevice::read")), 0);
    QCOMPARE(capture.countContaining(QLatin1String("device not open")), 0);
    QCOMPARE(capture.countContaining(QLatin1String("aborting reply, outcome=")), 0);
    TST_VERIFY_NO_UNEXPECTED_LOG(capture);
    reply->deleteLater();
}

// A normally finished reply is still open, so a short body first seen at
// finished() must still be drained. The guard is attached from inside the
// reply's own readyRead() emission (Qt 5 does not deliver that emission to
// it), so onFinished() is its first and only sight of the bytes.
void TstHttpGuard::shortBodyFirstSeenAtFinishedIsStillDrained()
{
    LogCapture capture;
    // Nothing may be logged on a clean, successful reply.

    m_server->mode = TestHttpServer::FixedResponse;
    m_server->body = QByteArray("{\"elements\":[{\"id\":42}]}");
    m_server->headers = headers("200 OK", "application/json; charset=utf-8",
                                m_server->body.size());

    QNetworkReply *reply = m_nam->get(QNetworkRequest(m_server->url()));
    bool attached = false;
    qint64 bufferedAtAttach = -1;
    QVERIFY(connect(reply, &QNetworkReply::readyRead, this,
                    [this, reply, &attached, &bufferedAtAttach]() {
        if (attached || reply->bytesAvailable() <= 0) {
            return;
        }
        bufferedAtAttach = reply->bytesAvailable();
        HttpRequestGuard::attach(reply, NetworkPolicy::OverpassChannel,
                                 2 * 1024 * 1024, 8000);
        attached = true;
    }));

    QCOMPARE(await(reply), HttpRequestGuard::Ok);

    QVERIFY(attached);
    // The whole body was already buffered when the guard attached. If Qt
    // ever split this response across two readyReads this fails loudly
    // rather than silently testing something else.
    QCOMPARE(bufferedAtAttach, qint64(m_server->body.size()));

    HttpRequestGuard *guard = reply->findChild<HttpRequestGuard *>();
    QVERIFY(guard);
    // Delete the drain() call from onFinished() and both of these read
    // 0 / empty.
    QCOMPARE(guard->bytesReceived(), qint64(m_server->body.size()));
    QCOMPARE(HttpRequestGuard::bodyFor(reply), m_server->body);
    QCOMPARE(reply->bytesAvailable(), qint64(0));   // the guard took them
    TST_VERIFY_NO_UNEXPECTED_LOG(capture);
    reply->deleteLater();
}

// abortReply()'s documented edge cases.

// A second abortReply() with a different outcome is a no-op. Two abort sites
// can fire on the same reply (a TLS failure during a shutdown abortAll).
void TstHttpGuard::abortReplyIsIdempotentAndKeepsTheFirstOutcome()
{
    LogCapture capture;
    allowTheAbortLine(capture);

    m_server->mode = TestHttpServer::Trickle;
    m_server->headers = headers("200 OK", "application/json");

    QNetworkReply *reply = fetch(NetworkPolicy::OverpassChannel, 2 * 1024 * 1024, 8000);
    awaitHeaders(reply);

    HttpRequestGuard::abortReply(reply, HttpRequestGuard::TlsFailed);
    HttpRequestGuard::abortReply(reply);                       // Aborted, second
    HttpRequestGuard::abortReply(reply, HttpRequestGuard::TimedOut);

    assertAbortedCleanly(reply, HttpRequestGuard::TlsFailed, capture);
    // One latch, one log line: the later calls did nothing at all.
    QCOMPARE(capture.countContaining(QLatin1String("aborting reply, outcome=")), 1);
    reply->deleteLater();
}

// Safe on an already-finished reply: OverpassClient::cancel() can race a
// reply that just finished, and its classification must survive.
void TstHttpGuard::abortReplyOnAFinishedReplyKeepsItsClassification()
{
    LogCapture capture;
    allowTheAbortLine(capture);

    m_server->mode = TestHttpServer::FixedResponse;
    m_server->body = QByteArray("<html>portal</html>");
    m_server->headers = headers("200 OK", "text/html", m_server->body.size());

    QNetworkReply *reply = fetch(NetworkPolicy::OverpassChannel, 2 * 1024 * 1024, 8000);
    QCOMPARE(await(reply), HttpRequestGuard::BadContentType);

    HttpRequestGuard::abortReply(reply);
    QCOMPARE(HttpRequestGuard::outcomeFor(reply), HttpRequestGuard::BadContentType);
    QCOMPARE(capture.countContaining(QLatin1String("aborting reply, outcome=")), 0);
    QCOMPARE(capture.countContaining(QLatin1String("QIODevice::read")), 0);
    QCOMPARE(capture.countContaining(QLatin1String("device not open")), 0);
    TST_VERIFY_NO_UNEXPECTED_LOG(capture);
    reply->deleteLater();
}

// Safe on an unguarded reply and on null. NetworkAccess::issue() always
// attaches, but abortReply() is a public static with a documented contract.
void TstHttpGuard::abortReplyIsSafeOnAnUnguardedReplyAndOnNull()
{
    LogCapture capture;

    HttpRequestGuard::abortReply(Q_NULLPTR);
    HttpRequestGuard::abortReply(Q_NULLPTR, HttpRequestGuard::TlsFailed);

    m_server->mode = TestHttpServer::Trickle;
    m_server->headers = headers("200 OK", "application/json");
    QNetworkReply *bare = m_nam->get(QNetworkRequest(m_server->url()));
    QSignalSpy metaSpy(bare, SIGNAL(metaDataChanged()));
    TST_VERIFY_SPY(metaSpy);
    metaSpy.wait(8000);

    HttpRequestGuard::abortReply(bare, HttpRequestGuard::TlsFailed);
    QVERIFY(!bare->isRunning());
    // No guard, so nowhere to record the outcome.
    QCOMPARE(HttpRequestGuard::outcomeFor(bare), HttpRequestGuard::Pending);
    QCOMPARE(capture.countContaining(QLatin1String("QIODevice::read")), 0);
    QCOMPARE(capture.countContaining(QLatin1String("device not open")), 0);
    TST_VERIFY_NO_UNEXPECTED_LOG(capture);
    bare->deleteLater();
}

// HostReach: Outcome says what we made of the answer; HostReach says whether
// the request ever reached anybody. These cases drive real replies.

void TstHttpGuard::hostReachIsPendingWithoutAGuardOrBeforeTheEnd()
{
    // Exactly outcomeFor()'s rule, stated the same way for the same reason.
    QCOMPARE(HttpRequestGuard::hostReachFor(nullptr), HttpRequestGuard::ReachPending);

    m_server->mode = TestHttpServer::FixedResponse;
    m_server->headers = headers("200 OK", "image/png", 3);
    m_server->body = QByteArray("abc");

    // No guard attached at all.
    QNetworkReply *bare = m_nam->get(QNetworkRequest(m_server->url()));
    QCOMPARE(HttpRequestGuard::hostReachFor(bare), HttpRequestGuard::ReachPending);
    QCOMPARE(HttpRequestGuard::outcomeFor(bare), HttpRequestGuard::Pending);

    // Guarded but still running.
    QNetworkReply *guarded = fetch(NetworkPolicy::TileChannel, 256 * 1024, 5000);
    QCOMPARE(HttpRequestGuard::hostReachFor(guarded), HttpRequestGuard::ReachPending);

    // Both are ReachPending, which is why readers test "== ReachNotSent" and
    // never "!= ReachAssumed".

    QCOMPARE(await(guarded), HttpRequestGuard::Ok);
    QCOMPARE(HttpRequestGuard::hostReachFor(guarded), HttpRequestGuard::ReachAssumed);
    bare->abort();
    delete bare;
    delete guarded;
}

// Same Outcome (TransportError), opposite reach: an unresolvable host
// (HostNotFoundError, never reached) versus a closed port on 127.0.0.1
// (ConnectionRefusedError, reached). The full ReachNotSent list is checked by
// tools/check-security-gates.sh.
void TstHttpGuard::reachedAndNeverReachedTransportErrorsClassifyOppositely()
{
    // ---- NEVER REACHED: no address was ever produced -------------------
    m_nam->setProxy(QNetworkProxy::NoProxy);
    QNetworkReply *unresolvable =
        m_nam->get(QNetworkRequest(QUrl(QStringLiteral("http://sailtoilet.invalid/tile.png"))));
    HttpRequestGuard::attach(unresolvable, NetworkPolicy::TileChannel, 256 * 1024, 8000);
    QCOMPARE(await(unresolvable), HttpRequestGuard::TransportError);
    QCOMPARE(unresolvable->error(), QNetworkReply::HostNotFoundError);
    QCOMPARE(HttpRequestGuard::hostReachFor(unresolvable), HttpRequestGuard::ReachNotSent);

    // ---- REACHED: a peer answered, and it said no ----------------------
    QTcpServer closed;
    QVERIFY(closed.listen(QHostAddress::LocalHost, 0));
    const quint16 deadPort = closed.serverPort();
    closed.close();
    QNetworkReply *refused = m_nam->get(QNetworkRequest(
        QUrl(QStringLiteral("http://127.0.0.1:%1/tile.png").arg(deadPort))));
    HttpRequestGuard::attach(refused, NetworkPolicy::TileChannel, 256 * 1024, 8000);
    QCOMPARE(await(refused), HttpRequestGuard::TransportError);
    QCOMPARE(refused->error(), QNetworkReply::ConnectionRefusedError);
    QCOMPARE(HttpRequestGuard::hostReachFor(refused), HttpRequestGuard::ReachAssumed);

    // Same Outcome, opposite reach: TileLoader marks the link lost only on
    // ReachNotSent.

    delete unresolvable;
    delete refused;
}

// abortWith() latches the reach before abort() overwrites error() with
// OperationCanceledError, so the guard reports the reach it saw first.
void TstHttpGuard::hostReachIsLatchedBeforeTheAbortCloses()
{
    LogCapture capture;
    allowTheAbortLine(capture);

    m_server->mode = TestHttpServer::Trickle;
    m_server->headers = headers("200 OK", "image/png");
    QNetworkReply *reply = fetch(NetworkPolicy::TileChannel, 256 * 1024, 8000);
    awaitHeaders(reply);

    HttpRequestGuard::abortReply(reply);
    QCOMPARE(HttpRequestGuard::outcomeFor(reply), HttpRequestGuard::Aborted);

    // The reply itself now says OperationCanceledError, which a call-site
    // classifier would wrongly have read.
    QCOMPARE(reply->error(), QNetworkReply::OperationCanceledError);

    // The guard's answer was taken before that: the reply was running with
    // error() == NoError, so the default ReachAssumed applies.
    QCOMPARE(HttpRequestGuard::hostReachFor(reply), HttpRequestGuard::ReachAssumed);

    // Idempotent: a second abort cannot re-latch either axis.
    HttpRequestGuard::abortReply(reply, HttpRequestGuard::TlsFailed);
    QCOMPARE(HttpRequestGuard::outcomeFor(reply), HttpRequestGuard::Aborted);
    QCOMPARE(HttpRequestGuard::hostReachFor(reply), HttpRequestGuard::ReachAssumed);

    assertAbortedCleanly(reply, HttpRequestGuard::Aborted, capture);
    delete reply;
}

// hostReachFor() and friends are not slots, Q_INVOKABLEs or properties, so
// none reaches the meta-object. Q_ENUM(HostReach) adds an enumerator, not a
// method.
void TstHttpGuard::theThreeNewSymbolsAreNotMetaMethods()
{
    const QMetaObject *mo = &HttpRequestGuard::staticMetaObject;
    QVERIFY(mo->indexOfMethod("hostReachFor(QNetworkReply*)") < 0);
    QVERIFY(mo->indexOfMethod("hostReach()") < 0);
    QVERIFY(mo->indexOfMethod("outcomeFor(QNetworkReply*)") < 0);

    // Both enums are present as enumerators and neither added a method.
    QVERIFY(mo->indexOfEnumerator("HostReach") >= 0);
    QVERIFY(mo->indexOfEnumerator("Outcome") >= 0);
    const QMetaEnum reach = mo->enumerator(mo->indexOfEnumerator("HostReach"));
    QCOMPARE(reach.keyCount(), 3);
    QCOMPARE(reach.value(0), int(HttpRequestGuard::ReachPending));
    QCOMPARE(QByteArray(reach.key(0)), QByteArray("ReachPending"));
    QCOMPARE(QByteArray(reach.key(1)), QByteArray("ReachNotSent"));
    QCOMPARE(QByteArray(reach.key(2)), QByteArray("ReachAssumed"));

    // Outcome's ten enumerator names, in order: logs record the numeric
    // value, so an insertion, reorder or explicit initialiser would make
    // every captured log misleading.
    const QMetaEnum outcome = mo->enumerator(mo->indexOfEnumerator("Outcome"));
    const char *const expected[10] = {
        "Pending", "Ok", "TooLarge", "TimedOut", "BadStatus",
        "BadContentType", "Redirected", "TlsFailed", "Aborted", "TransportError"
    };
    QCOMPARE(outcome.keyCount(), 10);
    for (int i = 0; i < 10; ++i) {
        QCOMPARE(QByteArray(outcome.key(i)), QByteArray(expected[i]));
        QCOMPARE(outcome.value(i), i);
    }

}

QTEST_MAIN(TstHttpGuard)
#include "tst_httpguard.moc"
