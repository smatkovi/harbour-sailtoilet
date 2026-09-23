// The requested tile set is exactly the tiles intersecting the viewport at
// the current integer zoom, plus the distinct z-1 ancestors that
// qml/components/MapTileGrid.qml derives from the same rows (by halving each
// index) for its blur fallback layer. Nothing may be enumerated for an area,
// a zoom range or a route.
//
// There is no speculative margin: the set is the half-open viewport cover,
// (cols+1) x (rows+1) at worst because of a non-aligned content offset.
//
// Also pins that the image:// source is built from integers only.

#include <QtTest>
#include <QMetaMethod>
#include <QRegularExpression>
#include <QSet>
#include <QVector>
#include <cmath>

#include "geo/SlippyMath.h"
#include "map/MapController.h"
#include "map/TileGridModel.h"
#include "map/TileProvider.h"

// Only the TileLoader::kMaxPendingTiles enumerator is used, so nothing from
// TileLoader.cpp is linked. It lets the queue bound (>= 2 x C_worst) be
// checked against the worst case computed here from MapController's geometry.
#include "../../src/map/TileLoader.h"

#include "qmlsurface/QmlSurfaceAllowlist.h"
#include "support/TestWiring.h"

namespace {

struct Expected {
    int minX, maxX, minY, maxY;
    int count() const { return (maxX - minX + 1) * (maxY - minY + 1); }
};

// The expected level-0 set, written independently of the implementation:
// half-open viewport interval, no margin, clamped to the world at that zoom.
Expected expectedSet(double cx, double cy, double w, double h, int z)
{
    const int ts = TileProvider::kTileSize;
    const int firstX = int(std::floor(cx / ts));
    const int firstY = int(std::floor(cy / ts));
    int lastX = int(std::ceil((cx + w) / ts)) - 1;
    int lastY = int(std::ceil((cy + h) / ts)) - 1;
    if (lastX < firstX) lastX = firstX;
    if (lastY < firstY) lastY = firstY;
    const int span = 1 << z;
    Expected e;
    e.minX = qMax(0, firstX);
    e.maxX = qMin(span - 1, lastX);
    e.minY = qMax(0, firstY);
    e.maxY = qMin(span - 1, lastY);
    return e;
}

int roleOf(const QAbstractItemModel *m, int row, TileGridModel::Role r)
{
    return m->data(m->index(row, 0), r).toInt();
}

// ---- the z-1 ancestor layer, mirrored ------------------------------------
//
// MapTileGrid.qml computes, for level == -1:
//     tileZ = model.tileZ - 1
//     tileX = Math.floor(model.tileX / 2)
//     tileY = Math.floor(model.tileY / 2)
// so the ancestor set is the distinct (floor(x/2), floor(y/2)) pairs of the
// level-0 rows. This is a C++ mirror of that QML expression.
int distinctAncestors(const QAbstractItemModel *m)
{
    QSet<QString> seen;
    for (int row = 0; row < m->rowCount(); ++row) {
        const int ax = roleOf(m, row, TileGridModel::TileXRole) / 2;
        const int ay = roleOf(m, row, TileGridModel::TileYRole) / 2;
        // Indices are non-negative, so integer division is floor here.
        seen.insert(QString::number(ax) + QLatin1Char('/') + QString::number(ay));
    }
    return seen.size();
}

int distinctColumns(const QAbstractItemModel *m)
{
    QSet<int> seen;
    for (int row = 0; row < m->rowCount(); ++row) {
        seen.insert(roleOf(m, row, TileGridModel::TileXRole));
    }
    return seen.size();
}

int distinctRows(const QAbstractItemModel *m)
{
    QSet<int> seen;
    for (int row = 0; row < m->rowCount(); ++row) {
        seen.insert(roleOf(m, row, TileGridModel::TileYRole));
    }
    return seen.size();
}

} // namespace

