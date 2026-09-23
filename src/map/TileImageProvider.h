#ifndef SAILTOILET_TILEIMAGEPROVIDER_H
#define SAILTOILET_TILEIMAGEPROVIDER_H

// TileImageProvider: QQuickAsyncImageProvider registered as
// "sailtoilet-tiles"; QML asks for image://sailtoilet-tiles/<z>/<x>/<y>.
//
// Ported from harbour-sailtide (src/map/TileImageProvider.{h,cpp}), MIT
// licensed, (c) 2025 the harbour-sailtide authors, retained per CON-05 /
// MIT-PKG-02:
//   Permission is hereby granted, free of charge, to any person obtaining a
//   copy of this software ... THE SOFTWARE IS PROVIDED "AS IS", WITHOUT
//   WARRANTY OF ANY KIND. (Full MIT text in LICENSE / RELEASE_GATE.)
//
// HTTP caching is the QNAM's QNetworkDiskCache, so the provider cannot tell
// a disk-cache hit from a network read; both are validated the same way.
// Decoding runs on the global QThreadPool.
//
// Flow: requestImageResponse() parses and range-checks the id, then
// registers the response with TileFetchBroker (GUI thread), which asks
// TileLoader for the bytes. No pool thread is held across the network
// round trip. When the bytes arrive a QRunnable on the global pool
// validates and decodes them; a cancelled or failed request finishes with
// a null image, so the QML Image falls back to the z-1 ancestor tile.
//
// TileImageValidation is the only code that looks at tile bytes or a tile
// id. It is header-inline so the unit test needs no network stack.

#include <QAtomicInt>
#include <QBuffer>
#include <QByteArray>
#include <QImage>
#include <QImageReader>
#include <QMultiHash>
#include <QObject>
#include <QQuickAsyncImageProvider>
#include <QQuickImageResponse>
#include <QRegularExpression>
#include <QSize>
#include <QString>

#include "TileProvider.h"

namespace TileImageValidation {

// Why a rejection happened. BadHeaderSize means read() was never reached.
enum RejectReason {
    NotRejected = 0,
    BadId,
    EmptyBody,
    CannotRead,
    BadHeaderSize,
    MultiFrame,
    DecodeFailed,
    BadDecodedSize
};

// Anchored, digits only, bounded length: path traversal, signs, empty
// components and whitespace all fail here. Then the ranges are checked:
// 2 <= z <= 19 and 0 <= x,y < 2^z.
inline bool parseTileId(const QString &id, int &z, int &x, int &y)
{
    static const QRegularExpression re(
        QStringLiteral("\\A([0-9]{1,2})/([0-9]{1,7})/([0-9]{1,7})\\z"));
    const QRegularExpressionMatch m = re.match(id);
    if (!m.hasMatch()) return false;

    bool okZ = false, okX = false, okY = false;
    const int pz = m.captured(1).toInt(&okZ);
    const int px = m.captured(2).toInt(&okX);
    const int py = m.captured(3).toInt(&okY);
    if (!okZ || !okX || !okY) return false;

    if (pz < TileProvider::kZoomMin || pz > TileProvider::kZoomMax) return false;
    const int span = 1 << pz; // pz <= 19, so this cannot overflow
    if (px < 0 || py < 0 || px >= span || py >= span) return false;

    z = pz; x = px; y = py;
    return true;
}

// Decompression-bomb and wrong-decoder guard; the order matters.
// Format autodetection is turned off so a "PNG" that is really another
// format cannot reach a different image plugin. The header size is checked
// before read(), so an oversized IHDR never reaches an allocation (Qt 5.6
// has no QImageReader::setAllocationLimit).
inline bool validateAndDecodePng(const QByteArray &data, QImage &out,
                                 RejectReason *why = nullptr)
{
    const QSize expected(TileProvider::kTileSize, TileProvider::kTileSize);
    if (why) *why = NotRejected;

    if (data.isEmpty()) {
        if (why) *why = EmptyBody;
        return false;
    }

    QBuffer buffer;
    buffer.setData(data);
    if (!buffer.open(QIODevice::ReadOnly)) {
        if (why) *why = CannotRead;
        return false;
    }

    QImageReader r(&buffer);
    r.setAutoDetectImageFormat(false);
    r.setFormat("png");

    if (!r.canRead()) {
        if (why) *why = CannotRead;
        return false;
    }
    if (r.size() != expected) {
        if (why) *why = BadHeaderSize;
        return false;   // rejected on the header alone — read() not reached
    }
    if (r.imageCount() > 1) {
        if (why) *why = MultiFrame;
        return false;
    }

    QImage img = r.read();
    if (img.isNull()) {
        if (why) *why = DecodeFailed;
        return false;
    }
    if (img.size() != expected) {
        if (why) *why = BadDecodedSize;
        return false;
    }

    out = img;
    return true;
}

} // namespace TileImageValidation

class TileLoader;
class TileImageResponse;

// TileFetchBroker: lives on the loader's (GUI) thread and owns the waiting
// half of a tile request. A response registers here and returns at once;
// when TileLoader emits fetched() for that key the broker starts one decode
// runnable per waiting response. Several Images can await the same key, so
// waiters are a multi-hash and one fetched() completes them all.
class TileFetchBroker : public QObject
{
    Q_OBJECT
public:
    TileFetchBroker(TileLoader *loader, QObject *parent = nullptr);

    // Callable from any thread; hops to this object's thread internally, so
    // the waiter map is only ever touched there and needs no lock.
    void await(TileImageResponse *response, const QString &key, int z, int x, int y);
    void finishNullLater(TileImageResponse *response);

public slots:
    void enqueue(QObject *response, QString key, int z, int x, int y);
    void cancelResponse(QObject *response);
    void finishNullNow(QObject *response);

private slots:
    void onFetched(QString key, QByteArray data, bool ok, int failureClass);

private:
    TileLoader *m_loader;
    QMultiHash<QString, TileImageResponse *> m_waiters;
};

class TileImageProvider : public QQuickAsyncImageProvider
{
public:
    explicit TileImageProvider(TileLoader *loader);

    QQuickImageResponse *requestImageResponse(const QString &id,
                                              const QSize &requestedSize) override;

private:
    TileLoader *m_loader;
    TileFetchBroker *m_broker;
};

// TileImageResponse: one per outstanding image:// request. finished() is
// emitted at most once, from whichever thread completed it. The object
// deletes itself in response to finished(), so nothing may touch it after.
class TileImageResponse : public QQuickImageResponse
{
    Q_OBJECT
public:
    TileImageResponse();

    QQuickTextureFactory *textureFactory() const override;
    QString errorString() const override;
    void cancel() override;

    // Called on a pool thread once the bytes have arrived.
    void completeFromBytes(const QByteArray &data);
    // Called on the broker's (GUI) thread for a cancelled, refused or failed
    // request: finishes with a null image so the Image shows the ancestor.
    void finishNull();

    void setBroker(TileFetchBroker *broker) { m_broker = broker; }

private:
    void finishOnce();

    TileFetchBroker *m_broker;
    QImage m_image;
    QAtomicInt m_finished;
};

#endif // SAILTOILET_TILEIMAGEPROVIDER_H
