// GeoMath.cpp — see GeoMath.h.

#include "GeoMath.h"

#include <algorithm>
#include <cmath>

// Out-of-line definition for the in-class static const int (ODR).
const int GeoMath::kMaxRadiusM;

namespace {

const double kPi = 3.14159265358979323846;

// WGS84 mean radius. Used for haversine/bearing only.
const double kEarthMeanRadiusM = 6371008.8;

// Metres per degree, used only to size bounding boxes. Computed on the same
// mean sphere haversineMetres() uses, so "within r metres" means the same
// thing for the box as for the distance. The common round figure 111320
// (WGS84 semi-major axis) would make the box slightly too small.
const double kMetresPerDegree = 111195.0802335329;   // pi * 6371008.8 / 180

// The extents equal the worst-case rim point exactly, so last-ulp noise could
// put a rim point just outside the box. 0.02 % of slack (1 m at 5000 m).
const double kBoxSafety = 1.0002;

// Half a grid cell, in degrees.
const double kGridDeg = 0.01;
const double kHalfCellDeg = kGridDeg / 2.0;

// Web Mercator is undefined beyond this; also keeps queryBox from producing
// a north/south bound outside +/-90.
const double kMaxAbsLat = 85.0;

// cos(phi) floor. Never engages at |phi| <= 85 (cos = 0.087); kept as a
// guard against a future change to kMaxAbsLat.
const double kMinCos = 0.01;

double toRad(double deg) { return deg * kPi / 180.0; }
double toDeg(double rad) { return rad * 180.0 / kPi; }

bool latOk(double lat) { return std::isfinite(lat) && lat >= -90.0 && lat <= 90.0; }
bool lonOk(double lon) { return std::isfinite(lon) && lon >= -180.0 && lon <= 180.0; }

double clampDouble(double v, double lo, double hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

// Wrap into [-180, 180). 180 itself maps to -180 so that a longitude and
// its cell index are single-valued.
double wrapLon(double lon)
{
    if (!std::isfinite(lon)) return lon;
    // Not just an optimisation: the fmod round trip perturbs the last ulp
    // (13.41 -> 13.409999999999997), enough to move it into the previous
    // cell. Values already in range must be returned untouched.
    if (lon >= -180.0 && lon < 180.0) return lon;
    double d = std::fmod(lon + 180.0, 360.0);
    if (d < 0.0) d += 360.0;
    return d - 180.0;
}

// Builds a valid BBox from a centre and per-axis half-extents, or an
// invalid one if the numbers cannot make a well-formed box.
//
// Antimeridian: BBox requires west < east, so a box straddling +/-180 is
// clamped to [-180, 180] rather than split into two queries. A search near
// the date line may therefore miss results on the far side (known limitation).
BBox makeBox(double centreLat, double centreLon, double halfLat, double halfLon)
{
    if (!std::isfinite(centreLat) || !std::isfinite(centreLon)
        || !std::isfinite(halfLat) || !std::isfinite(halfLon)
        || halfLat <= 0.0 || halfLon <= 0.0) {
        return BBox();
    }

    const double south = clampDouble(centreLat - halfLat, -90.0, 90.0);
    const double north = clampDouble(centreLat + halfLat, -90.0, 90.0);

    double west;
    double east;
    if (halfLon >= 180.0) {
        west = -180.0;
        east = 180.0;
    } else {
        west = clampDouble(centreLon - halfLon, -180.0, 180.0);
        east = clampDouble(centreLon + halfLon, -180.0, 180.0);
    }

    const BBox box(south, west, north, east);
    return box.isValid() ? box : BBox();
}

} // namespace

double GeoMath::gridDegrees()
{
    return kGridDeg;
}

double GeoMath::haversineMetres(double lat1, double lon1, double lat2, double lon2)
{
    if (!latOk(lat1) || !lonOk(lon1) || !latOk(lat2) || !lonOk(lon2)) {
        return qQNaN();
    }

    const double phi1 = toRad(lat1);
    const double phi2 = toRad(lat2);
    const double dPhi = toRad(lat2 - lat1);
    const double dLambda = toRad(lon2 - lon1);

    const double sinHalfDPhi = std::sin(dPhi / 2.0);
    const double sinHalfDLambda = std::sin(dLambda / 2.0);

    double a = sinHalfDPhi * sinHalfDPhi
             + std::cos(phi1) * std::cos(phi2) * sinHalfDLambda * sinHalfDLambda;
    // Rounding can push `a` a hair past 1 for near-antipodal pairs, which
    // would make sqrt(1 - a) NaN.
    a = clampDouble(a, 0.0, 1.0);

    return 2.0 * kEarthMeanRadiusM * std::atan2(std::sqrt(a), std::sqrt(1.0 - a));
}

double GeoMath::bearingDegrees(double lat1, double lon1, double lat2, double lon2)
{
    if (!latOk(lat1) || !lonOk(lon1) || !latOk(lat2) || !lonOk(lon2)) {
        return qQNaN();
    }

    const double phi1 = toRad(lat1);
    const double phi2 = toRad(lat2);
    const double dLambda = toRad(lon2 - lon1);

    const double y = std::sin(dLambda) * std::cos(phi2);
    const double x = std::cos(phi1) * std::sin(phi2)
                   - std::sin(phi1) * std::cos(phi2) * std::cos(dLambda);

    if (y == 0.0 && x == 0.0) {
        return 0.0;     // identical points: no defined bearing, report north
    }

    double deg = std::fmod(toDeg(std::atan2(y, x)) + 360.0, 360.0);
    if (deg < 0.0) deg += 360.0;
    if (deg >= 360.0) deg = 0.0;
    return deg;
}

BBox GeoMath::boxForRadius(double lat, double lon, int radiusM)
{
    if (!latOk(lat) || !lonOk(lon) || radiusM <= 0 || radiusM > kMaxRadiusM) {
        return BBox();
    }

    const double clampedLat = clampDouble(lat, -kMaxAbsLat, kMaxAbsLat);
    const double wrapped = wrapLon(lon);
    const double cosLat = std::max(std::cos(toRad(clampedLat)), kMinCos);

    const double degrees = kBoxSafety * double(radiusM) / kMetresPerDegree;
    return makeBox(clampedLat, wrapped, degrees, degrees / cosLat);
}

GeoMath::Snapped GeoMath::snapCentre(double lat, double lon)
{
    Snapped s;
    if (!std::isfinite(lat) || !std::isfinite(lon)) {
        s.lat = qQNaN();
        s.lon = qQNaN();
        return s;                       // latIdx/lonIdx stay 0; queryBox -> invalid
    }

    const double clampedLat = clampDouble(lat, -kMaxAbsLat, kMaxAbsLat);
    const double wrappedLon = wrapLon(clampDouble(lon, -180.0, 180.0));

    // floor(), not truncation: at lat = -0.004 the cell index must be -1,
    // not 0, or the cells either side of the equator/prime meridian merge.
    // Multiply by 100 rather than divide by 0.01: 13.41 / 0.01 evaluates to
    // 1340.9999999999998 and would floor into the wrong cell.
    const double latIdxD = std::floor(clampedLat * 100.0);
    const double lonIdxD = std::floor(wrappedLon * 100.0);

    s.latIdx = static_cast<int>(latIdxD);
    s.lonIdx = static_cast<int>(lonIdxD);
    s.lat = (latIdxD + 0.5) * kGridDeg;
    s.lon = (lonIdxD + 0.5) * kGridDeg;
    return s;
}

BBox GeoMath::queryBox(const Snapped &s, int radiusM)
{
    if (!std::isfinite(s.lat) || !std::isfinite(s.lon)
        || radiusM <= 0 || radiusM > kMaxRadiusM) {
        return BBox();
    }
    if (s.lat < -90.0 || s.lat > 90.0 || s.lon < -180.0 || s.lon > 180.0) {
        return BBox();
    }

    // The true position may be up to half a cell nearer the pole than the
    // snapped centre, where the same metres span more degrees of longitude,
    // so size the longitude extent on the worst-case latitude in the cell.
    const double worstLat = std::min(std::fabs(s.lat) + kHalfCellDeg, 89.0);
    const double cosLat = std::max(std::cos(toRad(worstLat)), kMinCos);

    // half a cell + the radius, per axis.
    const double degrees = kBoxSafety * double(radiusM) / kMetresPerDegree;
    const double halfLat = kHalfCellDeg + degrees;
    const double halfLon = kHalfCellDeg + degrees / cosLat;

    return makeBox(s.lat, s.lon, halfLat, halfLon);
}