class tst_TileGridModel : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase() { TST_INSTALL_WIRING_MESSAGE_HANDLER(); }
    void emptyByDefault();
    void exactVisibleSet_data();
    void exactVisibleSet();
    void alignedViewportHasNoExtraRing();
    // The worst-case per-viewport tile count, and the queue bound against it.
    void theDeviceViewportNumeratorWithAllFiveFactors();
    void everyZoomLevel();
    void onlyCurrentZoom();
    void sourceStringsAreIntegerOnly();
    void panningDoesNotResetTheModel();
    void modelIsBoundedBySpanAtLowZoom();
    void noApiEnumeratesAnAreaOrRange();

    void qmlSurfaceIsExactlyTheAllowlist();
    void retryFailedTilesIsAPrivateSlotReachableByName();
};

void tst_TileGridModel::emptyByDefault()
{
    TileGridModel grid;
    MapController mc(&grid, nullptr);
    QCOMPARE(grid.rowCount(), 0);
    QCOMPARE(mc.zoom(), TileProvider::kZoomDefault);
    // A viewport with no size must produce no tiles at all.
    mc.setViewport(0, 0, 0, 0);
    QCOMPARE(grid.rowCount(), 0);
}

void tst_TileGridModel::exactVisibleSet_data()
{
    QTest::addColumn<double>("w");
    QTest::addColumn<double>("h");
    QTest::addColumn<double>("lat");
    QTest::addColumn<double>("lon");
    QTest::addColumn<int>("z");

    QTest::newRow("jolla-portrait-z14") << 540.0 << 960.0 << 52.52010 << 13.40495 << 14;
    QTest::newRow("jolla-landscape-z16") << 960.0 << 540.0 << 52.52010 << 13.40495 << 16;
    QTest::newRow("small-z19") << 320.0 << 480.0 << -33.86880 << 151.20930 << 19;
    QTest::newRow("wide-z12") << 1080.0 << 1920.0 << 48.85820 << 2.29450 << 12;
    QTest::newRow("equator-z10") << 540.0 << 960.0 << 0.0 << 0.0 << 10;
}

void tst_TileGridModel::exactVisibleSet()
{
    QFETCH(double, w);
    QFETCH(double, h);
    QFETCH(double, lat);
    QFETCH(double, lon);
    QFETCH(int, z);

    TileGridModel grid;
    MapController mc(&grid, nullptr);
    mc.setViewport(0, 0, w, h);
    mc.centerOn(lat, lon, z);

    const Expected e = expectedSet(mc.contentX(), mc.contentY(), w, h, z);

    // The half-open viewport cover and nothing beyond it.
    QCOMPARE(grid.rowCount(), e.count());

    QSet<QString> seen;
    for (int row = 0; row < grid.rowCount(); ++row) {
        const int tz = roleOf(&grid, row, TileGridModel::TileZRole);
        const int tx = roleOf(&grid, row, TileGridModel::TileXRole);
        const int ty = roleOf(&grid, row, TileGridModel::TileYRole);
        QCOMPARE(tz, z);
        QVERIFY2(tx >= e.minX && tx <= e.maxX, "tile outside the half-open viewport cover");
        QVERIFY2(ty >= e.minY && ty <= e.maxY, "tile outside the half-open viewport cover");
        const QString key = QString("%1/%2/%3").arg(tz).arg(tx).arg(ty);
        QVERIFY2(!seen.contains(key), "duplicate tile in the visible set");
        seen.insert(key);
        // Placement is world-pixel space at the current zoom.
        QCOMPARE(roleOf(&grid, row, TileGridModel::PixelXRole), tx * TileProvider::kTileSize);
        QCOMPARE(roleOf(&grid, row, TileGridModel::PixelYRole), ty * TileProvider::kTileSize);
    }
    QCOMPARE(seen.size(), e.count());
}

// A tile-aligned viewport must not acquire a row or column it does not need:
// an aligned 4 x 3 cover is 12 tiles.
void tst_TileGridModel::alignedViewportHasNoExtraRing()
{
    // A viewport whose edges land exactly on tile boundaries: 4x3 tiles are
    // covered, so the set must be 4x3 = 12 and not 5x3, 4x4 or 6x5.
    TileGridModel grid;
    MapController mc(&grid, nullptr);
    mc.setViewport(0, 0, 1024, 768);
    mc.centerOn(0.0, 0.0, 14);
    // Force an exactly tile-aligned content offset.
    mc.setViewport(256.0 * 100, 256.0 * 100, 1024, 768);
    QCOMPARE(mc.contentX(), 256.0 * 100);
    QCOMPARE(grid.rowCount(), 4 * 3);
    QCOMPARE(distinctColumns(&grid), 4);
    QCOMPARE(distinctRows(&grid), 3);
    // The old answer with a one-tile margin is refused by name.
    QVERIFY2(grid.rowCount() != (4 + 2) * (3 + 2),
             "kRing = 0: a one-tile ring has returned to MapController::recomputeTileGrid()");
}

