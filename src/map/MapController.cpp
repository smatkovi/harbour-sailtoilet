#include "MapController.h"

#include <algorithm>
#include <cmath>

#include <QMetaObject>

#include "../app/Logging.h"
#include "../geo/SlippyMath.h"
#include "TileProvider.h"

// No qCDebug in this file prints a coordinate, a content offset or a tile
// index: any of those reveals the user's position. Zoom levels, viewport
// sizes, tile counts and in-viewport touch offsets are fine.

MapController::MapController(TileGridModel *tileGrid, QObject *tileLoader, QObject *parent)
    : QObject(parent)
    , m_tileGrid(tileGrid)
    , m_tileLoader(tileLoader)
    , m_zoom(TileProvider::kZoomDefault)
    , m_contentX(0)
    , m_contentY(0)
    , m_viewportWidth(0)
    , m_viewportHeight(0)
    , m_fractionalScale(1.0)
    , m_flicking(false)
    , m_tileRetryGeneration(0)
    , m_pendingCenter(false)
    , m_pendingCenterLat(0.0)
    , m_pendingCenterLon(0.0)
    , m_pendingCenterZoom(TileProvider::kZoomDefault)
    , m_selfNotify(false)
    , m_pinching(false)
    , m_pinchStartZoom(TileProvider::kZoomDefault)
    , m_pinchLastScale(1.0)
    , m_pinchFocusLat(0.0)
    , m_pinchFocusLon(0.0)
    , m_pinchDeviceFocusX(0.0)
    , m_pinchDeviceFocusY(0.0)
    , m_failResetZoom(-1)
    , m_failResetMinX(0)
    , m_failResetMaxX(0)
    , m_failResetMinY(0)
    , m_failResetMaxY(0)
{
    if (m_tileLoader) {
        // String-based on purpose (see the header). A by-name connect fails
        // silently at runtime, so it is asserted and also logged, since
        // Q_ASSERT compiles out in release builds.
        const bool c = connect(m_tileLoader, SIGNAL(networkResumed()),
                               this, SLOT(retryFailedTiles()));
        Q_ASSERT(c);
        if (!c) qCWarning(lcMap, "MapController: networkResumed -> retryFailedTiles connect failed");
    }
}

int MapController::tileRetryGeneration() const { return m_tileRetryGeneration; }

void MapController::retryFailedTiles()
{
    ++m_tileRetryGeneration;
    emit tileRetryGenerationChanged();
}

qreal MapController::worldPixels() const { return SlippyMath::worldPixels(m_zoom); }
qreal MapController::fractionalScale() const { return m_fractionalScale; }
int MapController::zoom() const { return m_zoom; }
qreal MapController::contentX() const { return m_contentX; }
qreal MapController::contentY() const { return m_contentY; }
qreal MapController::viewportWidth() const { return m_viewportWidth; }
qreal MapController::viewportHeight() const { return m_viewportHeight; }
bool MapController::flicking() const { return m_flicking; }
QObject *MapController::tileGridModel() const { return m_tileGrid; }
QObject *MapController::tileLoader() const { return m_tileLoader; }

QString MapController::attributionText() const
{
    return QString::fromUtf8(TileProvider::kAttributionText);
}
QString MapController::attributionUrl() const
{
    return QString::fromLatin1(TileProvider::kAttributionUrl);
}
QString MapController::policyUrl() const
{
    return QString::fromLatin1(TileProvider::kPolicyUrl);
}
int MapController::tileSize() const { return TileProvider::kTileSize; }
int MapController::zoomMin() const { return TileProvider::kZoomMin; }
int MapController::zoomMax() const { return TileProvider::kZoomMax; }
int MapController::zoomDefault() const { return TileProvider::kZoomDefault; }

double MapController::centreLat() const
{
    return SlippyMath::latAtWorldY(m_contentY + m_viewportHeight / 2.0, m_zoom);
}

double MapController::centreLon() const
{
    return SlippyMath::lonAtWorldX(m_contentX + m_viewportWidth / 2.0, m_zoom);
}

