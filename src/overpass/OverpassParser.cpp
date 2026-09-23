#include "OverpassParser.h"
#include "../app/TextSanitizer.h"
#include "../app/Logging.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QtGlobal>
#include <cmath>

namespace {

const qint64 kMaxBodyBytes = 2LL * 1024LL * 1024LL;
const int    kMaxElements  = 5000;
const double kBoxSlackDeg  = 0.001;
// 2^53 is the first integer a JSON double cannot represent exactly, so an id
// at or above it may be a different object's id. Real OSM ids are ~10^10.
const double kOsmIdExclusiveMax = 9007199254740992.0;   // 2^53

// The tag allowlist, plus the `diaper` alias handled below. Every other tag
// in the response is discarded unread.
//
// Security: never add a key with URL, phone, e-mail, wiki or image semantics
// (`website`, `url`, `contact:*`, `image`, `wikipedia`, `phone`, ...). That
// would give the UI an attacker-controlled string it might fetch or open.
struct TagSlot {
    const char *key;
    QString ToiletRecord::*field;
    int maxLen;                 // per-field length cap
};

const TagSlot kAllowedTags[] = {
    { "name",             &ToiletRecord::name,          200 },
    { "fee",              &ToiletRecord::fee,            64 },
    { "charge",           &ToiletRecord::charge,        200 },
    { "opening_hours",    &ToiletRecord::openingHours,  255 },
    { "access",           &ToiletRecord::access,         64 },
    { "wheelchair",       &ToiletRecord::wheelchair,     64 },
    { "changing_table",   &ToiletRecord::changingTable,  64 },
    { "unisex",           &ToiletRecord::unisex,         64 },
    { "male",             &ToiletRecord::male,           64 },
    { "female",           &ToiletRecord::female,         64 },
    { "toilets:disposal", &ToiletRecord::disposal,       64 },
    { "operator",         &ToiletRecord::operatorName,  200 },
    { "description",      &ToiletRecord::description,  1000 },
    { "level",            &ToiletRecord::level,         200 },
    { "check_date",       &ToiletRecord::checkDate,     200 }
};
const int kAllowedTagCount = int(sizeof(kAllowedTags) / sizeof(kAllowedTags[0]));

inline bool inLatRange(double v) { return qIsFinite(v) && v >= -90.0 && v <= 90.0; }
inline bool inLonRange(double v) { return qIsFinite(v) && v >= -180.0 && v <= 180.0; }

// Reads tags[key] only when it is a string (a non-string value is ignored,
// never coerced), then sanitises it.
QString readTag(const QJsonObject &tags, const char *key, int maxLen)
{
    const QJsonValue v = tags.value(QLatin1String(key));
    if (!v.isString()) {
        return QString();
    }
    return TextSanitizer::clean(v.toString(), maxLen);
}

} // namespace

qint64 OverpassParser::maxBodyBytes() { return kMaxBodyBytes; }
int    OverpassParser::maxElements()  { return kMaxElements; }
double OverpassParser::boxSlackDeg()  { return kBoxSlackDeg; }

