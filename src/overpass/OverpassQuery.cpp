#include "OverpassQuery.h"

#include <QUrl>
#include <QtGlobal>
#include <cmath>

namespace {

// The one and only query template. Four placeholders, in Overpass's
// (south, west, north, east) order.
const char kQueryTemplate[] =
    "[out:json][timeout:25][maxsize:16777216];\n"
    "nwr[\"amenity\"=\"toilets\"](%1,%2,%3,%4);\n"
    "out center qt;\n";

// Web Mercator practical latitude limit; matches the GeoMath clamp.
const double kMaxLat = 85.0;

inline bool finiteInRange(double v, double lo, double hi)
{
    return std::isfinite(v) && v >= lo && v <= hi;
}

// C locale, always. 5 dp == ~1.1 m, far finer than the 0.01 deg grid the
// box is built from, so this never loses a meaningful digit.
inline QString fmt(double v)
{
    return QString::number(v, 'f', 5);
}

} // namespace

qint64 OverpassQuery::maxResponseBytes() { return 2LL * 1024LL * 1024LL; }

// The [timeout:25] in the query bounds only how long the server runs it.
// A busy overpass-api.de first holds the request in a queue, so a small
// query can take well over 30 s end to end (38 s measured, ADR-065).
int OverpassQuery::timeoutMs() { return 60000; }

QString OverpassQuery::build(const BBox &box)
{
    // Every bound is validated before it can reach the template; NaN and
    // infinity produce no query at all.
    //
    // Latitudes are clamped to +-kMaxLat, not rejected: near the GeoMath
    // clamp the query box legitimately reaches just past 85. Anything beyond
    // +-90 is still refused.
    if (!finiteInRange(box.south, -90.0, 90.0)
        || !finiteInRange(box.north, -90.0, 90.0)
        || !finiteInRange(box.west, -180.0, 180.0)
        || !finiteInRange(box.east, -180.0, 180.0)) {
        return QString();
    }
    const double south = qBound(-kMaxLat, box.south, kMaxLat);
    const double north = qBound(-kMaxLat, box.north, kMaxLat);
    if (!(south < north) || !(box.west < box.east)) {
        return QString();
    }

    // Exactly four substitutions. The replacement text is always
    // [-]ddd.ddddd, so it can carry no placeholder of its own and the
    // chained .arg() calls cannot interfere with each other.
    return QString::fromLatin1(kQueryTemplate)
            .arg(fmt(south))
            .arg(fmt(box.west))
            .arg(fmt(north))
            .arg(fmt(box.east));
}

QByteArray OverpassQuery::formBody(const BBox &box)
{
    const QString query = build(box);
    if (query.isEmpty()) {
        return QByteArray();
    }
    // Percent-encode everything outside the unreserved set, including the
    // newlines, quotes, brackets and commas. Space would encode as %20
    // rather than '+', which every form decoder (Overpass's included)
    // accepts.
    QByteArray body("data=");
    body += QUrl::toPercentEncoding(query);
    return body;
}
