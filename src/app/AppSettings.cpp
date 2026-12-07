// AppSettings.cpp — see AppSettings.h. Portions adapted from
// harbour-sailtide (MIT licence, same author).

#include "AppSettings.h"
#include "AppLanguage.h"
#include "AppPaths.h"
#include "Logging.h"
#include "../net/Endpoints.h"

#include <QFile>
#include <QVariant>
#include <QVariantMap>

#include <cmath>

// Out-of-line definition for the in-class static const int (ODR).
const int AppSettings::kSchemaVersion;

namespace {

// The complete key set. Other keys are never read; resetAll() clears them.
const char kKeySchema[]            = "schema/version";
const char kKeyRadius[]            = "search/radiusMetres";
const char kKeyOverpassServer[]    = "search/overpassServer";
const char kKeyUnits[]             = "display/units";
const char kKeyLanguage[]          = "display/language";
const char kKeyFilterWheelchair[]  = "filters/wheelchair";
const char kKeyFilterChanging[]    = "filters/changingTable";
const char kKeyFilterFree[]        = "filters/free";
const char kKeyFilterOpenNow[]     = "filters/openNow";
const char kKeyLastCentreLat[]     = "search/lastCentreLat";
const char kKeyLastCentreLon[]     = "search/lastCentreLon";
const char kKeyLastCentreManual[]  = "search/lastCentreManual";

// A fixed set, never a free integer and never clamped to a neighbour: a value
// outside the set came from a corrupt file and could widen the search past
// the Overpass fair-use budget.
const int kRadiusChoices[] = { 500, 1000, 2000, 5000 };
const int kRadiusChoiceCount = 4;
const int kDefaultRadius = 1000;

bool isRadiusChoice(int v)
{
    for (int i = 0; i < kRadiusChoiceCount; ++i) {
        if (kRadiusChoices[i] == v) return true;
    }
    return false;
}

// ~110 m at the equator; matches the storage-side quantisation so a stored
// centre is never a full-precision fix.
double quantise3dp(double v)
{
    return std::floor(v * 1000.0 + 0.5) / 1000.0;
}

bool coordInRange(double v, double limit)
{
    return std::isfinite(v) && v >= -limit && v <= limit;
}

} // namespace

AppSettings::AppSettings(QObject *parent)
    : QObject(parent)
    // Explicit path + IniFormat, never the ~/.config default: see the header.
    , m_settings(AppPaths::settingsPath(), QSettings::IniFormat)
{
    enforceSchema();
    // After enforceSchema(), so a wiped file reads as "system", which is
    // what readStartupLanguage() predicted for main.cpp.
    m_runningLanguage = language();
}

// True when the stored schema stamp is present but is not kSchemaVersion,
// i.e. exactly when enforceSchema() would wipe the file.
static bool schemaMismatch(const QVariant &stored)
{
    if (!stored.isValid()) return false;
    bool ok = false;
    const int v = stored.toInt(&ok);
    return !ok || v != AppSettings::kSchemaVersion;
}

// A file written by a different schema version is not migrated or partially
// trusted: it is wiped back to defaults.
void AppSettings::enforceSchema()
{
    const QVariant stored = m_settings.value(QLatin1String(kKeySchema));
    if (!stored.isValid()) {
        // Fresh file (or a file with no schema stamp at all): stamp it. If it
        // already carries other keys they are still validated on every read.
        m_settings.setValue(QLatin1String(kKeySchema), kSchemaVersion);
        sync();
        return;
    }
    if (schemaMismatch(stored)) {
        qCWarning(lcApp, "settings schema mismatch; resetting to defaults");
        resetAll();
    }
}

// ---- radius ----------------------------------------------------------

int AppSettings::radiusMetres() const
{
    bool ok = false;
    const int v = m_settings.value(QLatin1String(kKeyRadius), kDefaultRadius).toInt(&ok);
    return (ok && isRadiusChoice(v)) ? v : kDefaultRadius;
}

void AppSettings::setRadiusMetres(int metres)
{
    if (!isRadiusChoice(metres)) {
        qCWarning(lcApp, "rejected out-of-set search radius");
        return;
    }
    if (radiusMetres() == metres) return;
    m_settings.setValue(QLatin1String(kKeyRadius), metres);
    emit radiusMetresChanged();
}

// ---- Overpass instance -----------------------------------------------
//
// An index, never a host name: a corrupt file or a stray write can only
// select one of the instances compiled into Endpoints.h, or fall back to 0.

int AppSettings::overpassServer() const
{
    bool ok = false;
    const int v = m_settings.value(QLatin1String(kKeyOverpassServer), 0).toInt(&ok);
    return (ok && v >= 0 && v < Endpoints::kOverpassCount) ? v : 0;
}

void AppSettings::setOverpassServer(int index)
{
    if (index < 0 || index >= Endpoints::kOverpassCount) {
        qCWarning(lcApp, "rejected out-of-range Overpass server index");
        return;
    }
    if (overpassServer() == index) return;
    m_settings.setValue(QLatin1String(kKeyOverpassServer), index);
    emit overpassServerChanged();
}

