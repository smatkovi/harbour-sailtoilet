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
//   search/overpassServer   (index into Endpoints::kOverpassUrls; 0 default)
//   display/units
//   display/language   (absent == "system"; see AppLanguage.h)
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
#include <QString>
#include <QStringList>
#include <QVariantList>

class AppSettings : public QObject
{
    Q_OBJECT

    Q_PROPERTY(int radiusMetres READ radiusMetres WRITE setRadiusMetres NOTIFY radiusMetresChanged)
    Q_PROPERTY(int overpassServer READ overpassServer WRITE setOverpassServer NOTIFY overpassServerChanged)
    Q_PROPERTY(int units READ units WRITE setUnits NOTIFY unitsChanged)

    Q_PROPERTY(bool filterWheelchair READ filterWheelchair WRITE setFilterWheelchair NOTIFY filterWheelchairChanged)
    Q_PROPERTY(bool filterChangingTable READ filterChangingTable WRITE setFilterChangingTable NOTIFY filterChangingTableChanged)
    Q_PROPERTY(bool filterFree READ filterFree WRITE setFilterFree NOTIFY filterFreeChanged)
    Q_PROPERTY(bool filterOpenNow READ filterOpenNow WRITE setFilterOpenNow NOTIFY filterOpenNowChanged)

    Q_PROPERTY(bool hasLastCentre READ hasLastCentre NOTIFY lastCentreChanged)
    Q_PROPERTY(double lastCentreLat READ lastCentreLat WRITE setLastCentreLat NOTIFY lastCentreChanged)
    Q_PROPERTY(double lastCentreLon READ lastCentreLon WRITE setLastCentreLon NOTIFY lastCentreChanged)
    Q_PROPERTY(bool lastCentreManual READ lastCentreManual WRITE setLastCentreManual NOTIFY lastCentreChanged)

    // FR-54 / ADR-066. `language` is the stored choice, applied at the next
    // start; `runningLanguage` is the choice this process started with.
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    Q_PROPERTY(QString runningLanguage READ runningLanguage CONSTANT)

public:
    // Stored as the integer 0/1 under display/units.
    enum Units { Metric = 0, Imperial = 1 };
    Q_ENUM(Units)

    // Bumping this invalidates every stored setting (resetAll on mismatch).
    static const int kSchemaVersion = 1;

    explicit AppSettings(QObject *parent = nullptr);

    int radiusMetres() const;
    void setRadiusMetres(int metres);

    // Index into Endpoints::kOverpassUrls. Out of range reads as 0 and is
    // refused on write, so the host can only ever be one the build knows.
    int overpassServer() const;
    void setOverpassServer(int index);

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

    // Always "system" or an AppLanguage table code: every read goes through
    // AppLanguage::fromStored() (MIT-STO-08(a)).
    QString language() const;
    // Silent no-op (one fixed warning) unless AppLanguage::isChoice(code).
    // "system" removes the key. Syncs, because the change only matters to
    // the next start. Nothing in C++ connects to languageChanged
    // (MIT-STO-08(e)): the running translators are never swapped.
    void setLanguage(const QString &code);
    // language() as read by the constructor. Never changes.
    const QString &runningLanguage() const;

    // For main.cpp, before AppGraph::build() constructs the AppSettings:
    // the language the constructor's language() will return. Strictly
    // read-only (MIT-STO-08(d)): opens a temporary QSettings, never writes,
    // removes or syncs, and creates no file. Returns "system" when
    // schema/version is present but mismatched, because the constructor
    // will then wipe the file. Deliberately not Q_INVOKABLE and not a slot.
    static QString readStartupLanguage();

    // Set both coordinates and the manual flag in one write, so hasLastCentre
    // never observes a half-updated pair. Rejects non-finite/out-of-range.
    Q_INVOKABLE void setLastCentre(double lat, double lon, bool manual);
    Q_INVOKABLE void clearLastCentre();

    // Settings half of "Clear all data".
    Q_INVOKABLE void resetAll();

    // Radius choices for the settings ComboBox, as raw metre values
    // ("500", "1000", ...); the page formats them through UnitFormatter.
    Q_INVOKABLE QStringList radiusOptions() const;

    // The Overpass instances this build knows, in index order, as host
    // names for the settings ComboBox. Constant, never translated.
    Q_INVOKABLE QStringList overpassServerOptions() const;

    // The 4 language choices in table order, each {code, name} with the
    // name in the language itself (AppLanguage::endonym()). "system" is not
    // included; the page adds its own entry for it. No side effects.
    Q_INVOKABLE QVariantList languageOptions() const;

    // Flush to disk and re-assert 0600. Wired to aboutToQuit.
    Q_INVOKABLE void sync();

signals:
    void radiusMetresChanged();
    void overpassServerChanged();
    void unitsChanged();
    void filterWheelchairChanged();
    void filterChangingTableChanged();
    void filterFreeChanged();
    void filterOpenNowChanged();
    void lastCentreChanged();
    void languageChanged();

private:
    bool readBool(const char *key) const;
    void writeBool(const char *key, bool on);
    // Returns qQNaN() when absent, unparseable, non-finite or out of range.
    double readCoord(const char *key, double limit) const;
    void enforceSchema();

    QSettings m_settings;
    QString m_runningLanguage;
};

#endif // SAILTOILET_APPSETTINGS_H
