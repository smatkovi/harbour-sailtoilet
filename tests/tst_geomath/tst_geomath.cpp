// GeoMath: haversine, bearing, bounding boxes and the 0.01-degree privacy
// grid. The key case is testQueryBoxAlwaysContainsCircle(): snapping the
// search centre to a grid-cell centre never loses a result inside the radius.

#include <QtTest>
#include <QObject>

#include <cmath>

#include "GeoMath.h"
#include "support/TestWiring.h"

namespace {

const double kPi = 3.14159265358979323846;
const double kR = 6371008.8;    // must match GeoMath's sphere

double toRad(double d) { return d * kPi / 180.0; }
double toDeg(double r) { return r * 180.0 / kPi; }

// Independent great-circle distance via the spherical law of cosines. This
// is algebraically a different formula from the haversine under test, so
// agreement between them is evidence, not a tautology.
double lawOfCosinesMetres(double lat1, double lon1, double lat2, double lon2)
{
    const double p1 = toRad(lat1);
    const double p2 = toRad(lat2);
    const double dl = toRad(lon2 - lon1);
    double x = std::sin(p1) * std::sin(p2) + std::cos(p1) * std::cos(p2) * std::cos(dl);
    if (x > 1.0) x = 1.0;
    if (x < -1.0) x = -1.0;
    return std::acos(x) * kR;
}

// Destination point at `distM` along `bearingDeg` from (lat, lon), on the
// same sphere. Used to walk the rim of a circle in the property test.
void destination(double lat, double lon, double bearingDeg, double distM,
                 double *outLat, double *outLon)
{
    const double p1 = toRad(lat);
    const double l1 = toRad(lon);
    const double th = toRad(bearingDeg);
    const double d = distM / kR;

    const double p2 = std::asin(std::sin(p1) * std::cos(d)
                                + std::cos(p1) * std::sin(d) * std::cos(th));
    const double l2 = l1 + std::atan2(std::sin(th) * std::sin(d) * std::cos(p1),
                                      std::cos(d) - std::sin(p1) * std::sin(p2));
    *outLat = toDeg(p2);
    *outLon = toDeg(l2);
}

} // namespace

class tst_GeoMath : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { TST_INSTALL_WIRING_MESSAGE_HANDLER(); }
    void testHaversineFixtures_data();
    void testHaversineFixtures();
    void testHaversineDegenerate();
    void testHaversineRejectsBadInput();

    void testBearingCardinalDirections_data();
    void testBearingCardinalDirections();
    void testBearingFixtures();
    void testBearingRejectsBadInput();

    void testBoxForRadius();
    void testBoxForRadiusRejectsBadInput();

    void testSnapCentreCellCentre_data();
    void testSnapCentreCellCentre();
    void testSnapCentreNegativeCoordinates();
    void testSnapCentreAntimeridian();
    void testSnapCentreLatitudeClamp();
    void testSnapCentreRejectsNonFinite();

    void testQueryBoxShape();
    void testQueryBoxRejectsBadInput();
    void testQueryBoxAlwaysContainsCircle();
};

// ---- haversine -------------------------------------------------------

void tst_GeoMath::testHaversineFixtures_data()
{
    QTest::addColumn<double>("lat1");
    QTest::addColumn<double>("lon1");
    QTest::addColumn<double>("lat2");
    QTest::addColumn<double>("lon2");
    QTest::addColumn<double>("expectedM");

    // Analytic: one degree of arc on a sphere of radius 6371008.8 m.
    QTest::newRow("one degree of longitude on the equator") << 0.0 << 0.0 << 0.0 << 1.0 << 111195.080;
    QTest::newRow("one degree of latitude on the meridian") << 0.0 << 0.0 << 1.0 << 0.0 << 111195.080;
    // Analytic: antipodal points are half the circumference apart.
    QTest::newRow("antipodal on the equator") << 0.0 << 0.0 << 0.0 << 180.0 << 20015114.442;

    // Published city pairs (great-circle, not flight distance).
    QTest::newRow("Berlin to Paris") << 52.5200 << 13.4050 << 48.8566 << 2.3522 << 877464.538;
    QTest::newRow("JFK to Heathrow") << 40.6413 << -73.7781 << 51.4700 << -0.4543 << 5540018.970;
    QTest::newRow("Sydney to Tokyo") << -33.8688 << 151.2093 << 35.6762 << 139.6503 << 7825829.426;
    // A walking-scale distance, which is the range this app actually uses.
    QTest::newRow("100 m due north") << 52.5200 << 13.4050 << 52.5209 << 13.4050 << 100.076;
}