// The per-viewport tile count, with the five factors it depends on printed
// alongside: (i) viewport in pixels, (ii) alignment, (iii) zoom / world-edge
// clamp, (iv) whether the z-1 layer is included, (v) motion class. A zoom-in
// costs the level-0 set, a zoom-out mostly the ancestor set, a cached pan
// nothing; the worst case is a jump, which is what the queue bound must
// tolerate. The figures are derived, not measured on a device.
void tst_TileGridModel::theDeviceViewportNumeratorWithAllFiveFactors()
{
    const double W = 1080.0;     // (i) the device viewport, in pixels
    const double H = 2340.0;
    const int Z = 14;            // (iii) mid-range: no world-edge clamp at z=14
    const int ts = TileProvider::kTileSize;
    // Far from the world edges at z = 14 (16384 x 16384 tiles), so there is
    // no world-edge clamp in this case.
    const double base = 256.0 * 4000.0;

    TileGridModel grid;
    MapController mc(&grid, nullptr);
    mc.setViewport(0, 0, W, H);
    mc.centerOn(0.0, 0.0, Z);

    // ---- (ii) tile-aligned --------------------------------------------
    mc.setViewport(base, base, W, H);
    QCOMPARE(mc.contentX(), base);
    const int alignedCols = distinctColumns(&grid);
    const int alignedRows = distinctRows(&grid);
    const int alignedLevel0 = grid.rowCount();
    const int alignedAnc = distinctAncestors(&grid);
    qDebug("AC-15.3a numerator, TILE-ALIGNED: (i) viewport %.0f x %.0f px  "
           "(ii) alignment tile-aligned  (iii) zoom z=%d, mid-range, no world-edge clamp  "
           "(iv) z-1 ancestors INCLUDED  (v) motion class JUMP  "
           "=> level 0 = %d x %d = %d, distinct z-1 = %d, total = %d  [DERIVED, UNMEASURED]",
           W, H, Z, alignedCols, alignedRows, alignedLevel0, alignedAnc,
           alignedLevel0 + alignedAnc);
    QCOMPARE(alignedCols, 5);           // ceil(1080/256) = 5 at offset 0
    QCOMPARE(alignedRows, 10);          // ceil(2340/256) = 10 at offset 0
    QCOMPARE(alignedLevel0, 50);
    QVERIFY2(alignedAnc >= 15 && alignedAnc <= 18,
             qPrintable(QString("aligned z-1 ancestors = %1, expected 15-18 "
                                "(3 x 5 or 3 x 6 by parity)").arg(alignedAnc)));

    // ---- (ii) worst-case offset, found BY sweeping ---------------------
    //
    // The level-0 count depends on the content offset within one 256 px tile
    // period, and the ancestor count also on the parity of the first tile
    // index. Sweeping two periods (512 px) per axis covers both parities; one
    // period would under-report the worst case by six tiles.
    //
    // The axes are independent here, so each is read separately, then the
    // combination is re-verified against the real model.
    const int sweep = 2 * ts;
    QVector<int> colsAt, ancXAt, rowsAt, ancYAt;
    for (int f = 0; f < sweep; ++f) {
        mc.setViewport(base + f, base, W, H);
        colsAt.append(distinctColumns(&grid));
        // Distinct ancestor columns: floor(x/2) over the x range.
        QSet<int> ax;
        for (int row = 0; row < grid.rowCount(); ++row) {
            ax.insert(roleOf(&grid, row, TileGridModel::TileXRole) / 2);
        }
        ancXAt.append(ax.size());
    }
    for (int f = 0; f < sweep; ++f) {
        mc.setViewport(base, base + f, W, H);
        rowsAt.append(distinctRows(&grid));
        QSet<int> ay;
        for (int row = 0; row < grid.rowCount(); ++row) {
            ay.insert(roleOf(&grid, row, TileGridModel::TileYRole) / 2);
        }
        ancYAt.append(ay.size());
    }

    int worstTotal = 0, worstLevel0 = 0, worstAnc = 0;
    int worstCols = 0, worstRows = 0, worstAncX = 0, worstAncY = 0;
    int worstFx = 0, worstFy = 0;
    int maxLevel0 = 0;
    for (int fx = 0; fx < sweep; ++fx) {
        for (int fy = 0; fy < sweep; ++fy) {
            const int level0 = colsAt.at(fx) * rowsAt.at(fy);
            const int anc = ancXAt.at(fx) * ancYAt.at(fy);
            maxLevel0 = qMax(maxLevel0, level0);
            if (level0 + anc > worstTotal) {
                worstTotal = level0 + anc;
                worstLevel0 = level0;
                worstAnc = anc;
                worstCols = colsAt.at(fx);
                worstRows = rowsAt.at(fy);
                worstAncX = ancXAt.at(fx);
                worstAncY = ancYAt.at(fy);
                worstFx = fx;
                worstFy = fy;
            }
        }
    }

    // Verify the combination against the real model at that offset, so the
    // per-axis shortcut cannot quietly be wrong.
    mc.setViewport(base + worstFx, base + worstFy, W, H);
    QCOMPARE(grid.rowCount(), worstLevel0);
    QCOMPARE(distinctAncestors(&grid), worstAnc);

    const int C_worst = worstTotal;
    qDebug("AC-15.3a numerator, WORST-CASE OFFSET (swept over all %d x %d "
           "content offsets, TWO tile periods per axis so both index parities "
           "are covered; worst at +%d/+%d px): "
           "(i) viewport %.0f x %.0f px  (ii) alignment worst-case  "
           "(iii) zoom z=%d, mid-range, no world-edge clamp  "
           "(iv) z-1 ancestors INCLUDED  (v) motion class JUMP  "
           "=> level 0 = %d x %d = %d, distinct z-1 = %d x %d = %d, "
           "C_worst = %d  [DERIVED, UNMEASURED]",
           sweep, sweep, worstFx, worstFy, W, H, Z,
           worstCols, worstRows, worstLevel0, worstAncX, worstAncY, worstAnc,
           C_worst);

    // The expected ranges, reproduced by this tree's own geometry.
    QCOMPARE(maxLevel0, 66);            // 6 x 11 at kRing = 0
    QCOMPARE(worstLevel0, 66);
    QVERIFY2(worstAnc >= 18 && worstAnc <= 24,
             qPrintable(QString("worst-case z-1 ancestors = %1, expected 18-24")
                            .arg(worstAnc)));
    QVERIFY2(C_worst >= 84 && C_worst <= 90,
             qPrintable(QString("C_worst = %1, expected 84-90 (ADR-038)").arg(C_worst)));

    // ---- the queue bound is derived, not chosen ------------------------
    qDebug("ADR-038 C3 / MIT-POL-17(P1): TileLoader::kMaxPendingTiles = %d, "
           "2 x C_worst = %d, margin = %d",
           int(TileLoader::kMaxPendingTiles), 2 * C_worst,
           int(TileLoader::kMaxPendingTiles) - 2 * C_worst);
    QVERIFY2(int(TileLoader::kMaxPendingTiles) >= 2 * C_worst,
             qPrintable(QString("kMaxPendingTiles = %1 but 2 x C_worst = %2. "
                                "The queue bound is DERIVED as >= 2 x C_worst so a second "
                                "fresh viewport can never truncate the first; a change to "
                                "either factor RE-DERIVES it.")
                            .arg(int(TileLoader::kMaxPendingTiles))
                            .arg(2 * C_worst)));
}

