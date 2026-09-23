#ifndef SAILTOILET_ENDPOINTS_H
#define SAILTOILET_ENDPOINTS_H

// The app's entire outbound host surface, as compile-time constants. No
// setting, UI or code path can change these. NetworkPolicy's allowlist is
// built from exactly these two host names.
//
// https://www.openstreetmap.org/copyright is never fetched by the app; it is
// handed to Qt.openUrlExternally() so the system browser opens it.

namespace Endpoints {

// Overpass API
static const char kOverpassHostName[]  = "overpass-api.de";
static const char kOverpassPath[]      = "/api/interpreter";
static const char kOverpassUrl[]       = "https://overpass-api.de/api/interpreter";

// OSM standard tile layer
static const char kTileHostName[]      = "tile.openstreetmap.org";

// Canonical repository. Used in the User-Agent contact string, the RPM spec
// URL: field and the About page; keep all three in sync.
static const char kProjectUrlName[]    = "https://gitea.com/Linuxman/harbour-sailtoilet";

} // namespace Endpoints

#endif // SAILTOILET_ENDPOINTS_H