void tst_GeoMath::testHaversineFixtures()
{
    QFETCH(double, lat1);
    QFETCH(double, lon1);
    QFETCH(double, lat2);
    QFETCH(double, lon2);
    QFETCH(double, expectedM);

    const double got = GeoMath::haversineMetres(lat1, lon1, lat2, lon2);
    QVERIFY(std::isfinite(got));
    // 1 m over distances up to 20 000 km.
    QVERIFY2(std::fabs(got - expectedM) < 1.0,
             qPrintable(QString("expected %1 m, got %2 m").arg(expectedM).arg(got)));

    // Cross-check against the independent law-of-cosines implementation.
    QVERIFY(std::fabs(got - lawOfCosinesMetres(lat1, lon1, lat2, lon2)) < 1.0);

    // Symmetry.
    QVERIFY(std::fabs(got - GeoMath::haversineMetres(lat2, lon2, lat1, lon1)) < 1e-6);
}

void tst_GeoMath::testHaversineDegenerate()
{
    QCOMPARE(GeoMath::haversineMetres(52.52, 13.405, 52.52, 13.405), 0.0);
    // Near-antipodal: the sqrt(1 - a) term must not go NaN.
    const double d = GeoMath::haversineMetres(0.0, 0.0, 0.0, 179.9999999);
    QVERIFY(std::isfinite(d));
    QVERIFY(d > 20015000.0);
}

void tst_GeoMath::testHaversineRejectsBadInput()
{
    QVERIFY(std::isnan(GeoMath::haversineMetres(qQNaN(), 0.0, 0.0, 0.0)));
    QVERIFY(std::isnan(GeoMath::haversineMetres(0.0, qQNaN(), 0.0, 0.0)));
    QVERIFY(std::isnan(GeoMath::haversineMetres(0.0, 0.0, qInf(), 0.0)));
    QVERIFY(std::isnan(GeoMath::haversineMetres(0.0, 0.0, 0.0, -qInf())));
    QVERIFY(std::isnan(GeoMath::haversineMetres(91.0, 0.0, 0.0, 0.0)));
    QVERIFY(std::isnan(GeoMath::haversineMetres(0.0, 181.0, 0.0, 0.0)));
    QVERIFY(std::isnan(GeoMath::haversineMetres(0.0, 0.0, -90.001, 0.0)));
}

// ---- bearing ---------------------------------------------------------

void tst_GeoMath::testBearingCardinalDirections_data()
{
    QTest::addColumn<double>("lat2");
    QTest::addColumn<double>("lon2");
    QTest::addColumn<double>("expectedDeg");

    // From (0, 0). North-referenced, clockwise, [0, 360).
    QTest::newRow("due north") << 1.0 << 0.0 << 0.0;
    QTest::newRow("due east") << 0.0 << 1.0 << 90.0;
    QTest::newRow("due south") << -1.0 << 0.0 << 180.0;
    QTest::newRow("due west") << 0.0 << -1.0 << 270.0;
}

void tst_GeoMath::testBearingCardinalDirections()
{
    QFETCH(double, lat2);
    QFETCH(double, lon2);
    QFETCH(double, expectedDeg);

    const double got = GeoMath::bearingDegrees(0.0, 0.0, lat2, lon2);
    QVERIFY(std::isfinite(got));
    QVERIFY(got >= 0.0 && got < 360.0);
    QVERIFY2(std::fabs(got - expectedDeg) < 1e-6,
             qPrintable(QString("expected %1, got %2").arg(expectedDeg).arg(got)));
}

