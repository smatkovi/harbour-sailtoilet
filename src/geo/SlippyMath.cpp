#include "SlippyMath.h"

#include <cmath>

#include "../map/TileProvider.h"

// Compile-time guard against the two definitions drifting apart. SlippyMath
// keeps its own copies of TileProvider's constants so it stays Qt-free.
static_assert(SlippyMath::kTileSize == TileProvider::kTileSize, "tile size mismatch");
static_assert(SlippyMath::kZoomMin == TileProvider::kZoomMin, "zoom min mismatch");
static_assert(SlippyMath::kZoomMax == TileProvider::kZoomMax, "zoom max mismatch");

namespace SlippyMath {

namespace {
const double kPi = 3.14159265358979323846;

double toRadians(double deg) { return deg * kPi / 180.0; }
double toDegrees(double rad) { return rad * 180.0 / kPi; }
} // namespace

double worldPixels(int z)
{
    return static_cast<double>(kTileSize) * std::pow(2.0, clampZoom(z));
}

int tilesAcross(int z)
{
    return 1 << clampZoom(z);
}

double clampLatitude(double lat)
{
    if (!(lat == lat)) return 0.0; // NaN
    if (lat > kLatClamp) return kLatClamp;
    if (lat < -kLatClamp) return -kLatClamp;
    return lat;
}

double wrapLongitude(double lon)
{
    if (!(lon == lon)) return 0.0;                 // NaN
    if (lon > 1.0e12 || lon < -1.0e12) return 0.0; // absurd input: do not loop
    while (lon < -180.0) lon += 360.0;
    while (lon >= 180.0) lon -= 360.0;
    return lon;
}

double worldX(double lon, int z)
{
    return (wrapLongitude(lon) + 180.0) / 360.0 * worldPixels(z);
}

double worldY(double lat, int z)
{
    const double phi = toRadians(clampLatitude(lat));
    const double y = (1.0 - std::log(std::tan(phi) + 1.0 / std::cos(phi)) / kPi) / 2.0;
    return y * worldPixels(z);
}

double lonAtWorldX(double x, int z)
{
    const double wp = worldPixels(z);
    return wrapLongitude(x / wp * 360.0 - 180.0);
}

double latAtWorldY(double y, int z)
{
    const double wp = worldPixels(z);
    const double n = kPi - 2.0 * kPi * (y / wp);
    const double lat = toDegrees(std::atan(0.5 * (std::exp(n) - std::exp(-n))));
    return clampLatitude(lat);
}

int tileXAt(double lon, int z)
{
    const int span = tilesAcross(z);
    int tx = static_cast<int>(std::floor(worldX(lon, z) / kTileSize));
    if (tx < 0) tx = 0;
    if (tx > span - 1) tx = span - 1;
    return tx;
}

int tileYAt(double lat, int z)
{
    const int span = tilesAcross(z);
    int ty = static_cast<int>(std::floor(worldY(lat, z) / kTileSize));
    if (ty < 0) ty = 0;
    if (ty > span - 1) ty = span - 1;
    return ty;
}

int clampZoom(int z)
{
    if (z < kZoomMin) return kZoomMin;
    if (z > kZoomMax) return kZoomMax;
    return z;
}

} // namespace SlippyMath
