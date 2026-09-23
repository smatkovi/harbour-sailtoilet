#ifndef SAILTOILET_APPSETTINGS_H
#define SAILTOILET_APPSETTINGS_H

// AppSettings: QML singleton "AppSettings" in harbour.sailtoilet 1.0.
// Typed wrapper over one QSettings INI file opened by explicit path
// (AppPaths::settingsPath()).
//
// Explicit path, never the organization/application default: under the
// SailfishOS app sandbox, writes to ~/.config were lost on the next launch.
//
// Every key is validated on read, so a hand-edited or corrupt file cannot
// feed an out-of-set enum, a NaN or an out-of-range coordinate into the app.
// Unknown keys are ignored; a schema version mismatch wipes the file.
// Every setter and Q_INVOKABLE is a silent no-op on bad input.
// settings.conf is forced to 0600 after every sync().
//
// Stored keys:
//   schema/version
//   search/radiusMetres
//   display/units
//   filters/wheelchair filters/changingTable filters/free filters/openNow
//   search/lastCentreLat search/lastCentreLon search/lastCentreManual
//
// lastCentre* is the only location-derived value in settings; it gives an
// offline cold start a centre to query the cache with. It is quantised to
// 3 decimal places (~110 m) and cleared by resetAll().
//
// Portions adapted from harbour-sailtide (MIT licence, same author):
//   Copyright (c) 2026 Linuxman. Permission is hereby granted, free of
//   charge, to any person obtaining a copy of this software ... THE
//   SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND.

#include <QObject>
#include <QSettings>
#include <QStringList>

class AppSettings : public QObject
{
    Q_OBJECT

    Q_PROPERTY(int radiusMetres READ radiusMetres WRITE setRadiusMetres NOTIFY radiusMetresChanged)
    Q_PROPERTY(int units READ units WRITE setUnits NOTIFY unitsChanged)

    Q_PROPERTY(bool filterWheelchair READ filterWheelchair WRITE setFilterWheelchair NOTIFY filterWheelchairChanged)
    Q_PROPERTY(bool filterChangingTable READ filterChangingTable WRITE setFilterChangingTable NOTIFY filterChangingTableChanged)
    Q_PROPERTY(bool filterFree READ filterFree WRITE setFilterFree NOTIFY filterFreeChanged)
    Q_PROPERTY(bool filterOpenNow READ filterOpenNow WRITE setFilterOpenNow NOTIFY filterOpenNowChanged)

    Q_PROPERTY(bool hasLastCentre READ hasLastCentre NOTIFY lastCentreChanged)
    Q_PROPERTY(double lastCentreLat READ lastCentreLat WRITE setLastCentreLat NOTIFY lastCentreChanged)
    Q_PROPERTY(double lastCentreLon READ lastCentreLon WRITE setLastCentreLon NOTIFY lastCentreChanged)
    Q_PROPERTY(bool lastCentreManual READ lastCentreManual WRITE setLastCentreManual NOTIFY lastCentreChanged)

public:
    // Stored as the integer 0/1 under display/units.
    enum Units { Metric = 0, Imperial = 1 };
    Q_ENUM(Units)

    // Bumping this invalidates every stored setting (resetAll on mismatch).
    static const int kSchemaVersion = 1;

    explicit AppSettings(QObject *parent = nullptr);

    int radiusMetres() const;
    void setRadiusMetres(int metres);

    int units() const;
    void setUnits(int u);

    bool filterWheelchair() const;
    void setFilterWheelchair(bool on);
    bool filterChangingTable() const;
    void setFilterChangingTable(bool on);
    bool filterFree() const;
    void setFilterFree(bool on);
    bool filterOpenNow() const;
    void setFilterOpenNow(bool on);

    bool hasLastCentre() const;
    double lastCentreLat() const;
    void setLastCentreLat(double lat);
    double lastCentreLon() const;
    void setLastCentreLon(double lon);
    bool lastCentreManual() const;
    void setLastCentreManual(bool manual);

    // Set both coordinates and the manual flag in one write, so hasLastCentre
    // never observes a half-updated pair. Rejects non-finite/out-of-range.
    Q_INVOKABLE void setLastCentre(double lat, double lon, bool manual);
    Q_INVOKABLE void clearLastCentre();

    // Settings half of "Clear all data".
    Q_INVOKABLE void resetAll();

    // Radius choices for the settings ComboBox, as raw metre values
    // ("500", "1000", ...); the page formats them through UnitFormatter.
    Q_INVOKABLE QStringList radiusOptions() const;

    // Flush to disk and re-assert 0600. Wired to aboutToQuit.
    Q_INVOKABLE void sync();

signals:
    void radiusMetresChanged();
    void unitsChanged();
    void filterWheelchairChanged();
    void filterChangingTableChanged();
    void filterFreeChanged();
    void filterOpenNowChanged();
    void lastCentreChanged();

private:
    bool readBool(const char *key) const;
    void writeBool(const char *key, bool on);
    // Returns qQNaN() when absent, unparseable, non-finite or out of range.
    double readCoord(const char *key, double limit) const;
    void enforceSchema();

    QSettings m_settings;
};

#endif // SAILTOILET_APPSETTINGS_H
