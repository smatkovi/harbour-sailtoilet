#include "TileImageProvider.h"

#include <QMetaObject>
#include <QQuickTextureFactory>
#include <QRunnable>
#include <QThreadPool>

#include "../app/Logging.h"
#include "TileLoader.h"

// No tile id, z/x/y, URL or byte content is logged here.

namespace {

// Hands the validated bytes to a pool thread. Nothing about a tile is ever
// decoded on the GUI thread.
class DecodeTask : public QRunnable
{
public:
    DecodeTask(TileImageResponse *response, const QByteArray &data)
        : m_response(response), m_data(data) {}
    void run() override { m_response->completeFromBytes(m_data); }

private:
    TileImageResponse *m_response;
    QByteArray m_data;
};

} // namespace

// ---------------------------------------------------------------- broker

TileFetchBroker::TileFetchBroker(TileLoader *loader, QObject *parent)
    : QObject(parent)
    , m_loader(loader)
{
    if (m_loader) {
        connect(m_loader, &TileLoader::fetched, this, &TileFetchBroker::onFetched);
    }
}

void TileFetchBroker::await(TileImageResponse *response, const QString &key,
                            int z, int x, int y)
{
    const bool ok = QMetaObject::invokeMethod(this, "enqueue", Qt::QueuedConnection,
                                              Q_ARG(QObject *, response),
                                              Q_ARG(QString, key),
                                              Q_ARG(int, z), Q_ARG(int, x), Q_ARG(int, y));
    Q_ASSERT(ok);
    if (!ok) qCWarning(lcMap, "tile provider: enqueue dispatch failed");
}

void TileFetchBroker::finishNullLater(TileImageResponse *response)
{
    // Never emit finished() from inside requestImageResponse(): the engine
    // connects to it only after that call returns, so the signal would be
    // lost and the Image would stay in Loading forever.
    const bool ok = QMetaObject::invokeMethod(this, "finishNullNow", Qt::QueuedConnection,
                                              Q_ARG(QObject *, response));
    Q_ASSERT(ok);
    if (!ok) qCWarning(lcMap, "tile provider: finishNullNow dispatch failed");
}

void TileFetchBroker::finishNullNow(QObject *response)
{
    static_cast<TileImageResponse *>(response)->finishNull();
}

void TileFetchBroker::enqueue(QObject *response, QString key, int z, int x, int y)
{
    TileImageResponse *r = static_cast<TileImageResponse *>(response);
    if (!m_loader) {
        r->finishNull();
        return;
    }
    // Register before asking, so a request answered synchronously (gate
    // closed, outage pause) still finds this waiter.
    const bool alreadyWaiting = m_waiters.contains(key);
    m_waiters.insert(key, r);
    if (!alreadyWaiting) {
        m_loader->requestFetch(key, z, x, y);
    }
}

void TileFetchBroker::cancelResponse(QObject *response)
{
    // Pointer-value removal only: `response` may already have been deleted
    // if its decode finished first, so it is never dereferenced here. If it
    // is still registered, it was never handed to the pool and is safe to
    // finish.
    TileImageResponse *r = static_cast<TileImageResponse *>(response);
    bool found = false;
    const QList<QString> keys = m_waiters.uniqueKeys();
    for (int i = 0; i < keys.size(); ++i) {
        if (m_waiters.remove(keys.at(i), r) > 0) {
            found = true;
            if (!m_waiters.contains(keys.at(i)) && m_loader) {
                m_loader->cancel(keys.at(i));
            }
        }
    }
    if (found) {
        r->finishNull();
    }
}

void TileFetchBroker::onFetched(QString key, QByteArray data, bool ok, int failureClass)
{
    Q_UNUSED(failureClass)
    if (!m_waiters.contains(key)) return; // not ours
    const QList<TileImageResponse *> waiters = m_waiters.values(key);
    m_waiters.remove(key);
    for (int i = 0; i < waiters.size(); ++i) {
        if (!ok || data.isEmpty()) {
            // Cancelled, refused, paused or failed: a null image, so the
            // QML Image falls back to the z-1 ancestor tile.
            waiters.at(i)->finishNull();
        } else {
            // One runnable each: every waiting response gets its own decode
            // and none of them runs on this (GUI) thread.
            QThreadPool::globalInstance()->start(new DecodeTask(waiters.at(i), data));
        }
    }
}

// -------------------------------------------------------------- provider

TileImageProvider::TileImageProvider(TileLoader *loader)
    : QQuickAsyncImageProvider()
    , m_loader(loader)
    // Parented to the loader so the broker lives on the loader's (GUI)
    // thread; the provider itself is not a QObject and cannot parent it.
    , m_broker(new TileFetchBroker(loader, loader))
{
}

QQuickImageResponse *TileImageProvider::requestImageResponse(const QString &id,
                                                             const QSize &requestedSize)
{
    Q_UNUSED(requestedSize) // never scaled: setScaledSize is not used

    TileImageResponse *response = new TileImageResponse();
    response->setBroker(m_broker);

    int z = 0, x = 0, y = 0;
    if (!TileImageValidation::parseTileId(id, z, x, y)) {
        // Nothing is derived from a rejected id, and the id itself is not
        // logged (it is a coordinate).
        qCWarning(lcMap, "tile provider: rejected malformed tile id");
        m_broker->finishNullLater(response);
        return response;
    }

    m_broker->await(response, TileLoader::keyFor(z, x, y), z, x, y);
    return response;
}

// -------------------------------------------------------------- response

TileImageResponse::TileImageResponse()
    : m_broker(nullptr)
    , m_finished(0)
{
}

QQuickTextureFactory *TileImageResponse::textureFactory() const
{
    if (m_image.isNull()) return nullptr;
    return QQuickTextureFactory::textureFactoryForImage(m_image);
}

QString TileImageResponse::errorString() const
{
    // Deliberately empty: an error string reaches the QML warning log, and
    // all this class knows about a failure is a tile address or a
    // server-supplied message.
    return QString();
}

void TileImageResponse::cancel()
{
    if (m_broker) {
        const bool ok = QMetaObject::invokeMethod(m_broker, "cancelResponse", Qt::QueuedConnection,
                                                  Q_ARG(QObject *, this));
        Q_ASSERT(ok);
        if (!ok) qCWarning(lcMap, "tile provider: cancelResponse dispatch failed");
    }
}

void TileImageResponse::completeFromBytes(const QByteArray &data)
{
    QImage img;
    if (TileImageValidation::validateAndDecodePng(data, img)) {
        m_image = img;
    }
    // A failed validation leaves m_image null — the ancestor tile shows.
    finishOnce();
}

void TileImageResponse::finishNull()
{
    finishOnce();
}

void TileImageResponse::finishOnce()
{
    // Last thing this object does: the engine deletes it in response.
    if (m_finished.testAndSetOrdered(0, 1)) {
        emit finished();
    }
}