void tst_GeoMath::testBearingFixtures()
{
    // Published initial great-circle bearings.
    QVERIFY(std::fabs(GeoMath::bearingDegrees(52.5200, 13.4050, 48.8566, 2.3522) - 246.7434) < 0.001);
    QVERIFY(std::fabs(GeoMath::bearingDegrees(40.6413, -73.7781, 51.4700, -0.4543) - 51.3525) < 0.001);
    QVERIFY(std::fabs(GeoMath::bearingDegrees(-33.8688, 151.2093, 35.6762, 139.6503) - 350.0490) < 0.001);

    // Always normalised into [0, 360), never negative.
    for (int i = 0; i < 360; ++i) {
        double lat = 0.0;
        double lon = 0.0;
        destination(48.0, 11.0, double(i), 5000.0, &lat, &lon);
        const double b = GeoMath::bearingDegrees(48.0, 11.0, lat, lon);
        QVERIFY(b >= 0.0 && b < 360.0);
        double diff = std::fabs(b - double(i));
        if (diff > 180.0) diff = 360.0 - diff;
        QVERIFY2(diff < 0.01, qPrintable(QString("bearing %1 round-tripped to %2").arg(i).arg(b)));
    }

    // Identical points have no defined bearing; report north rather than NaN.
    QCOMPARE(GeoMath::bearingDegrees(52.52, 13.405, 52.52, 13.405), 0.0);
}

void tst_GeoMath::testBearingRejectsBadInput()
{
    QVERIFY(std::isnan(GeoMath::bearingDegrees(qQNaN(), 0.0, 1.0, 1.0)));
    QVERIFY(std::isnan(GeoMath::bearingDegrees(0.0, 0.0, qInf(), 1.0)));
    QVERIFY(std::isnan(GeoMath::bearingDegrees(0.0, 0.0, 1.0, 200.0)));
}

// ---- boxForRadius ----------------------------------------------------

void tst_GeoMath::testBoxForRadius()
{
    const BBox b = GeoMath::boxForRadius(52.52, 13.405, 1000);
    QVERIFY(b.isValid());
    QVERIFY(b.contains(52.52, 13.405));

    // Centred on the true position.
    QVERIFY(std::fabs((b.south + b.north) / 2.0 - 52.52) < 1e-9);
    QVERIFY(std::fabs((b.west + b.east) / 2.0 - 13.405) < 1e-9);

    // A point 1000 m north is inside; a point 2000 m north is not.
    double lat = 0.0;
    double lon = 0.0;
    destination(52.52, 13.405, 0.0, 999.0, &lat, &lon);
    QVERIFY(b.contains(lat, lon));
    destination(52.52, 13.405, 0.0, 2000.0, &lat, &lon);
    QVERIFY(!b.contains(lat, lon));

    // Longitude extent widens with latitude; latitude extent does not.
    const BBox equator = GeoMath::boxForRadius(0.0, 0.0, 1000);
    const BBox north = GeoMath::boxForRadius(60.0, 0.0, 1000);
    QVERIFY((north.east - north.west) > (equator.east - equator.west) * 1.9);
    QVERIFY(std::fabs((north.north - north.south) - (equator.north - equator.south)) < 1e-9);

    // A radius that grows the box grows both axes monotonically.
    const BBox small = GeoMath::boxForRadius(52.52, 13.405, 500);
    const BBox big = GeoMath::boxForRadius(52.52, 13.405, 5000);
    QVERIFY(big.north > small.north && big.south < small.south);
    QVERIFY(big.east > small.east && big.west < small.west);
}

void tst_GeoMath::testBoxForRadiusRejectsBadInput()
{
    QVERIFY(!GeoMath::boxForRadius(qQNaN(), 13.4, 1000).isValid());
    QVERIFY(!GeoMath::boxForRadius(52.5, qInf(), 1000).isValid());
    QVERIFY(!GeoMath::boxForRadius(52.5, 13.4, 0).isValid());
    QVERIFY(!GeoMath::boxForRadius(52.5, 13.4, -1000).isValid());
    QVERIFY(!GeoMath::boxForRadius(52.5, 13.4, GeoMath::kMaxRadiusM + 1).isValid());
    QVERIFY(!GeoMath::boxForRadius(95.0, 13.4, 1000).isValid());
    QVERIFY(!GeoMath::boxForRadius(52.5, 200.0, 1000).isValid());
}

