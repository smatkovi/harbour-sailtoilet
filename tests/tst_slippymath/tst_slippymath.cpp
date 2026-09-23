// SlippyMath: tile <-> world <-> geo round trips, zoom clamps, antimeridian
// wrap and pole clamp.

#include <QtTest>
#include <cmath>

#include "geo/SlippyMath.h"
#include "map/TileProvider.h"
#include "support/TestWiring.h"

class tst_SlippyMath : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase() { TST_INSTALL_WIRING_MESSAGE_HANDLER(); }
    void constantsMatchTileProvider();
    void worldPixelsAndSpan();
    void lonRoundTrip_data();
    void lonRoundTrip();
    void latRoundTrip_data();
    void latRoundTrip();
    void knownTileIndices();
    void zoomClamp();
    void poleClamp();
    void antimeridian();
    void tileIndicesStayInRange();
    void degenerateInput();
};

void tst_SlippyMath::constantsMatchTileProvider()
{
    QCOMPARE(SlippyMath::kTileSize, TileProvider::kTileSize);
    QCOMPARE(SlippyMath::kZoomMin, TileProvider::kZoomMin);
    QCOMPARE(SlippyMath::kZoomMax, TileProvider::kZoomMax);
    QVERIFY(TileProvider::kZoomDefault >= TileProvider::kZoomMin);
    QVERIFY(TileProvider::kZoomDefault <= TileProvider::kZoomMax);
    QCOMPARE(TileProvider::kZoomDefault, 14);
}

void tst_SlippyMath::worldPixelsAndSpan()
{
    for (int z = SlippyMath::kZoomMin; z <= SlippyMath::kZoomMax; ++z) {
        QCOMPARE(SlippyMath::tilesAcross(z), 1 << z);
        QCOMPARE(SlippyMath::worldPixels(z), 256.0 * double(1 << z));
    }
    QCOMPARE(SlippyMath::worldPixels(14), 256.0 * 16384.0);
}

void tst_SlippyMath::lonRoundTrip_data()
{
    QTest::addColumn<double>("lon");
    QTest::newRow("zero") << 0.0;
    QTest::newRow("berlin") << 13.40495;
    QTest::newRow("west") << -122.41942;
    QTest::newRow("near-west-edge") << -179.999999;
    QTest::newRow("near-east-edge") << 179.999999;
    QTest::newRow("small-neg") << -0.1275;
}

void tst_SlippyMath::lonRoundTrip()
{
    QFETCH(double, lon);
    for (int z = SlippyMath::kZoomMin; z <= SlippyMath::kZoomMax; ++z) {
        const double back = SlippyMath::lonAtWorldX(SlippyMath::worldX(lon, z), z);
        QVERIFY2(std::fabs(back - lon) < 1e-9,
                 qPrintable(QString("z=%1 got %2").arg(z).arg(back, 0, 'g', 17)));
    }
}

void tst_SlippyMath::latRoundTrip_data()
{
    QTest::addColumn<double>("lat");
    QTest::newRow("equator") << 0.0;
    QTest::newRow("berlin") << 52.52010;
    QTest::newRow("south") << -33.86880;
    QTest::newRow("high-north") << 85.0;
    QTest::newRow("high-south") << -85.0;
}

void tst_SlippyMath::latRoundTrip()
{
    QFETCH(double, lat);
    for (int z = SlippyMath::kZoomMin; z <= SlippyMath::kZoomMax; ++z) {
        const double back = SlippyMath::latAtWorldY(SlippyMath::worldY(lat, z), z);
        QVERIFY2(std::fabs(back - lat) < 1e-7,
                 qPrintable(QString("z=%1 got %2").arg(z).arg(back, 0, 'g', 17)));
    }
}

void tst_SlippyMath::knownTileIndices()
{
    // Published OSM tile for Berlin Mitte at z=14.
    QCOMPARE(SlippyMath::tileXAt(13.40495, 14), 8802);
    QCOMPARE(SlippyMath::tileYAt(52.52010, 14), 5373);

    // Origin corner and the world centre.
    QCOMPARE(SlippyMath::tileXAt(-180.0, 5), 0);
    QCOMPARE(SlippyMath::tileYAt(85.05112878, 5), 0);
    QCOMPARE(SlippyMath::tileXAt(0.0, 2), 2);
    QCOMPARE(SlippyMath::tileYAt(0.0, 2), 2);

    // World-pixel of the origin corner is (0,0) at every zoom.
    for (int z = SlippyMath::kZoomMin; z <= SlippyMath::kZoomMax; ++z) {
        QVERIFY(std::fabs(SlippyMath::worldX(-180.0, z)) < 1e-9);
        // The clamp latitude is the top edge to within a pixel (the
        // constant is a rounded decimal, so it is not bit-exact).
        QVERIFY(std::fabs(SlippyMath::worldY(85.05112878, z)) < 1.0);
    }
}

