#ifndef SAILTOILET_TOILETRECORD_H
#define SAILTOILET_TOILETRECORD_H

// The one representation of a cached toilet. All string fields are already
// sanitised (TextSanitizer) and allowlisted by OverpassParser before a
// record exists. An absent tag is an empty QString here and NULL in SQLite,
// never a defaulted value.

#include <QMetaType>
#include <QString>
#include <QVector>

struct ToiletRecord {
    QString osmType;            // "node" | "way" | "relation"
    qint64  osmId = 0;
    double  lat = 0.0;
    double  lon = 0.0;

    QString name;
    QString fee;
    QString charge;
    QString openingHours;
    QString access;
    QString wheelchair;
    QString changingTable;
    QString unisex;
    QString male;
    QString female;
    QString disposal;           // toilets:disposal
    QString operatorName;       // operator
    QString description;
    QString level;
    QString checkDate;          // check_date

    qint64  fetchedAtUtc = 0;   // coarsened to 1 h granularity on write
};
Q_DECLARE_METATYPE(ToiletRecord)
Q_DECLARE_METATYPE(QVector<ToiletRecord>)

#endif // SAILTOILET_TOILETRECORD_H