// ---- the 0.01-degree privacy grid ------------------------------------

void tst_GeoMath::testSnapCentreCellCentre_data()
{
    QTest::addColumn<double>("lat");
    QTest::addColumn<double>("lon");
    QTest::addColumn<int>("latIdx");
    QTest::addColumn<int>("lonIdx");

    QTest::newRow("Berlin") << 52.5200 << 13.4050 << 5252 << 1340;
    QTest::newRow("bottom edge of a cell") << 52.5200 << 13.4000 << 5252 << 1340;
    QTest::newRow("top edge of a cell") << 52.52999 << 13.40999 << 5252 << 1340;
    QTest::newRow("next cell up") << 52.5300 << 13.4100 << 5253 << 1341;
    QTest::newRow("origin") << 0.0 << 0.0 << 0 << 0;
}

void tst_GeoMath::testSnapCentreCellCentre()
{
    QFETCH(double, lat);
    QFETCH(double, lon);
    QFETCH(int, latIdx);
    QFETCH(int, lonIdx);

    const GeoMath::Snapped s = GeoMath::snapCentre(lat, lon);
    QCOMPARE(s.latIdx, latIdx);
    QCOMPARE(s.lonIdx, lonIdx);

    // The snapped point is the cell centre, not the cell corner.
    QVERIFY(std::fabs(s.lat - (double(latIdx) + 0.5) * 0.01) < 1e-12);
    QVERIFY(std::fabs(s.lon - (double(lonIdx) + 0.5) * 0.01) < 1e-12);

    // And the true position is inside its own cell.
    QVERIFY(std::fabs(s.lat - lat) <= 0.005 + 1e-9);
    QVERIFY(std::fabs(s.lon - lon) <= 0.005 + 1e-9);
}

void tst_GeoMath::testSnapCentreNegativeCoordinates()
{
    // floor(), not truncation: -0.004 belongs to cell -1 (centre -0.005),
    // not to cell 0. Truncation would fold the cells either side of the
    // equator into one, leaking a bit of position and breaking the cache key.
    GeoMath::Snapped s = GeoMath::snapCentre(-0.004, -0.004);
    QCOMPARE(s.latIdx, -1);
    QCOMPARE(s.lonIdx, -1);
    QVERIFY(std::fabs(s.lat - (-0.005)) < 1e-12);
    QVERIFY(std::fabs(s.lon - (-0.005)) < 1e-12);

    s = GeoMath::snapCentre(-33.8688, -70.6693);
    QCOMPARE(s.latIdx, -3387);
    QCOMPARE(s.lonIdx, -7067);
    QVERIFY(std::fabs(s.lat - (-33.865)) < 1e-9);
    QVERIFY(std::fabs(s.lon - (-70.665)) < 1e-9);
    QVERIFY(std::fabs(s.lat - (-33.8688)) <= 0.005 + 1e-9);
    QVERIFY(std::fabs(s.lon - (-70.6693)) <= 0.005 + 1e-9);

    // Cells either side of the prime meridian must be distinct.
    QVERIFY(GeoMath::snapCentre(0.0, -0.001).lonIdx != GeoMath::snapCentre(0.0, 0.001).lonIdx);
}

void tst_GeoMath::testSnapCentreAntimeridian()
{
    // +180 is wrapped to -180 so a longitude and its cell index are
    // single-valued; -180 stays put.
    QCOMPARE(GeoMath::snapCentre(0.0, 180.0).lonIdx, GeoMath::snapCentre(0.0, -180.0).lonIdx);
    QCOMPARE(GeoMath::snapCentre(0.0, -180.0).lonIdx, -18000);
    QVERIFY(std::fabs(GeoMath::snapCentre(0.0, -180.0).lon - (-179.995)) < 1e-9);

    const GeoMath::Snapped east = GeoMath::snapCentre(-16.5, 179.9999);
    QCOMPARE(east.lonIdx, 17999);
    QVERIFY(east.lon >= -180.0 && east.lon <= 180.0);
    QVERIFY(std::fabs(east.lon - 179.995) < 1e-9);

    // The box is clamped at the date line rather than straddling it, which
    // BBox cannot express. It must still be a valid box.
    const BBox b = GeoMath::queryBox(east, 1000);
    QVERIFY(b.isValid());
    QCOMPARE(b.east, 180.0);
    QVERIFY(b.west < 180.0);
}