void tst_SlippyMath::zoomClamp()
{
    QCOMPARE(SlippyMath::clampZoom(-100), SlippyMath::kZoomMin);
    QCOMPARE(SlippyMath::clampZoom(0), SlippyMath::kZoomMin);
    QCOMPARE(SlippyMath::clampZoom(1), SlippyMath::kZoomMin);
    QCOMPARE(SlippyMath::clampZoom(2), 2);
    QCOMPARE(SlippyMath::clampZoom(19), 19);
    QCOMPARE(SlippyMath::clampZoom(20), SlippyMath::kZoomMax);
    QCOMPARE(SlippyMath::clampZoom(1 << 20), SlippyMath::kZoomMax);
    // Out-of-range zooms must never produce a negative or overflowing span.
    QCOMPARE(SlippyMath::tilesAcross(-5), 1 << SlippyMath::kZoomMin);
    QCOMPARE(SlippyMath::tilesAcross(64), 1 << SlippyMath::kZoomMax);
}

void tst_SlippyMath::poleClamp()
{
    QCOMPARE(SlippyMath::clampLatitude(90.0), SlippyMath::kLatClamp);
    QCOMPARE(SlippyMath::clampLatitude(-90.0), -SlippyMath::kLatClamp);
    QCOMPARE(SlippyMath::clampLatitude(1.0e9), SlippyMath::kLatClamp);
    QCOMPARE(SlippyMath::worldY(90.0, 14), SlippyMath::worldY(SlippyMath::kLatClamp, 14));
    QCOMPARE(SlippyMath::worldY(-90.0, 14), SlippyMath::worldY(-SlippyMath::kLatClamp, 14));
    // The clamped world stays inside [0, worldPixels].
    for (int z = SlippyMath::kZoomMin; z <= SlippyMath::kZoomMax; ++z) {
        const double wp = SlippyMath::worldPixels(z);
        QVERIFY(SlippyMath::worldY(90.0, z) >= -1.0);
        QVERIFY(SlippyMath::worldY(-90.0, z) <= wp + 1.0);
    }
}

void tst_SlippyMath::antimeridian()
{
    QCOMPARE(SlippyMath::wrapLongitude(180.0), -180.0);
    QCOMPARE(SlippyMath::wrapLongitude(-180.0), -180.0);
    QCOMPARE(SlippyMath::wrapLongitude(190.0), -170.0);
    QCOMPARE(SlippyMath::wrapLongitude(-190.0), 170.0);
    QCOMPARE(SlippyMath::wrapLongitude(540.0), -180.0);
    QVERIFY(std::fabs(SlippyMath::wrapLongitude(360.0 + 13.4) - 13.4) < 1e-9);

    // 180 and -180 are the same meridian, so the same world pixel.
    QCOMPARE(SlippyMath::worldX(180.0, 10), SlippyMath::worldX(-180.0, 10));
    // The inverse never returns +180.
    const double wp = SlippyMath::worldPixels(10);
    QVERIFY(SlippyMath::lonAtWorldX(wp, 10) < 180.0);
    QCOMPARE(SlippyMath::lonAtWorldX(wp, 10), -180.0);
}

void tst_SlippyMath::tileIndicesStayInRange()
{
    for (int z = SlippyMath::kZoomMin; z <= SlippyMath::kZoomMax; ++z) {
        const int span = SlippyMath::tilesAcross(z);
        const double lons[] = { -180.0, -179.9999999, -0.0001, 0.0, 179.9999999, 180.0, 361.0 };
        const double lats[] = { 90.0, 85.05112878, 0.0, -85.05112878, -90.0, -1.0e6 };
        for (int i = 0; i < 7; ++i) {
            const int tx = SlippyMath::tileXAt(lons[i], z);
            QVERIFY(tx >= 0 && tx < span);
        }
        for (int i = 0; i < 6; ++i) {
            const int ty = SlippyMath::tileYAt(lats[i], z);
            QVERIFY(ty >= 0 && ty < span);
        }
    }
}

void tst_SlippyMath::degenerateInput()
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    QCOMPARE(SlippyMath::clampLatitude(nan), 0.0);
    QCOMPARE(SlippyMath::wrapLongitude(nan), 0.0);
    QCOMPARE(SlippyMath::wrapLongitude(1.0e300), 0.0); // must not loop
    QCOMPARE(SlippyMath::tileXAt(nan, 14), SlippyMath::tileXAt(0.0, 14));
}

QTEST_MAIN(tst_SlippyMath)
#include "tst_slippymath.moc"
