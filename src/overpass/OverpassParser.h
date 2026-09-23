#ifndef SAILTOILET_OVERPASSPARSER_H
#define SAILTOILET_OVERPASSPARSER_H

// OverpassParser: pure; runs on the StorageWorker thread so a network body
// is never parsed on the GUI thread.
//
// This is the app's main untrusted-input boundary: anyone can edit
// OpenStreetMap, so every string here is attacker-controlled, and so is the
// whole response if the endpoint is impersonated or compromised.
//
// QJsonValue::toString(), toDouble() and toObject() return "", 0.0 and {}
// for a value of the wrong type instead of failing (`"lat": "52.5"` would
// become latitude 0), so every conversion is preceded by its isX() guard.
//
// Failure model: a top-level rule failure sets `error` and rejects the whole
// body (nothing is written, the previous cache is untouched); a per-element
// failure drops that element and increments `dropped`.
//
// `error` is a short, fixed, non-sensitive token ("remark", "oversize",
// "malformed", ...). The Overpass `remark` text is never copied into it:
// it is attacker-controlled and must not reach QML or a release log.

#include <QByteArray>
#include <QString>
#include <QVector>

#include "../data/ToiletRecord.h"
#include "../geo/GeoTypes.h"

class OverpassParser
{
public:
    struct ParseResult {
        QVector<ToiletRecord> records;
        int dropped = 0;
        QString error;      // non-empty => reject the whole body
        bool ok = false;
    };

    // `box` is the bbox that was requested. Elements outside it (expanded by
    // kBoxSlackDeg per axis) are dropped and counted, so a hostile or buggy
    // endpoint cannot seed the cache with records the user never asked
    // about. An invalid box disables that check only.
    static ParseResult parse(const QByteArray &body, qint64 fetchedAtUtc, const BBox &box);

    // Limits, exposed so tests assert the same numbers the parser uses.
    static qint64 maxBodyBytes();     // 2 MiB
    static int    maxElements();      // 5000
    static double boxSlackDeg();      // 0.001

private:
    OverpassParser();
};

#endif // SAILTOILET_OVERPASSPARSER_H