void tst_GeoMath::testSnapCentreLatitudeClamp()
{
    // Latitude is clamped to +/-85 before snapping: Web Mercator is
    // undefined beyond that and a cell centred at 89.995 would produce a
    // query box crossing the pole.
    // The clamp lands the position on the boundary cell; the cell centre is
    // then half a cell beyond the clamp, which is expected and harmless.
    const GeoMath::Snapped nPole = GeoMath::snapCentre(89.9, 10.0);
    QCOMPARE(nPole.latIdx, 8500);
    QVERIFY(std::fabs(nPole.lat - 85.005) < 1e-9);

    const GeoMath::Snapped sPole = GeoMath::snapCentre(-89.9, 10.0);
    QVERIFY(sPole.lat >= -86.0);
    QCOMPARE(sPole.latIdx, -8500);

    for (int r = 0; r < 4; ++r) {
        static const int radii[] = { 500, 1000, 2000, 5000 };
        QVERIFY(GeoMath::queryBox(nPole, radii[r]).isValid());
        QVERIFY(GeoMath::queryBox(sPole, radii[r]).isValid());
        QVERIFY(GeoMath::queryBox(nPole, radii[r]).north <= 90.0);
        QVERIFY(GeoMath::queryBox(sPole, radii[r]).south >= -90.0);
    }
}

void tst_GeoMath::testSnapCentreRejectsNonFinite()
{
    QVERIFY(std::isnan(GeoMath::snapCentre(qQNaN(), 10.0).lat));
    QVERIFY(std::isnan(GeoMath::snapCentre(10.0, qInf()).lon));
    QVERIFY(!GeoMath::queryBox(GeoMath::snapCentre(qQNaN(), qQNaN()), 1000).isValid());
}

// ---- queryBox --------------------------------------------------------

void tst_GeoMath::testQueryBoxShape()
{
    const GeoMath::Snapped s = GeoMath::snapCentre(52.5200, 13.4050);
    const BBox b = GeoMath::queryBox(s, 1000);
    QVERIFY(b.isValid());

    // Centred on the snapped centre, never on the true position.
    QVERIFY(std::fabs((b.south + b.north) / 2.0 - s.lat) < 1e-9);
    QVERIFY(std::fabs((b.west + b.east) / 2.0 - s.lon) < 1e-9);
    QVERIFY(std::fabs((b.south + b.north) / 2.0 - 52.5200) > 1e-6);

    // Half a cell of margin on top of the radius, per axis.
    const double halfLat = (b.north - b.south) / 2.0;
    QVERIFY(halfLat > 0.005 + 1000.0 / 111320.0);
    QVERIFY(halfLat < 0.005 + 1000.0 / 110000.0);

    // Same cell + same radius => byte-identical box, which is what makes
    // query-area deduplication work.
    const BBox again = GeoMath::queryBox(GeoMath::snapCentre(52.5249, 13.4099), 1000);
    QCOMPARE(again.south, b.south);
    QCOMPARE(again.west, b.west);
    QCOMPARE(again.north, b.north);
    QCOMPARE(again.east, b.east);
}

void tst_GeoMath::testQueryBoxRejectsBadInput()
{
    const GeoMath::Snapped s = GeoMath::snapCentre(52.52, 13.405);
    QVERIFY(!GeoMath::queryBox(s, 0).isValid());
    QVERIFY(!GeoMath::queryBox(s, -1).isValid());
    QVERIFY(!GeoMath::queryBox(s, GeoMath::kMaxRadiusM + 1).isValid());

    GeoMath::Snapped bogus;
    bogus.lat = 500.0;
    bogus.lon = 0.0;
    QVERIFY(!GeoMath::queryBox(bogus, 1000).isValid());
}

