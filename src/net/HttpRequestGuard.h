#ifndef SAILTOILET_HTTPREQUESTGUARD_H
#define SAILTOILET_HTTPREQUESTGUARD_H

// Portions of this file are derived from harbour-sailtide
// (src/net/HttpRequestGuard.{h,cpp}), MIT licensed. Retained per CON-05.
//
// HttpRequestGuard: the limits every reply must obey, on the Qt 5.6 API.
//
//   Size cap. The guard drains the reply on every readyRead() into its own
//   buffer and counts bytes actually delivered, i.e. after transparent
//   gzip/deflate inflation, so a small compressed body that inflates past the
//   cap is stopped. Draining matters: bytes left in the reply fill its read
//   buffer, Qt stops reading and readyRead() stops firing. A Content-Length
//   already over the cap aborts on metaDataChanged() before any body is read.
//   Consumers must read the body with bodyFor(reply), not reply->readAll().
//   A non-Ok outcome has no body.
//
//   Total deadline. One single-shot QTimer started at attach() (Overpass
//   60 s, tile 15 s) that readyRead() does not reset, so a trickling server
//   cannot hold a slot forever. setTransferTimeout is Qt 5.15 only, and is
//   an inactivity timeout anyway.
//
//   On finished: status must be 200; any 3xx is Redirected (redirects are
//   never followed). Content-Type must start with "application/json" on the
//   Overpass channel, or be "image/png" (ignoring parameters) on the tile
//   channel, so a captive portal's HTML page is BadContentType.
//
// Ownership: the guard is a child of the reply, so it dies with it;
// outcomeFor() finds it through the child list.
//
// NetworkAccess::issue() attaches the guard without the caller seeing it,
// and QNetworkReply::abort() emits finished() synchronously after closing
// the device. So every consumer must abort with
// HttpRequestGuard::abortReply(reply), not reply->abort(): only that sets
// the guard's outcome before the close and keeps the classification.

#include <QByteArray>
#include <QObject>
#include <QtGlobal>

#include "NetworkPolicy.h"

class QNetworkReply;
class QTimer;

class HttpRequestGuard : public QObject
{
    Q_OBJECT
public:
    enum Outcome {
        Pending,           // still running, or no guard attached
        Ok,
        TooLarge,
        TimedOut,
        BadStatus,
        BadContentType,
        Redirected,
        TlsFailed,
        Aborted,           // cancelled by us (cancel(), foreground gate)
        TransportError
    };
    Q_ENUM(Outcome)

    // Whether the request ever reached a peer, independent of Outcome (which
    // says what was made of the answer). Outcome's values and their order are
    // fixed because logs record them numerically, hence a separate enum.
    enum HostReach {
        ReachPending  = 0,  // no guard, or the reply has not finished
        ReachNotSent  = 1,  // PROVEN local failure: the request cannot have left
        ReachAssumed  = 2   // reached a peer, or cannot be proven otherwise
    };
    Q_ENUM(HostReach)

    // Attaches to a live reply. Returns the guard (owned by the reply).
    static HttpRequestGuard *attach(QNetworkReply *reply, NetworkPolicy::Channel channel,
                                    qint64 maxBytes, int timeoutMs);

    // Pending when the reply is null, still running, or carries no guard.
    static Outcome outcomeFor(QNetworkReply *reply);

    // Pending when the reply is null, still running, or carries no guard.
    // Callers must use this rather than reply->error(): on the abort path
    // abort() has already overwritten error() with OperationCanceledError.
    static HostReach hostReachFor(QNetworkReply *reply);

    // The body a consumer should read, INSTEAD of reply->readAll(): the guard
    // drains the reply as it arrives, so by finished() the reply's own buffer
    // is empty and only the guard holds the bytes. Empty unless the outcome is
    // Ok. Falls back to reply->readAll() when no guard is attached.
    static QByteArray bodyFor(QNetworkReply *reply);

    // The way to abort a guarded reply. Sets the guard's outcome before
    // calling abort(), so the synchronous finished() sees the final value.
    // Safe on an unguarded or already-finished reply; idempotent, so a
    // second call with a different outcome is a no-op.
    static void abortReply(QNetworkReply *reply, Outcome outcome = Aborted);

    Outcome outcome() const { return m_outcome; }
    HostReach hostReach() const { return m_hostReach; }
    qint64  bytesReceived() const { return m_bytesReceived; }
    const QByteArray &body() const { return m_body; }

signals:
    // Emitted only from abortWith(): at most once per reply, and not at all
    // for a reply that finishes on its own or is aborted bypassing
    // abortReply(). So outcome() == Aborted does not imply it fired. Nothing
    // connects to it today; consumers read outcome() after finished().
    void aborted(HttpRequestGuard::Outcome outcome);

private slots:
    void onMetaDataChanged();
    void onReadyRead();
    void onFinished();
    void onDeadline();
    void onSslErrors();

private:
    HttpRequestGuard(QNetworkReply *reply, NetworkPolicy::Channel channel,
                     qint64 maxBytes, int timeoutMs);

    void abortWith(Outcome outcome);
    void drain();
    Outcome classifyFinished();
    bool contentTypeAcceptable() const;

    QNetworkReply *m_reply;
    NetworkPolicy::Channel m_channel;
    qint64 m_maxBytes;
    // Bytes drained by the guard; excludes whatever Qt still had buffered
    // at a foreign abort. An undercount is safe: non-Ok outcomes drop the body.
    qint64 m_bytesReceived;
    QByteArray m_body;
    QTimer *m_deadline;
    Outcome m_outcome;
    // Written only where m_outcome is written, in the same block and under
    // the same idempotence guard, so the two can never disagree.
    HostReach m_hostReach;
};

#endif // SAILTOILET_HTTPREQUESTGUARD_H
