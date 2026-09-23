#ifndef SAILTOILET_OVERPASSQUERY_H
#define SAILTOILET_OVERPASSQUERY_H

// OverpassQuery: pure. Builds the only query this app ever sends:
//
//     [out:json][timeout:25][maxsize:16777216];
//     nwr["amenity"="toilets"](S,W,N,E);
//     out center qt;
//
// The template is a compile-time string with exactly four numeric
// substitutions. Nothing user-, tag- or settings-derived is interpolated,
// so there is no Overpass-QL injection surface. Every bound is checked
// finite and in range first; an invalid box yields an empty string and
// therefore no request.
//
// Numbers are formatted with QString::number(v, 'f', 5), never QLocale:
// under de_DE a locale-aware format would emit "52,52010" and break the bbox.

#include <QByteArray>
#include <QString>

#include "../geo/GeoTypes.h"

class OverpassQuery
{
public:
    // Empty string when the box is invalid.
    static QString build(const BBox &box);
    // "data=<url-encoded query>" for application/x-www-form-urlencoded.
    // Empty when the box is invalid.
    static QByteArray formBody(const BBox &box);

    // The client-side ceilings that go with this query.
    static qint64 maxResponseBytes();   // 2 MiB
    static int    timeoutMs();          // 30 s

private:
    OverpassQuery();
};

#endif // SAILTOILET_OVERPASSQUERY_H
