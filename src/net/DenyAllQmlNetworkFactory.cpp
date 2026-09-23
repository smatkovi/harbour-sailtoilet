#include "DenyAllQmlNetworkFactory.h"
#include "../app/Logging.h"

#include <QAtomicInt>
#include <QMetaObject>
#include <QTimer>

namespace {
QAtomicInt g_deniedCount(0);
}

DenyAllNetworkReply::DenyAllNetworkReply(QObject *parent, const QNetworkRequest &request,
                                         QNetworkAccessManager::Operation op)
    : QNetworkReply(parent)
{
    setRequest(request);
    setOperation(op);
    setUrl(request.url());

    // Open read-only so a caller that does read() gets a well-formed EOF
    // rather than "device not open" noise, then mark the reply failed and
    // finished before it is handed back.
    open(QIODevice::ReadOnly | QIODevice::Unbuffered);
    setError(QNetworkReply::ContentAccessDenied,
             QStringLiteral("QML network access is disabled"));
    setFinished(true);

    // The caller connects to error()/finished() after createRequest()
    // returns, so the signals must come from the event loop. Functor form,
    // not SLOT(): singleShot() returns void, so a by-name slot could not be
    // checked.
    QTimer::singleShot(0, this, &DenyAllNetworkReply::emitFailure);
}

void DenyAllNetworkReply::emitFailure()
{
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    emit errorOccurred(QNetworkReply::ContentAccessDenied);
#endif
    // The Qt 5.6 signal, still emitted on newer Qt so host and device behave
    // alike. error() is deprecated from Qt 5.15 and the silencing macro does
    // not exist before Qt 5.9, so both are guarded.
#ifdef QT_WARNING_DISABLE_DEPRECATED
    QT_WARNING_PUSH
    QT_WARNING_DISABLE_DEPRECATED
#endif
    emit error(QNetworkReply::ContentAccessDenied);
#ifdef QT_WARNING_DISABLE_DEPRECATED
    QT_WARNING_POP
#endif
    emit finished();
}

void DenyAllNetworkReply::abort()
{
    // Already finished; nothing to stop.
}

qint64 DenyAllNetworkReply::bytesAvailable() const
{
    return 0;
}

bool DenyAllNetworkReply::isSequential() const
{
    return true;
}

qint64 DenyAllNetworkReply::readData(char *data, qint64 maxlen)
{
    Q_UNUSED(data)
    Q_UNUSED(maxlen)
    return -1;   // no body, ever
}

DenyAllNetworkAccessManager::DenyAllNetworkAccessManager(QObject *parent)
    : QNetworkAccessManager(parent)
{
    // Nothing to configure: createRequest() never reaches the transport, so
    // this QNAM has no sockets, no cache, no cookie jar of consequence.
}

QNetworkReply *DenyAllNetworkAccessManager::createRequest(Operation op,
                                                          const QNetworkRequest &request,
                                                          QIODevice *outgoingData)
{
    Q_UNUSED(outgoingData)
    DenyAllQmlNetworkFactory::noteDenied();
    // Log the operation only, never the URL: it could carry a coordinate.
    qCWarning(lcNet, "DenyAllQmlNetworkFactory: denied a QML-originated request (op=%d)",
              static_cast<int>(op));
    return new DenyAllNetworkReply(this, request, op);
}

DenyAllQmlNetworkFactory::DenyAllQmlNetworkFactory() {}

DenyAllQmlNetworkFactory::~DenyAllQmlNetworkFactory() {}

QNetworkAccessManager *DenyAllQmlNetworkFactory::create(QObject *parent)
{
    return new DenyAllNetworkAccessManager(parent);
}

int DenyAllQmlNetworkFactory::deniedCount()
{
    return g_deniedCount.loadAcquire();
}

void DenyAllQmlNetworkFactory::resetDeniedCount()
{
    g_deniedCount.storeRelease(0);
}

void DenyAllQmlNetworkFactory::noteDenied()
{
    // create() may be called from the QML engine's thread(s); the counter is
    // atomic so the test hook is safe to read from anywhere.
    g_deniedCount.ref();
}
