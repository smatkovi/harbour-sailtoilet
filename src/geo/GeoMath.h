#ifndef SAILTOILET_GEOMATH_H
#define SAILTOILET_GEOMATH_H

// GeoMath: pure spherical geodesy plus the privacy grid. No state, no I/O,
// no logging; every function is static and safe to call from any thread.
//
// The single definition of the rectangle sent to overpass-api.de lives here
// (snapCentre() + queryBox()); QueryPolicy calls it rather than reimplementing.
//
// Every function tolerates NaN, infinity and out-of-range input:
// distance/bearing return NaN, box builders return an invalid BBox.

#include "GeoTypes.h"

class GeoMath
{
public:
    // Great-circle distance in metres on a sphere of the WGS84 mean radius
    // (6371008.8 m). NaN if any argument is non-finite or out of range.
    static double haversineMetres(double lat1, double lon1, double lat2, double lon2);

    // Initial great-circle bearing from point 1 to point 2, in degrees
    // clockwise from true north, normalised to [0, 360). There is no compass
    // input, so this is never a device heading. NaN on bad input.
    static double bearingDegrees(double lat1, double lon1, double lat2, double lon2);

    // Bounding box around a true position, half-extent = radius. For local
    // work only, never for network queries: those use
    // queryBox(snapCentre(...)), which never carries the true position.
    static BBox boxForRadius(double lat, double lon, int radiusM);

    // The 0.01-degree privacy grid. The true position is replaced by the
    // centre of the cell containing it:
    //     latIdx = floor(lat / 0.01)     lat = (latIdx + 0.5) * 0.01
    // latIdx/lonIdx form the QueryKey "g:<latIdx>:<lonIdx>:r<radiusM>".
    //
    // Latitude is clamped to +/-85 degrees before snapping (a box must not
    // cross the pole), so a cell centre may sit at 85.005. Longitude is
    // wrapped into [-180, 180). Non-finite input yields NaN lat/lon, which
    // queryBox() turns into an invalid BBox.
    struct Snapped {
        double lat;
        double lon;
        int latIdx;
        int lonIdx;

        Snapped() : lat(0.0), lon(0.0), latIdx(0), lonIdx(0) {}
    };
    static Snapped snapCentre(double lat, double lon);

    // The box actually transmitted: snapped centre +/- (half a cell + the
    // radius), per axis, so the radius circle around any true position in
    // the cell lies entirely inside it and nothing is missed at a grid edge.
    static BBox queryBox(const Snapped &s, int radiusM);

    // Largest radius the box builders accept, in metres. Above this the
    // input is treated as nonsense and an invalid BBox is returned. Ten
    // times the largest radius the user can choose (5000 m).
    static const int kMaxRadiusM = 50000;

    // The privacy grid cell size, in degrees.
    static double gridDegrees();
};

#endif // SAILTOILET_GEOMATH_H
