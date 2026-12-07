#ifndef SAILTOILET_ENDPOINTS_H
#define SAILTOILET_ENDPOINTS_H

// The app's entire outbound host surface, as compile-time constants. No
// setting, UI or code path can add to these. NetworkPolicy's allowlist is
// built from exactly these host names.
//
// There is more than one Overpass instance only because the public one at
// overpass-api.de answers 502 "at capacity" under load. The setting picks
// one of the kOverpassUrls entries by index; it cannot name a host of its
// own, so the allowlist stays compile-time.
//
// https://www.openstreetmap.org/copyright is never fetched by the app; it is
// handed to Qt.openUrlExternally() so the system browser opens it.

namespace Endpoints {

// Overpass API. Index 0 is the default and the only one used unless the
// user picks another; keep the three arrays in the same order.
static const char kOverpassHostName[]  = "overpass-api.de";
static const char kOverpassPath[]      = "/api/interpreter";
static const char kOverpassUrl[]       = "https://overpass-api.de/api/interpreter";

static const int kOverpassCount = 3;
static const char *const kOverpassHostNames[kOverpassCount] = {
    "overpass-api.de",
    "overpass.kumi.systems",
    "overpass.private.coffee"
};
static const char *const kOverpassUrls[kOverpassCount] = {
    "https://overpass-api.de/api/interpreter",
    "https://overpass.kumi.systems/api/interpreter",
    "https://overpass.private.coffee/api/interpreter"
};

// OSM standard tile layer
static const char kTileHostName[]      = "tile.openstreetmap.org";

// Canonical repository. Used in the User-Agent contact string, the RPM spec
// URL: field and the About page; keep all three in sync.
static const char kProjectUrlName[]    = "https://gitea.com/Linuxman/harbour-sailtoilet";

} // namespace Endpoints

#endif // SAILTOILET_ENDPOINTS_H