void tst_TileGridModel::everyZoomLevel()
{
    for (int z = TileProvider::kZoomMin; z <= TileProvider::kZoomMax; ++z) {
        TileGridModel grid;
        MapController mc(&grid, nullptr);
        mc.setViewport(0, 0, 540, 960);
        mc.centerOn(52.52010, 13.40495, z);
        const Expected e = expectedSet(mc.contentX(), mc.contentY(), 540, 960, z);
        QVERIFY2(grid.rowCount() == e.count(),
                 qPrintable(QString("z=%1 got %2 expected %3")
                                .arg(z).arg(grid.rowCount()).arg(e.count())));
        for (int row = 0; row < grid.rowCount(); ++row) {
            QCOMPARE(roleOf(&grid, row, TileGridModel::TileZRole), z);
        }
    }
}

void tst_TileGridModel::onlyCurrentZoom()
{
    // Changing zoom replaces the set; tiles of the previous level are gone.
    // (The z-1 blur layer is a QML re-read of this model, so it adds no rows
    // here, though it does request the ancestor tiles.)
    TileGridModel grid;
    MapController mc(&grid, nullptr);
    mc.setViewport(0, 0, 540, 960);
    mc.centerOn(52.52010, 13.40495, 14);
    mc.zoomIn();
    QCOMPARE(mc.zoom(), 15);
    for (int row = 0; row < grid.rowCount(); ++row) {
        QCOMPARE(roleOf(&grid, row, TileGridModel::TileZRole), 15);
    }
    mc.zoomOut();
    mc.zoomOut();
    QCOMPARE(mc.zoom(), 13);
    for (int row = 0; row < grid.rowCount(); ++row) {
        QCOMPARE(roleOf(&grid, row, TileGridModel::TileZRole), 13);
    }
}

