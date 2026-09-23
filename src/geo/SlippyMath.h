#ifndef SAILTOILET_SLIPPYMATH_H
#define SAILTOILET_SLIPPYMATH_H

// SlippyMath — pure Web Mercator / EPSG:3857 slippy-map math, 256 px tiles.
//
// Ported from harbour-sailtide (src/map/SlippyMath.{h,cpp}), MIT licensed,
// (c) 2025 the harbour-sailtide authors. Retained under the MIT licence per
// CON-05 / MIT-PKG-02; see LICENSE and RELEASE_GATE for the notice.
//
//   Permission is hereby granted, free of charge, to any person obtaining a
//   copy of this software and associated documentation files (the
//   "Software"), to deal in the Software without restriction, including
//   without limitation the rights to use, copy, modify, merge, publish,
//   distribute, sublicense, and/or sell copies of the Software, and to
//   permit persons to whom the Software is furnished to do so, subject to
//   the following conditions: the above copyright notice and this permission
//   notice shall be included in all copies or substantial portions of the
//   Software. THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND.
//
// Changes for SailToilet: added tilesAcross() and wrapLongitude(); the tile
// size / zoom range constants are cross-checked against TileProvider.h at
// compile time in the .cpp.
//
// No Qt dependency and no I/O. The single source of truth for every
// coordinate <-> world-pixel <-> tile conversion in the app.

namespace SlippyMath {

const int kTileSize = 256;             // == TileProvider::kTileSize
const double kLatClamp = 85.05112878;  // Web Mercator pole clamp
const int kZoomMin = 2;                // == TileProvider::kZoomMin
const int kZoomMax = 19;               // == TileProvider::kZoomMax

// Total world size in pixels at integer zoom z: 256 * 2^z.
double worldPixels(int z);

// Number of tiles across the world at integer zoom z: 1 << z.
// z is clamped into [kZoomMin, kZoomMax] first, so the shift can never be
// negative or overflow (tile index bounds checks rely on this).
int tilesAcross(int z);

// Web Mercator world-pixel X for a longitude at zoom z.
double worldX(double lon, int z);

// Web Mercator world-pixel Y for a latitude at zoom z (lat clamped to
// +-kLatClamp first).
double worldY(double lat, int z);

// Inverse of worldX: pixel X -> longitude, in [-180, 180).
double lonAtWorldX(double x, int z);

// Inverse of worldY: pixel Y -> latitude, in [-kLatClamp, kLatClamp].
double latAtWorldY(double y, int z);

// floor(worldX / 256)
int tileXAt(double lon, int z);

// floor(worldY / 256)
int tileYAt(double lat, int z);

// Clamp a zoom level into [kZoomMin, kZoomMax].
int clampZoom(int z);

// Clamp a latitude into [-kLatClamp, kLatClamp].
double clampLatitude(double lat);

// Normalise a longitude into [-180, 180) (antimeridian wrap). Non-finite
// input returns 0.0 rather than looping forever.
double wrapLongitude(double lon);

} // namespace SlippyMath

#endif // SAILTOILET_SLIPPYMATH_H
