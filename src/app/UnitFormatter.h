#ifndef SAILTOILET_UNITFORMATTER_H
#define SAILTOILET_UNITFORMATTER_H

// UnitFormatter: QML singleton "UnitFormatter" in harbour.sailtoilet 1.0.
// The only place a unit conversion happens. Everywhere else the app uses
// metres, degrees (WGS84, north-referenced) and unix seconds UTC.
//
// formatVersion: the formatters are Q_INVOKABLEs taking arguments, so a QML
// binding calling one has no dependency on AppSettings. Reading
// formatVersion in the same expression makes the binding re-evaluate when
// the user switches metric/imperial.
//
// coordinates() and geoUri() use QString::number(v, 'f', 5), which is
// locale-independent (always '.'). Both range-check their inputs and return
// "" when out of range; the QML action is disabled on empty. geoUri() always
// matches ^geo:-?[0-9]{1,2}\.[0-9]{5},-?[0-9]{1,3}\.[0-9]{5}$.
//
// No tr() string here substitutes a record-derived string. If that changes,
// the record string must be the last .arg() or use the multi-argument form.
//
// No log statements: this file handles coordinates.
//
// Portions adapted from harbour-sailtide (MIT licence, same author):
//   Copyright (c) 2026 Linuxman. THE SOFTWARE IS PROVIDED "AS IS",
//   WITHOUT WARRANTY OF ANY KIND.

#include <QObject>
#include <QString>

class AppSettings;

class UnitFormatter : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int formatVersion READ formatVersion NOTIFY formatVersionChanged)

public:
    explicit UnitFormatter(AppSettings *settings, QObject *parent = nullptr);

    int formatVersion() const { return m_formatVersion; }

    // metric   -> "350 m" below 1000 m, else "1.2 km" (1 decimal).
    // imperial -> "800 ft" below 0.1 mi, else "0.7 mi" (1 decimal).
    // Returns "" for non-finite or negative input.
    Q_INVOKABLE QString distance(double metres) const;

    // Same information, never wider than 7 characters, so the cover never
    // ellipsizes or overflows the distance value.
    Q_INVOKABLE QString compactDistance(double metres) const;

    // 8-point, north-referenced (from the position to the toilet). There is
    // no compass input, so this is never a device heading. Translated.
    Q_INVOKABLE QString cardinal(double bearingDeg) const;

    // Cache age. Stored fetch timestamps are coarsened to the hour, so
    // anything inside the current hour is "less than an hour ago".
    Q_INVOKABLE QString age(qint64 fetchedAtUtc, qint64 nowUtc) const;

    // "52.52010, 13.40495": the clipboard text. "" when out of range.
    Q_INVOKABLE QString coordinates(double lat, double lon) const;

    // "geo:52.52010,13.40495" -- numeric only, never built from a tag.
    // "" when out of range.
    Q_INVOKABLE QString geoUri(double lat, double lon) const;

signals:
    void formatVersionChanged();

private slots:
    void bumpFormatVersion();

private:
    bool imperial() const;

    AppSettings *m_settings;
    int m_formatVersion;
};

#endif // SAILTOILET_UNITFORMATTER_H
