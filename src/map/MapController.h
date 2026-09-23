#ifndef SAILTOILET_MAPCONTROLLER_H
#define SAILTOILET_MAPCONTROLLER_H

// MapController: QML singleton (harbour.sailtoilet 1.0), GUI thread.
//
// Ported from harbour-sailtide (src/map/MapController.{h,cpp}), MIT licensed,
// (c) 2025 the harbour-sailtide authors, retained per CON-05 / MIT-PKG-02:
//   Permission is hereby granted, free of charge, to any person obtaining a
//   copy of this software ... THE SOFTWARE IS PROVIDED "AS IS", WITHOUT
//   WARRANTY OF ANY KIND. (Full MIT text in LICENSE / RELEASE_GATE.)
//
// This class has no QTimer: tiles are cached by the QNAM's
// QNetworkDiskCache, and TileLoader owns the map's one timer.
//
// Coordinate space: worldPixels / screenX() / screenY() / TileGridModel's
// pixelX,pixelY are world-pixel coordinates at the current integer zoom
// (SlippyMath's 256*2^z scheme), the same space a Flickable's content
// properties use, so tiles and markers are placed with no translation.
//
// Pinch protocol (three calls from a PinchArea, fixed anchor):
//   beginPinch(focusContentX, focusContentY)  at gesture start; the focus is
//       captured once, in content coordinates.
//   updatePinchScale(scale)                   on every update; `scale` is the
//       PinchArea's cumulative scale (1.0 = no change). Only
//       fractionalScale changes; QML binds the visual layer's `scale` to it.
//   endPinch()                                on release: snaps `zoom` to the
//       nearest integer, rebases contentX/contentY in one call so the
//       anchored geo-point stays under the finger, resets fractionalScale to
//       1.0 and emits viewportChanged(). QML must then re-assign
//       flick.contentX = MapController.contentX (and contentY).
// centerOn()/centreOn() do the same rebase outside a gesture; the same
// read-back contract applies.

#include <QObject>
#include <QString>

#include "TileGridModel.h"

class MapController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(qreal worldPixels READ worldPixels NOTIFY viewportChanged)
    // Own notify signal: this changes on every pinch frame, and going
    // through viewportChanged would re-evaluate every map binding.
    Q_PROPERTY(qreal fractionalScale READ fractionalScale NOTIFY fractionalScaleChanged)
    Q_PROPERTY(int zoom READ zoom NOTIFY viewportChanged)
    Q_PROPERTY(qreal contentX READ contentX NOTIFY viewportChanged)
    Q_PROPERTY(qreal contentY READ contentY NOTIFY viewportChanged)
    Q_PROPERTY(qreal contentWidth READ contentWidth NOTIFY viewportChanged)
    Q_PROPERTY(qreal contentHeight READ contentHeight NOTIFY viewportChanged)
    Q_PROPERTY(qreal viewportWidth READ viewportWidth NOTIFY viewportChanged)
    Q_PROPERTY(qreal viewportHeight READ viewportHeight NOTIFY viewportChanged)
    // Geographic centre of the viewport, used by the "Search here" pulley.
    Q_PROPERTY(double centreLat READ centreLat NOTIFY viewportChanged)
    Q_PROPERTY(double centreLon READ centreLon NOTIFY viewportChanged)
    Q_PROPERTY(bool flicking READ flicking WRITE setFlicking NOTIFY flickingChanged)
    Q_PROPERTY(QObject *tileGrid READ tileGridModel CONSTANT)
    Q_PROPERTY(QObject *tileLoader READ tileLoader CONSTANT)
    // Bumped whenever tiles that failed to load should be re-requested (the
    // foreground/network gate reopened, or a tile outage pause ended). A
    // tile Image in Image.Error has no other wake-up.
    Q_PROPERTY(int tileRetryGeneration READ tileRetryGeneration NOTIFY tileRetryGenerationChanged)
    // Constants, so no QML file hardcodes attribution text, URLs or the
    // zoom range.
    Q_PROPERTY(QString attributionText READ attributionText CONSTANT)
    Q_PROPERTY(QString attributionUrl READ attributionUrl CONSTANT)
    Q_PROPERTY(QString policyUrl READ policyUrl CONSTANT)
    Q_PROPERTY(int tileSize READ tileSize CONSTANT)
    Q_PROPERTY(int zoomMin READ zoomMin CONSTANT)
    Q_PROPERTY(int zoomMax READ zoomMax CONSTANT)
    Q_PROPERTY(int zoomDefault READ zoomDefault CONSTANT)