void tst_TileGridModel::sourceStringsAreIntegerOnly()
{
    TileGridModel grid;
    MapController mc(&grid, nullptr);
    mc.setViewport(0, 0, 540, 960);
    mc.centerOn(52.52010, 13.40495, 17);

    const QRegularExpression re(
        QStringLiteral("\\Aimage://sailtoilet-tiles/([0-9]{1,2})/([0-9]{1,7})/([0-9]{1,7})\\z"));
    QVERIFY(grid.rowCount() > 0);
    for (int row = 0; row < grid.rowCount(); ++row) {
        const QString src = grid.data(grid.index(row, 0), TileGridModel::SourceUrlRole).toString();
        const QRegularExpressionMatch m = re.match(src);
        QVERIFY2(m.hasMatch(), qPrintable(src));
        QCOMPARE(m.captured(1).toInt(), roleOf(&grid, row, TileGridModel::TileZRole));
        QCOMPARE(m.captured(2).toInt(), roleOf(&grid, row, TileGridModel::TileXRole));
        QCOMPARE(m.captured(3).toInt(), roleOf(&grid, row, TileGridModel::TileYRole));
    }
    // Role names are the ones the QML delegate binds to.
    const QHash<int, QByteArray> names = grid.roleNames();
    QCOMPARE(names.value(TileGridModel::TileZRole), QByteArray("tileZ"));
    QCOMPARE(names.value(TileGridModel::TileXRole), QByteArray("tileX"));
    QCOMPARE(names.value(TileGridModel::TileYRole), QByteArray("tileY"));
    QCOMPARE(names.value(TileGridModel::PixelXRole), QByteArray("pixelX"));
    QCOMPARE(names.value(TileGridModel::PixelYRole), QByteArray("pixelY"));
    QCOMPARE(names.value(TileGridModel::SourceUrlRole), QByteArray("sourceUrl"));
}

void tst_TileGridModel::panningDoesNotResetTheModel()
{
    TileGridModel grid;
    MapController mc(&grid, nullptr);
    mc.setViewport(0, 0, 540, 960);
    mc.centerOn(52.52010, 13.40495, 14);

    QSignalSpy resetSpy(&grid, SIGNAL(modelReset()));
    TST_VERIFY_SPY(resetSpy);
    QSignalSpy insertSpy(&grid, SIGNAL(rowsInserted(QModelIndex, int, int)));
    TST_VERIFY_SPY(insertSpy);
    QSignalSpy removeSpy(&grid, SIGNAL(rowsRemoved(QModelIndex, int, int)));
    TST_VERIFY_SPY(removeSpy);

    // One tile's worth of pan: rows come and go, the model never resets.
    mc.setViewport(mc.contentX() + 256, mc.contentY(), 540, 960);
    QCOMPARE(resetSpy.count(), 0);
    QVERIFY(insertSpy.count() > 0);
    QVERIFY(removeSpy.count() > 0);

    const Expected e = expectedSet(mc.contentX(), mc.contentY(), 540, 960, 14);
    QCOMPARE(grid.rowCount(), e.count());
}

