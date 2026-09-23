#ifndef SAILTOILET_TILEPROVIDER_H
#define SAILTOILET_TILEPROVIDER_H

// Tile layer constants. Single build-time definition of the tile host; no runtime override exists.

#include <QString>
#include "../net/Endpoints.h"

namespace TileProvider {

static const char kTileHost[]        = "tile.openstreetmap.org";       // == Endpoints::kTileHostName
static const char kTileUrlTemplate[] = "https://tile.openstreetmap.org/%1/%2/%3.png";

static const int  kTileSize = 256;
static const int  kZoomMin  = 2;
static const int  kZoomMax  = 19;
static const int  kZoomDefault = 14;

// Attribution: never dismissible, never obscured.
static const char kAttributionText[] = "\xc2\xa9 OpenStreetMap contributors";
static const char kAttributionUrl[]  = "https://www.openstreetmap.org/copyright";
static const char kPolicyUrl[]       = "https://operations.osmfoundation.org/policies/tiles/";

// Per-tile network limits
static const qint64 kTileMaxBytes = 256 * 1024;
static const int    kTileTimeoutMs = 15000;

} // namespace TileProvider

#endif // SAILTOILET_TILEPROVIDER_H