void MapController::setFlicking(bool flicking)
{
    if (m_flicking == flicking) return;
    m_flicking = flicking;
    emit flickingChanged();
    if (m_tileLoader) {
        const bool ok = QMetaObject::invokeMethod(m_tileLoader, "setFlicking", Qt::DirectConnection,
                                                  Q_ARG(bool, flicking));
        Q_ASSERT(ok);
        if (!ok) qCWarning(lcMap, "MapController: setFlicking dispatch failed");
    }
}

void MapController::notifyViewportChanged()
{
    m_selfNotify = true;
    emit viewportChanged();
    m_selfNotify = false;
}

void MapController::setFractionalScale(qreal scale)
{
    if (m_fractionalScale == scale) return;
    m_fractionalScale = scale;
    emit fractionalScaleChanged();
}

void MapController::clampContentToWorld()
{
    const qreal world = SlippyMath::worldPixels(m_zoom);
    const qreal maxX = std::max<qreal>(0.0, world - m_viewportWidth);
    const qreal maxY = std::max<qreal>(0.0, world - m_viewportHeight);
    m_contentX = std::min(std::max<qreal>(m_contentX, 0.0), maxX);
    m_contentY = std::min(std::max<qreal>(m_contentY, 0.0), maxY);
}

void MapController::setViewport(qreal contentX, qreal contentY, qreal width, qreal height)
{
    // A Flickable mid-rebind can hand out NaN, which slips past every
    // comparison below and would reach int(std::floor(NaN)) (undefined
    // behaviour) when the tile range is computed.
    if (!std::isfinite(contentX) || !std::isfinite(contentY)
        || !std::isfinite(width) || !std::isfinite(height)) {
        qCDebug(lcMap, "setViewport: ignoring non-finite viewport from QML");
        return;
    }

    if (m_selfNotify) {
        // Echo swallow: keep the size update, drop the stale position, never
        // re-emit from inside our own emission.
        m_viewportWidth = width;
        m_viewportHeight = height;
        qCDebug(lcMap, "setViewport: swallowed echo during self-notify");
        return;
    }

    if (contentX == m_contentX && contentY == m_contentY &&
        width == m_viewportWidth && height == m_viewportHeight && !m_pendingCenter) {
        return; // no-op; re-emitting here would cause a QML binding loop
    }

    const qreal previousWidth = m_viewportWidth;
    const qreal previousHeight = m_viewportHeight;
    const bool hadSize = (previousWidth > 0 && previousHeight > 0);
    const bool sizeChanged = (width != previousWidth || height != previousHeight);

    m_viewportWidth = width;
    m_viewportHeight = height;

    if (m_pendingCenter && width > 0 && height > 0) {
        // First real size after a centerOn() that arrived with no viewport.
        m_pendingCenter = false;
        centerOn(m_pendingCenterLat, m_pendingCenterLon, m_pendingCenterZoom);
        return;
    }

    if (sizeChanged && hadSize && width > 0 && height > 0) {
        // A resize (rotation) holds the geographic centre, not the top-left
        // corner that contentX/Y address.
        m_contentX += (previousWidth - width) / 2.0;
        m_contentY += (previousHeight - height) / 2.0;
        clampContentToWorld();
    } else {
        m_contentX = contentX;
        m_contentY = contentY;
    }
    recomputeTileGrid();
    notifyViewportChanged();
}

qreal MapController::screenX(double lon) const { return SlippyMath::worldX(lon, m_zoom); }
qreal MapController::screenY(double lat) const { return SlippyMath::worldY(lat, m_zoom); }
double MapController::lonAt(qreal worldX) const { return SlippyMath::lonAtWorldX(worldX, m_zoom); }
double MapController::latAt(qreal worldY) const { return SlippyMath::latAtWorldY(worldY, m_zoom); }

bool MapController::isVisible(double lat, double lon) const
{
    const qreal x = screenX(lon);
    const qreal y = screenY(lat);
    return x >= m_contentX && x <= m_contentX + m_viewportWidth &&
           y >= m_contentY && y <= m_contentY + m_viewportHeight;
}