OverpassParser::ParseResult OverpassParser::parse(const QByteArray &body, qint64 fetchedAtUtc,
                                                  const BBox &box)
{
    ParseResult result;

    // --- rule 1: size -------------------------------------------------
    if (body.isEmpty()) {
        result.error = QStringLiteral("empty");
        return result;
    }
    if (qint64(body.size()) > kMaxBodyBytes) {
        // Already enforced on the wire by HttpRequestGuard; re-checked here
        // because parse() is also reachable from the store and from tests.
        result.error = QStringLiteral("oversize");
        return result;
    }

    // --- rule 2: well-formed JSON object with a bounded elements array --
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        // The error code only, never the body text.
        qCDebug(lcData, "OverpassParser: JSON parse failed (code=%d)",
                static_cast<int>(parseError.error));
        result.error = QStringLiteral("malformed");
        return result;
    }
    if (!doc.isObject()) {
        result.error = QStringLiteral("not-an-object");
        return result;
    }
    const QJsonObject root = doc.object();

    // An Overpass "remark" is how the server reports a runtime error or a
    // timeout, with HTTP 200 and a plausible-looking body. Reject the whole
    // response; the remark text is not copied anywhere.
    if (root.contains(QStringLiteral("remark"))) {
        result.error = QStringLiteral("remark");
        return result;
    }

    const QJsonValue elementsVal = root.value(QStringLiteral("elements"));
    if (!elementsVal.isArray()) {
        result.error = QStringLiteral("no-elements");
        return result;
    }
    const QJsonArray elements = elementsVal.toArray();
    if (elements.size() > kMaxElements) {
        result.error = QStringLiteral("too-many-elements");
        return result;
    }

    const bool checkBox = box.isValid();
    BBox slack;
    if (checkBox) {
        slack = BBox(box.south - kBoxSlackDeg, box.west - kBoxSlackDeg,
                     box.north + kBoxSlackDeg, box.east + kBoxSlackDeg);
    }

    result.records.reserve(elements.size());

    // --- rules 3-5: per element ---------------------------------------
    for (int i = 0; i < elements.size(); ++i) {
        const QJsonValue elementVal = elements.at(i);
        if (!elementVal.isObject()) {
            ++result.dropped;
            continue;
        }
        const QJsonObject element = elementVal.toObject();

        // type
        const QJsonValue typeVal = element.value(QStringLiteral("type"));
        if (!typeVal.isString()) {
            ++result.dropped;
            continue;
        }
        const QString type = typeVal.toString();
        const bool isNode = (type == QLatin1String("node"));
        const bool isWay = (type == QLatin1String("way"));
        const bool isRelation = (type == QLatin1String("relation"));
        if (!isNode && !isWay && !isRelation) {
            ++result.dropped;
            continue;
        }

        // id: must be a JSON number, integral, 1 .. 2^53.
        const QJsonValue idVal = element.value(QStringLiteral("id"));
        if (!idVal.isDouble()) {
            ++result.dropped;
            continue;
        }
        const double idRaw = idVal.toDouble();
        if (!qIsFinite(idRaw) || idRaw < 1.0 || idRaw >= kOsmIdExclusiveMax
            || idRaw != std::floor(idRaw)) {
            ++result.dropped;
            continue;
        }
        const qint64 osmId = static_cast<qint64>(idRaw);

        // coordinates: lat/lon for a node, center.lat/center.lon otherwise.
        double lat = 0.0;
        double lon = 0.0;
        if (isNode) {
            const QJsonValue latVal = element.value(QStringLiteral("lat"));
            const QJsonValue lonVal = element.value(QStringLiteral("lon"));
            if (!latVal.isDouble() || !lonVal.isDouble()) {
                ++result.dropped;
                continue;
            }
            lat = latVal.toDouble();
            lon = lonVal.toDouble();
        } else {
            const QJsonValue centerVal = element.value(QStringLiteral("center"));
            if (!centerVal.isObject()) {
                // A way/relation without `out center` data has no usable
                // point. Dropped, not guessed.
                ++result.dropped;
                continue;
            }
            const QJsonObject center = centerVal.toObject();
            const QJsonValue latVal = center.value(QStringLiteral("lat"));
            const QJsonValue lonVal = center.value(QStringLiteral("lon"));
            if (!latVal.isDouble() || !lonVal.isDouble()) {
                ++result.dropped;
                continue;
            }
            lat = latVal.toDouble();
            lon = lonVal.toDouble();
        }
        if (!inLatRange(lat) || !inLonRange(lon)) {
            ++result.dropped;
            continue;
        }

        // Inside the requested box, plus a small slack for server-side
        // rounding at the edges.
        if (checkBox && !slack.contains(lat, lon)) {
            ++result.dropped;
            continue;
        }

        // tags: absent or an object. Absent means no amenity re-check can
        // pass, so such an element is dropped.
        const QJsonValue tagsVal = element.value(QStringLiteral("tags"));
        if (!tagsVal.isObject()) {
            ++result.dropped;
            continue;
        }
        const QJsonObject tags = tagsVal.toObject();

        // Defensive re-check: the query asked for amenity=toilets; a
        // response element that is not one does not belong in the cache no
        // matter what the server says.
        const QJsonValue amenityVal = tags.value(QStringLiteral("amenity"));
        if (!amenityVal.isString() || amenityVal.toString() != QLatin1String("toilets")) {
            ++result.dropped;
            continue;
        }

        ToiletRecord record;
        record.osmType = type;
        record.osmId = osmId;
        record.lat = lat;
        record.lon = lon;
        record.fetchedAtUtc = fetchedAtUtc;

        // Allowlist, then sanitise. Any key not in the table is never looked up.
        for (int t = 0; t < kAllowedTagCount; ++t) {
            const TagSlot &slot = kAllowedTags[t];
            record.*(slot.field) = readTag(tags, slot.key, slot.maxLen);
        }
        // `diaper` is a widespread deprecated synonym for changing_table.
        // Read only when the modern key produced nothing.
        if (record.changingTable.isEmpty()) {
            record.changingTable = readTag(tags, "diaper", 64);
        }

        result.records.append(record);
    }

    result.ok = true;
    return result;
}
