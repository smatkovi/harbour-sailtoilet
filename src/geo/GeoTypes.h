#ifndef SAILTOILET_GEOTYPES_H
#define SAILTOILET_GEOTYPES_H

// Shared value types crossing the GUI/StorageWorker thread boundary.
// Every type here is a plain value type with a metatype declaration, so it
// can be a queued-connection payload.

#include <QMetaType>
#include <QString>
#include <QVector>
#include <QtGlobal>
#include <cmath>

// Geographic bounding box in WGS84 degrees.
struct BBox {
    double south = 0.0;
    double west = 0.0;
    double north = 0.0;
    double east = 0.0;

    BBox() {}
    BBox(double s, double w, double n, double e) : south(s), west(w), north(n), east(e) {}

    bool isValid() const {
        return std::isfinite(south) && std::isfinite(west)
            && std::isfinite(north) && std::isfinite(east)
            && south >= -90.0 && north <= 90.0 && south < north
            && west >= -180.0 && east <= 180.0 && west < east;
    }
    bool contains(double lat, double lon) const {
        return lat >= south && lat <= north && lon >= west && lon <= east;
    }
};
Q_DECLARE_METATYPE(BBox)

// "g:<latIdx>:<lonIdx>:r<radiusM>" — integers only, never floats.
typedef QString QueryKey;

// One row of the fetched_area table.
struct FetchedArea {
    QueryKey areaKey;
    BBox box;
    int radiusM = 0;
    qint64 fetchedAtUtc = 0;
    int elementCount = 0;
};
Q_DECLARE_METATYPE(FetchedArea)
Q_DECLARE_METATYPE(QVector<FetchedArea>)

// Summary returned alongside a candidate load.
struct CacheMeta {
    int candidateCount = 0;     // rows returned (after radius filter, before UI filters)
    qint64 newestFetchUtc = 0;  // 0 when nothing was found
    qint64 oldestFetchUtc = 0;
    bool truncated = false;     // hit the 2000-row ceiling
};
Q_DECLARE_METATYPE(CacheMeta)

// A validated position sample (PositionService -> QueryPolicy).
struct PositionSample {
    double lat = 0.0;
    double lon = 0.0;
    double accuracyM = qQNaN();   // NaN == unknown
    qint64 utc = 0;
    bool valid = false;
};
Q_DECLARE_METATYPE(PositionSample)

#endif // SAILTOILET_GEOTYPES_H