void MapController::centerOn(double lat, double lon, int zoom)
{
    // QML may hand us anything.
    if (!(lat == lat) || !(lon == lon)) return; // NaN
    lat = SlippyMath::clampLatitude(lat);
    lon = SlippyMath::wrapLongitude(lon);

    m_zoom = SlippyMath::clampZoom(zoom);

    if (m_viewportWidth <= 0 || m_viewportHeight <= 0) {
        // No known viewport size, so centring means nothing yet. Defer;
        // setViewport() re-applies it.
        m_pendingCenter = true;
        m_pendingCenterLat = lat;
        m_pendingCenterLon = lon;
        m_pendingCenterZoom = m_zoom;
        notifyViewportChanged(); // zoom already changed; let bindings observe it
        return;
    }

    m_pendingCenter = false;
    m_contentX = SlippyMath::worldX(lon, m_zoom) - m_viewportWidth / 2.0;
    m_contentY = SlippyMath::worldY(lat, m_zoom) - m_viewportHeight / 2.0;
    clampContentToWorld();
    qCDebug(lcMap, "centerOn: zoom=%d viewport=%.0fx%.0f", m_zoom,
            double(m_viewportWidth), double(m_viewportHeight));
    recomputeTileGrid();
    notifyViewportChanged();
}

void MapController::centreOn(double lat, double lon)
{
    centerOn(lat, lon, m_zoom);
}

void MapController::setZoom(int zoom)
{
    const int target = SlippyMath::clampZoom(zoom);
    if (target == m_zoom) return;
    if (m_viewportWidth <= 0 || m_viewportHeight <= 0) {
        m_zoom = target;
        notifyViewportChanged();
        return;
    }
    // Hold the viewport's geographic centre across the level change.
    const double lat = centreLat();
    const double lon = centreLon();
    centerOn(lat, lon, target);
}

void MapController::zoomIn() { setZoom(m_zoom + 1); }
void MapController::zoomOut() { setZoom(m_zoom - 1); }

void MapController::beginPinch(qreal focusContentX, qreal focusContentY)
{
    m_pinching = true;
    m_pinchStartZoom = m_zoom;
    m_pinchLastScale = 1.0;
    // Fixed anchor captured once: the geo-point under the pinch centre at
    // gesture start and its position within the viewport. Re-deriving the
    // focus from the moving pinch centre multiplies finger drift by the zoom
    // factor at release.
    m_pinchFocusLat = SlippyMath::latAtWorldY(focusContentY, m_zoom);
    m_pinchFocusLon = SlippyMath::lonAtWorldX(focusContentX, m_zoom);
    m_pinchDeviceFocusX = focusContentX - m_contentX;
    m_pinchDeviceFocusY = focusContentY - m_contentY;
    // device=(...) is a touch point within the viewport, not a world
    // coordinate, so it reveals nothing about where the user is.
    qCDebug(lcMap, "beginPinch: zoom=%d device=(%.1f,%.1f)", m_zoom,
            double(m_pinchDeviceFocusX), double(m_pinchDeviceFocusY));
}

void MapController::updatePinchScale(qreal scale)
{
    if (!m_pinching) return;
    m_pinchLastScale = std::max<qreal>(scale, qreal(0.0001));

    const double fracZoom = m_pinchStartZoom + std::log2(double(m_pinchLastScale));
    // Only the scale changes mid-gesture; zoom and content offsets wait for
    // endPinch(), so viewportChanged is not emitted here.
    setFractionalScale(std::pow(2.0, fracZoom - m_zoom));
}