QStringList AppSettings::overpassServerOptions() const
{
    QStringList out;
    for (int i = 0; i < Endpoints::kOverpassCount; ++i) {
        out << QString::fromLatin1(Endpoints::kOverpassHostNames[i]);
    }
    return out;
}

// ---- units -----------------------------------------------------------

int AppSettings::units() const
{
    bool ok = false;
    const int v = m_settings.value(QLatin1String(kKeyUnits), int(Metric)).toInt(&ok);
    if (!ok || (v != int(Metric) && v != int(Imperial))) {
        return int(Metric);
    }
    return v;
}

void AppSettings::setUnits(int u)
{
    if (u != int(Metric) && u != int(Imperial)) {
        qCWarning(lcApp, "rejected unknown units value");
        return;
    }
    if (units() == u) return;
    m_settings.setValue(QLatin1String(kKeyUnits), u);
    emit unitsChanged();
}

// ---- filters ---------------------------------------------------------
//
// False is the safe default for every filter: a filter that fails open shows
// more results, never fewer, so a corrupt file cannot hide a toilet.

bool AppSettings::readBool(const char *key) const
{
    const QVariant v = m_settings.value(QLatin1String(key));
    if (!v.isValid()) return false;
    if (v.type() == QVariant::Bool) return v.toBool();
    // Strict, not QVariant::toBool(), which maps any non-empty string other
    // than "0"/"false" to true. Only the forms QSettings writes are accepted.
    const QString text = v.toString().trimmed().toLower();
    return text == QLatin1String("true") || text == QLatin1String("1");
}

void AppSettings::writeBool(const char *key, bool on)
{
    m_settings.setValue(QLatin1String(key), on);
}

bool AppSettings::filterWheelchair() const { return readBool(kKeyFilterWheelchair); }
void AppSettings::setFilterWheelchair(bool on)
{
    if (filterWheelchair() == on) return;
    writeBool(kKeyFilterWheelchair, on);
    emit filterWheelchairChanged();
}

bool AppSettings::filterChangingTable() const { return readBool(kKeyFilterChanging); }
void AppSettings::setFilterChangingTable(bool on)
{
    if (filterChangingTable() == on) return;
    writeBool(kKeyFilterChanging, on);
    emit filterChangingTableChanged();
}

bool AppSettings::filterFree() const { return readBool(kKeyFilterFree); }
void AppSettings::setFilterFree(bool on)
{
    if (filterFree() == on) return;
    writeBool(kKeyFilterFree, on);
    emit filterFreeChanged();
}

bool AppSettings::filterOpenNow() const { return readBool(kKeyFilterOpenNow); }
void AppSettings::setFilterOpenNow(bool on)
{
    if (filterOpenNow() == on) return;
    writeBool(kKeyFilterOpenNow, on);
    emit filterOpenNowChanged();
}

// ---- last centre -----------------------------------------------------

double AppSettings::readCoord(const char *key, double limit) const
{
    const QVariant v = m_settings.value(QLatin1String(key));
    if (!v.isValid()) return qQNaN();
    bool ok = false;
    const double d = v.toDouble(&ok);
    if (!ok || !coordInRange(d, limit)) return qQNaN();
    return d;
}

// False unless both coordinates are present, finite and in range, so a
// partly corrupt pair degrades to "no stored centre" rather than (0, 0).
bool AppSettings::hasLastCentre() const
{
    return std::isfinite(readCoord(kKeyLastCentreLat, 90.0))
        && std::isfinite(readCoord(kKeyLastCentreLon, 180.0));
}

// Both accessors return 0 unless the whole pair is usable, so a caller that
// skips hasLastCentre() never gets a half-valid pair.
double AppSettings::lastCentreLat() const
{
    if (!hasLastCentre()) return 0.0;
    return readCoord(kKeyLastCentreLat, 90.0);
}

double AppSettings::lastCentreLon() const
{
    if (!hasLastCentre()) return 0.0;
    return readCoord(kKeyLastCentreLon, 180.0);
}

bool AppSettings::lastCentreManual() const
{
    return m_settings.value(QLatin1String(kKeyLastCentreManual), false).toBool();
}

void AppSettings::setLastCentreLat(double lat)
{
    if (!coordInRange(lat, 90.0)) {
        qCWarning(lcApp, "rejected out-of-range stored centre latitude");
        return;
    }
    const double q = quantise3dp(lat);
    if (hasLastCentre() && qFuzzyCompare(lastCentreLat() + 1.0, q + 1.0)) return;
    m_settings.setValue(QLatin1String(kKeyLastCentreLat), q);
    emit lastCentreChanged();
}

void AppSettings::setLastCentreLon(double lon)
{
    if (!coordInRange(lon, 180.0)) {
        qCWarning(lcApp, "rejected out-of-range stored centre longitude");
        return;
    }
    const double q = quantise3dp(lon);
    if (hasLastCentre() && qFuzzyCompare(lastCentreLon() + 1.0, q + 1.0)) return;
    m_settings.setValue(QLatin1String(kKeyLastCentreLon), q);
    emit lastCentreChanged();
}