public:
    // `tileLoader` is a TileLoader taken as a plain QObject* and driven by
    // name-based invokeMethod/connect, so the viewport logic links and
    // unit-tests without the network layer. May be null (tests).
    explicit MapController(TileGridModel *tileGrid, QObject *tileLoader = nullptr,
                           QObject *parent = nullptr);

    qreal worldPixels() const;
    qreal contentWidth() const { return worldPixels(); }
    qreal contentHeight() const { return worldPixels(); }
    qreal fractionalScale() const;
    int zoom() const;
    qreal contentX() const;
    qreal contentY() const;
    qreal viewportWidth() const;
    qreal viewportHeight() const;
    double centreLat() const;
    double centreLon() const;
    bool flicking() const;
    void setFlicking(bool flicking);
    QObject *tileGridModel() const;
    QObject *tileLoader() const;
    int tileRetryGeneration() const;

    QString attributionText() const;
    QString attributionUrl() const;
    QString policyUrl() const;
    int tileSize() const;
    int zoomMin() const;
    int zoomMax() const;
    int zoomDefault() const;

    // The Flickable's world-pixel content offset and viewport size.
    // Recomputes the visible tile set: the tiles intersecting the viewport,
    // at the current integer zoom only.
    Q_INVOKABLE void setViewport(qreal contentX, qreal contentY, qreal width, qreal height);

    Q_INVOKABLE qreal screenX(double lon) const;
    Q_INVOKABLE qreal screenY(double lat) const;
    Q_INVOKABLE bool isVisible(double lat, double lon) const;

    // Inverse of screenX/screenY: world-pixel -> coordinate at the current
    // integer zoom (tap-to-coordinate, viewport centre).
    Q_INVOKABLE double lonAt(qreal worldX) const;
    Q_INVOKABLE double latAt(qreal worldY) const;

    Q_INVOKABLE void centerOn(double lat, double lon, int zoom);
    // Convenience overload: keeps the current zoom (or the default zoom if
    // the map has not been positioned yet).
    Q_INVOKABLE void centreOn(double lat, double lon);

    Q_INVOKABLE void setZoom(int zoom);   // zooms about the viewport centre
    Q_INVOKABLE void zoomIn();
    Q_INVOKABLE void zoomOut();

    Q_INVOKABLE void beginPinch(qreal focusContentX, qreal focusContentY);
    Q_INVOKABLE void updatePinchScale(qreal scale);
    Q_INVOKABLE void endPinch();

signals:
    void viewportChanged();
    void fractionalScaleChanged();
    void flickingChanged();
    void tileRetryGenerationChanged();

private slots:
    // Private so QML cannot call it and trigger a retry storm. It is still a
    // slot because the constructor connects it by name (SIGNAL/SLOT), which
    // does not check access.
    void retryFailedTiles();

private:
    void recomputeTileGrid();
    void notifyViewportChanged();
    void setFractionalScale(qreal scale);
    void clampContentToWorld();

    TileGridModel *m_tileGrid;
    QObject *m_tileLoader;

    int m_zoom;
    qreal m_contentX;
    qreal m_contentY;
    qreal m_viewportWidth;
    qreal m_viewportHeight;
    qreal m_fractionalScale;
    bool m_flicking;
    int m_tileRetryGeneration;

    // centerOn() before the first real setViewport() (size still 0x0) is
    // deferred and re-applied once a real size is known.
    bool m_pendingCenter;
    double m_pendingCenterLat;
    double m_pendingCenterLon;
    int m_pendingCenterZoom;

    // While this controller emits viewportChanged(), the Flickable can echo
    // a stale clamped position back through setViewport(). While set,
    // setViewport keeps size updates but ignores position echoes.
    bool m_selfNotify;

    bool m_pinching;
    int m_pinchStartZoom;
    qreal m_pinchLastScale;
    double m_pinchFocusLat;    // geo coordinate under the pinch anchor
    double m_pinchFocusLon;
    qreal m_pinchDeviceFocusX; // anchor position relative to contentX/Y
    qreal m_pinchDeviceFocusY;

    // The tile range TileLoader's per-viewport failure memory was last reset
    // for. It is reset only for a new viewport (a zoom change, or a range
    // that does not overlap this one), not on every pixel of a pan.
    // -1 = never.
    int m_failResetZoom;
    int m_failResetMinX;
    int m_failResetMaxX;
    int m_failResetMinY;
    int m_failResetMaxY;
};

#endif // SAILTOILET_MAPCONTROLLER_H