void MapController::endPinch()
{
    if (!m_pinching) return;
    m_pinching = false;

    const double fracZoom = m_pinchStartZoom + std::log2(double(m_pinchLastScale));
    const int newZoom = SlippyMath::clampZoom(int(std::lround(fracZoom)));

    // The rebase is one atomic step: new zoom and new contentX/contentY are
    // committed together, then a single viewportChanged() is emitted.
    m_zoom = newZoom;
    m_contentX = SlippyMath::worldX(m_pinchFocusLon, newZoom) - m_pinchDeviceFocusX;
    m_contentY = SlippyMath::worldY(m_pinchFocusLat, newZoom) - m_pinchDeviceFocusY;
    clampContentToWorld();
    setFractionalScale(1.0);

    qCDebug(lcMap, "endPinch: scale=%.3f newZoom=%d", double(m_pinchLastScale), newZoom);

    recomputeTileGrid();
    notifyViewportChanged();
}

void MapController::recomputeTileGrid()
{
    if (!m_tileGrid) return;
    if (m_viewportWidth <= 0 || m_viewportHeight <= 0) return;

    // This defines everything the map may request: the tiles intersecting
    // the viewport at m_zoom, plus their z-1 ancestors, which the QML blur
    // fallback layer (MapTileGrid.qml) derives by halving each index.
    //
    // The interval is half-open ([contentX, contentX+width)), so the set
    // covers the viewport even when an edge lands on a tile boundary.
    //
    // No speculative margin (kRing = 0): every extra cell would also cost
    // an extra z-1 ancestor request.
    const int kRing = 0;
    const int ts = TileProvider::kTileSize;

    const int firstX = int(std::floor(m_contentX / ts));
    const int firstY = int(std::floor(m_contentY / ts));
    int lastX = int(std::ceil((m_contentX + m_viewportWidth) / ts)) - 1;
    int lastY = int(std::ceil((m_contentY + m_viewportHeight) / ts)) - 1;
    if (lastX < firstX) lastX = firstX;
    if (lastY < firstY) lastY = firstY;

    const int span = SlippyMath::tilesAcross(m_zoom);
    const int minTileX = std::max(0, firstX - kRing);
    const int maxTileX = std::min(span - 1, lastX + kRing);
    const int minTileY = std::max(0, firstY - kRing);
    const int maxTileY = std::min(span - 1, lastY + kRing);

    // Log only on zoom change, to keep journald quiet. Tile counts, never
    // tile indices: at a given zoom an x/y pair is a location.
    static int lastLoggedZoom = -1;
    if (m_zoom != lastLoggedZoom) {
        lastLoggedZoom = m_zoom;
        qCDebug(lcMap, "tileGrid: z=%d tiles=%dx%d viewport=%.0fx%.0f", m_zoom,
                maxTileX - minTileX + 1, maxTileY - minTileY + 1,
                double(m_viewportWidth), double(m_viewportHeight));
    }

    QVector<TileGridModel::Cell> cells;
    cells.reserve((maxTileX - minTileX + 1) * (maxTileY - minTileY + 1));
    for (int tx = minTileX; tx <= maxTileX; ++tx) {
        for (int ty = minTileY; ty <= maxTileY; ++ty) {
            cells.append(TileGridModel::Cell(m_zoom, tx, ty));
        }
    }

    m_tileGrid->setTiles(cells);

    // A new viewport is a new chance for a tile that failed once: TileLoader's
    // once-per-viewport retry bookkeeping is cleared here, and only here
    // (an active outage pause is not cleared). A pan within overlapping tiles
    // is the same viewport; only a zoom change or a jump elsewhere is new.
    const bool newViewport = m_failResetZoom != m_zoom
            || maxTileX < m_failResetMinX || minTileX > m_failResetMaxX
            || maxTileY < m_failResetMinY || minTileY > m_failResetMaxY;
    if (newViewport) {
        m_failResetZoom = m_zoom;
        m_failResetMinX = minTileX;
        m_failResetMaxX = maxTileX;
        m_failResetMinY = minTileY;
        m_failResetMaxY = maxTileY;
    }
    if (m_tileLoader && newViewport) {
        const bool ok = QMetaObject::invokeMethod(m_tileLoader, "resetViewportFailures",
                                                  Qt::DirectConnection);
        Q_ASSERT(ok);
        if (!ok) qCWarning(lcMap, "MapController: resetViewportFailures dispatch failed");
    }
}