// For every true position P and radius r, circle(P, r) lies entirely inside
// queryBox(snapCentre(P), r): the privacy snapping never costs a result
// inside the user's radius.
//
// Walked over a lattice of positions (cell centres, corners and near-edges,
// all four quadrants, low to high latitude) x all four radii x 360 bearings
// around the rim.
void tst_GeoMath::testQueryBoxAlwaysContainsCircle()
{
    static const int radii[] = { 500, 1000, 2000, 5000 };

    // Longitudes are kept away from +/-180: BBox cannot express a box that
    // straddles the antimeridian, so within ~11 km of the date line the box
    // is clamped and the property genuinely does not hold. That limitation
    // is asserted separately in testSnapCentreAntimeridian().
    static const double baseLats[] = { 0.0, 0.004, -0.004, 12.34, -12.34,
                                       48.137, -33.8688, 60.17, -41.29,
                                       78.5, -78.5, 84.9, -84.9 };
    static const double baseLons[] = { 0.0, 0.004, -0.004, 13.405, -70.6693,
                                       151.209, -122.419, 100.5, -0.1276,
                                       179.0, -179.0 };

    // Sub-cell offsets: dead centre, both edges, both corners-ish.
    static const double offsets[] = { 0.0, 0.0049999, -0.0049999, 0.0025, -0.0025 };

    int checked = 0;
    for (size_t li = 0; li < sizeof(baseLats) / sizeof(baseLats[0]); ++li) {
        for (size_t oi = 0; oi < sizeof(offsets) / sizeof(offsets[0]); ++oi) {
            const double lat = baseLats[li] + offsets[oi];
            if (lat < -85.0 || lat > 85.0) {
                continue;   // clamped by design; see testSnapCentreLatitudeClamp
            }
            for (size_t gi = 0; gi < sizeof(baseLons) / sizeof(baseLons[0]); ++gi) {
                for (size_t oj = 0; oj < sizeof(offsets) / sizeof(offsets[0]); ++oj) {
                    const double lon = baseLons[gi] + offsets[oj];
                    if (std::fabs(lon) > 178.0) {
                        continue;   // antimeridian clamp; see above
                    }

                    const GeoMath::Snapped s = GeoMath::snapCentre(lat, lon);

                    // Sanity: the true position really is inside its cell.
                    QVERIFY(std::fabs(s.lat - lat) <= 0.005 + 1e-9);
                    QVERIFY(std::fabs(s.lon - lon) <= 0.005 + 1e-9);

                    for (size_t ri = 0; ri < sizeof(radii) / sizeof(radii[0]); ++ri) {
                        const BBox box = GeoMath::queryBox(s, radii[ri]);
                        QVERIFY2(box.isValid(),
                                 qPrintable(QString("invalid box at %1,%2 r%3")
                                            .arg(lat).arg(lon).arg(radii[ri])));

                        for (int b = 0; b < 360; ++b) {
                            double rimLat = 0.0;
                            double rimLon = 0.0;
                            destination(lat, lon, double(b), double(radii[ri]),
                                        &rimLat, &rimLon);
                            QVERIFY2(box.contains(rimLat, rimLon),
                                     qPrintable(QString("r=%1 m, bearing %2 from %3,%4 "
                                                        "landed at %5,%6 outside "
                                                        "[S %7 W %8 N %9 E %10]")
                                                .arg(radii[ri]).arg(b)
                                                .arg(lat, 0, 'f', 6).arg(lon, 0, 'f', 6)
                                                .arg(rimLat, 0, 'f', 6).arg(rimLon, 0, 'f', 6)
                                                .arg(box.south, 0, 'f', 6).arg(box.west, 0, 'f', 6)
                                                .arg(box.north, 0, 'f', 6).arg(box.east, 0, 'f', 6)));
                            ++checked;
                        }
                    }
                }
            }
        }
    }
    // Guard against the loops silently skipping everything.
    QVERIFY2(checked > 100000, qPrintable(QString("only %1 rim points checked").arg(checked)));
}

QTEST_APPLESS_MAIN(tst_GeoMath)
#include "tst_geomath.moc"