void tst_TileGridModel::modelIsBoundedBySpanAtLowZoom()
{
    // At z=2 the world is 4x4 tiles = 1024x1024 px; a viewport larger than
    // the world must never produce an index outside [0, 3].
    TileGridModel grid;
    MapController mc(&grid, nullptr);
    mc.setViewport(0, 0, 1200, 1600);
    mc.centerOn(0.0, 0.0, 2);
    QCOMPARE(mc.zoom(), 2);
    QCOMPARE(grid.rowCount(), 4 * 4);
    for (int row = 0; row < grid.rowCount(); ++row) {
        QVERIFY(roleOf(&grid, row, TileGridModel::TileXRole) >= 0);
        QVERIFY(roleOf(&grid, row, TileGridModel::TileXRole) < 4);
        QVERIFY(roleOf(&grid, row, TileGridModel::TileYRole) >= 0);
        QVERIFY(roleOf(&grid, row, TileGridModel::TileYRole) < 4);
    }
    // Zoom below the minimum is refused, so 1<<z can never go negative.
    mc.zoomOut();
    QCOMPARE(mc.zoom(), TileProvider::kZoomMin);
}

void tst_TileGridModel::noApiEnumeratesAnAreaOrRange()
{
    // The only way to populate the model is setTiles() from MapController's
    // single viewport computation: no bbox, zoom-range or prefetch entry point
    // may exist on the meta-object.
    const QMetaObject *mo = &TileGridModel::staticMetaObject;
    for (int i = 0; i < mo->methodCount(); ++i) {
        const QByteArray name = mo->method(i).name().toLower();
        QVERIFY2(!name.contains("prefetch"), name.constData());
        QVERIFY2(!name.contains("download"), name.constData());
        QVERIFY2(!name.contains("area"), name.constData());
        QVERIFY2(!name.contains("range"), name.constData());
        QVERIFY2(!name.contains("offline"), name.constData());
    }
    const QMetaObject *cmo = &MapController::staticMetaObject;
    for (int i = 0; i < cmo->methodCount(); ++i) {
        const QByteArray name = cmo->method(i).name().toLower();
        QVERIFY2(!name.contains("prefetch"), name.constData());
        QVERIFY2(!name.contains("download"), name.constData());
        QVERIFY2(!name.contains("offline"), name.constData());
    }
}

// The QML-visible surfaces of MapController and of the uncreatable
// TileGridModel (reached as MapController.tileGrid) are exactly the
// allowlisted ones (tests/qmlsurface/QmlSurfaceAllowlist.h).
void tst_TileGridModel::qmlSurfaceIsExactlyTheAllowlist()
{
    {
        QString why;
        QVERIFY2(assertQmlSurface(MapController::staticMetaObject, &why), qPrintable(why));
    }
    {
        QString why;
        QVERIFY2(assertQmlSurface(TileGridModel::staticMetaObject, &why), qPrintable(why));
    }
}

// retryFailedTiles() is a private slot connected by name via
// SLOT(retryFailedTiles()); a rename would fail silently, so the name is
// pinned here.
void tst_TileGridModel::retryFailedTilesIsAPrivateSlotReachableByName()
{
    const QMetaObject *mo = &MapController::staticMetaObject;
    const int idx = mo->indexOfSlot("retryFailedTiles()");
    QVERIFY2(idx >= 0, "MapController connects networkResumed() to SLOT(retryFailedTiles()) BY NAME");
    QCOMPARE(mo->method(idx).access(), QMetaMethod::Private);

    TileGridModel grid;
    MapController mc(&grid, nullptr);
    const int before = mc.tileRetryGeneration();
    QVERIFY(QMetaObject::invokeMethod(&mc, "retryFailedTiles", Qt::DirectConnection));
    QCOMPARE(mc.tileRetryGeneration(), before + 1);
}

QTEST_MAIN(tst_TileGridModel)
#include "tst_tilegridmodel.moc"