void AppSettings::setLastCentreManual(bool manual)
{
    if (lastCentreManual() == manual) return;
    m_settings.setValue(QLatin1String(kKeyLastCentreManual), manual);
    emit lastCentreChanged();
}

void AppSettings::setLastCentre(double lat, double lon, bool manual)
{
    if (!coordInRange(lat, 90.0) || !coordInRange(lon, 180.0)) {
        qCWarning(lcApp, "rejected out-of-range stored centre");
        return;
    }
    const double qLat = quantise3dp(lat);
    const double qLon = quantise3dp(lon);
    // Called on every accepted GPS fix. Write and notify only when the
    // quantised value changes, to avoid a flash write every few seconds.
    if (hasLastCentre()
        && qFuzzyCompare(lastCentreLat() + 1.0, qLat + 1.0)
        && qFuzzyCompare(lastCentreLon() + 1.0, qLon + 1.0)
        && lastCentreManual() == manual) {
        return;
    }
    m_settings.setValue(QLatin1String(kKeyLastCentreLat), qLat);
    m_settings.setValue(QLatin1String(kKeyLastCentreLon), qLon);
    m_settings.setValue(QLatin1String(kKeyLastCentreManual), manual);
    emit lastCentreChanged();               // never log the value
}

void AppSettings::clearLastCentre()
{
    if (!m_settings.contains(QLatin1String(kKeyLastCentreLat))
        && !m_settings.contains(QLatin1String(kKeyLastCentreLon))
        && !m_settings.contains(QLatin1String(kKeyLastCentreManual))) {
        return;
    }
    m_settings.remove(QLatin1String(kKeyLastCentreLat));
    m_settings.remove(QLatin1String(kKeyLastCentreLon));
    m_settings.remove(QLatin1String(kKeyLastCentreManual));
    emit lastCentreChanged();
}

// ---- language (FR-54, ADR-066) --------------------------------------

QString AppSettings::language() const
{
    return AppLanguage::fromStored(m_settings.value(QLatin1String(kKeyLanguage)));
}

void AppSettings::setLanguage(const QString &code)
{
    if (!AppLanguage::isChoice(code)) {
        qCWarning(lcApp, "rejected unknown language value");   // never the value
        return;
    }
    if (language() == code) return;
    if (code == QLatin1String(AppLanguage::kSystem)) {
        // Removed, not written: a default file stays identical to one from
        // a build without this key.
        m_settings.remove(QLatin1String(kKeyLanguage));
    } else {
        m_settings.setValue(QLatin1String(kKeyLanguage), code);
    }
    // Only the next start reads it, so it must be on disk now.
    sync();
    emit languageChanged();
}

const QString &AppSettings::runningLanguage() const
{
    return m_runningLanguage;
}

QString AppSettings::readStartupLanguage()
{
    // MIT-STO-08(d): read-only. No setValue/remove/sync on this object, so
    // its destructor has nothing to flush and no file is created.
    const QSettings probe(AppPaths::settingsPath(), QSettings::IniFormat);
    if (schemaMismatch(probe.value(QLatin1String(kKeySchema)))) {
        return QLatin1String(AppLanguage::kSystem);
    }
    return AppLanguage::fromStored(probe.value(QLatin1String(kKeyLanguage)));
}

QVariantList AppSettings::languageOptions() const
{
    QVariantList out;
    const QStringList codes = AppLanguage::codes();
    for (int i = 0; i < codes.size(); ++i) {
        QVariantMap entry;
        entry.insert(QStringLiteral("code"), codes.at(i));
        entry.insert(QStringLiteral("name"), AppLanguage::endonym(codes.at(i)));
        out << entry;
    }
    return out;
}

// ---- whole-file operations -------------------------------------------

void AppSettings::resetAll()
{
    // clear() also drops unknown keys, so nothing a previous build or a hand
    // edit left behind survives "Clear all data".
    m_settings.clear();
    m_settings.setValue(QLatin1String(kKeySchema), kSchemaVersion);
    sync();

    emit radiusMetresChanged();
    emit overpassServerChanged();
    emit unitsChanged();
    emit filterWheelchairChanged();
    emit filterChangingTableChanged();
    emit filterFreeChanged();
    emit filterOpenNowChanged();
    emit lastCentreChanged();
    // clear() removed display/language too. runningLanguage is unchanged:
    // the translators of this process are never swapped (OQ-89(a)).
    emit languageChanged();
}

QStringList AppSettings::radiusOptions() const
{
    QStringList out;
    for (int i = 0; i < kRadiusChoiceCount; ++i) {
        out << QString::number(kRadiusChoices[i]);
    }
    return out;
}

void AppSettings::sync()
{
    m_settings.sync();
    // Re-assert 0600 after every sync, so a file created with a looser umask
    // is tightened too.
    QFile::setPermissions(m_settings.fileName(),
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}
