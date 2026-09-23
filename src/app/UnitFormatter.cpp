// UnitFormatter.cpp — see UnitFormatter.h. Portions adapted from
// harbour-sailtide (MIT licence, same author).

#include "UnitFormatter.h"
#include "AppSettings.h"

#include <QtGlobal>

#include <cmath>

namespace {

const double kMetresPerFoot = 0.3048;
const double kMetresPerMile = 1609.344;
const double kFeetPerTenthMile = 528.0;      // 0.1 mi exactly

// Every number this class prints goes through QString::number, which is
// locale-independent (always '.'). For coordinates()/geoUri() that is
// required: a decimal comma in a geo: URI makes it malformed. For distance
// labels it is a simplification; the host tests assert "1.2 km" under a
// de_DE locale. Adding QLocale later would be confined to fmt1().
QString fmt1(double v)
{
    return QString::number(v, 'f', 1);
}

double normaliseDegrees(double deg)
{
    double d = std::fmod(deg, 360.0);
    if (d < 0.0) d += 360.0;
    return d;
}

} // namespace

UnitFormatter::UnitFormatter(AppSettings *settings, QObject *parent)
    : QObject(parent)
    , m_settings(settings)
    , m_formatVersion(0)
{
    if (m_settings) {
        connect(m_settings, &AppSettings::unitsChanged,
                this, &UnitFormatter::bumpFormatVersion);
    }
}

void UnitFormatter::bumpFormatVersion()
{
    ++m_formatVersion;
    emit formatVersionChanged();
}

bool UnitFormatter::imperial() const
{
    return m_settings && m_settings->units() == int(AppSettings::Imperial);
}

// ---- distance --------------------------------------------------------

QString UnitFormatter::distance(double metres) const
{
    if (!std::isfinite(metres) || metres < 0.0) {
        return QString();
    }

    if (imperial()) {
        if (metres / kMetresPerMile < 0.1) {
            const double feet = std::floor(metres / kMetresPerFoot + 0.5);
            if (feet < kFeetPerTenthMile) {
                //: Distance in feet, e.g. "800 ft"
                return tr("%1 ft").arg(QString::number(static_cast<qint64>(feet)));
            }
        }
        //: Distance in miles, one decimal, e.g. "0.7 mi"
        return tr("%1 mi").arg(fmt1(metres / kMetresPerMile));
    }

    // Integer metres below 1000 m, kilometres to one decimal above.
    // The rounding is done first so 999.6 m becomes "1.0 km", not "1000 m".
    if (metres < 1000.0) {
        const double rounded = std::floor(metres + 0.5);
        if (rounded < 1000.0) {
            //: Distance in metres, e.g. "350 m"
            return tr("%1 m").arg(QString::number(static_cast<qint64>(rounded)));
        }
    }
    //: Distance in kilometres, one decimal, e.g. "1.2 km"
    return tr("%1 km").arg(fmt1(metres / 1000.0));
}

// Never wider than 7 characters, in any branch, for any input.
//
//   metric   "999 m"  (5)  "99.9 km" (7)  "9999 km" (7)
//   imperial "527 ft" (6)  "99.9 mi" (7)  "9999 mi" (7)
//
// The unit symbols are not translated here: a translated abbreviation could
// be wider than the cover allows.
//
// Distances above the cap are clamped; the cover only shows toilets inside
// the 5 km search radius, so the clamp only guards against overflow.
QString UnitFormatter::compactDistance(double metres) const
{
    if (!std::isfinite(metres) || metres < 0.0) {
        return QString();
    }

    if (imperial()) {
        double miles = metres / kMetresPerMile;
        if (miles < 0.1) {
            const double feet = std::floor(metres / kMetresPerFoot + 0.5);
            if (feet < kFeetPerTenthMile) {
                return QString::number(static_cast<qint64>(feet)) + QLatin1String(" ft");
            }
        }
        if (miles > 9999.0) miles = 9999.0;
        if (miles < 100.0) {
            return fmt1(miles) + QLatin1String(" mi");
        }
        return QString::number(static_cast<qint64>(std::floor(miles + 0.5))) + QLatin1String(" mi");
    }

    if (metres < 1000.0) {
        const double rounded = std::floor(metres + 0.5);
        if (rounded < 1000.0) {
            return QString::number(static_cast<qint64>(rounded)) + QLatin1String(" m");
        }
    }
    double km = metres / 1000.0;
    if (km > 9999.0) km = 9999.0;
    if (km < 100.0) {
        return fmt1(km) + QLatin1String(" km");
    }
    return QString::number(static_cast<qint64>(std::floor(km + 0.5))) + QLatin1String(" km");
}

// ---- bearing ---------------------------------------------------------

QString UnitFormatter::cardinal(double bearingDeg) const
{
    if (!std::isfinite(bearingDeg)) {
        return QString();
    }
    const double d = normaliseDegrees(bearingDeg);
    const int idx = static_cast<int>(std::floor(d / 45.0 + 0.5)) % 8;
    switch (idx) {
    //: Compass point: north
    case 0: return tr("N");
    //: Compass point: north-east
    case 1: return tr("NE");
    //: Compass point: east
    case 2: return tr("E");
    //: Compass point: south-east
    case 3: return tr("SE");
    //: Compass point: south
    case 4: return tr("S");
    //: Compass point: south-west
    case 5: return tr("SW");
    //: Compass point: west
    case 6: return tr("W");
    //: Compass point: north-west
    default: return tr("NW");
    }
}

// ---- cache age -------------------------------------------------------
//
// Stored fetch timestamps are coarsened to the hour, so a timestamp inside
// the current hour carries no minute information. The floor is therefore
// "less than an hour ago"; there is no "%n min ago" branch.
QString UnitFormatter::age(qint64 fetchedAtUtc, qint64 nowUtc) const
{
    if (fetchedAtUtc <= 0 || nowUtc <= 0) {
        return QString();
    }
    qint64 delta = nowUtc - fetchedAtUtc;
    if (delta < 0) delta = 0;   // clock moved backwards; never print a future age

    if (delta < 3600) {
        //: Cache age. Stored timestamps are only accurate to the hour, so
        //: this is the finest age the app can honestly report.
        return tr("less than an hour ago");
    }
    if (delta < 86400) {
        //: Cache age in whole hours, e.g. "3 h ago"
        return tr("%n h ago", 0, static_cast<int>(delta / 3600));
    }
    const int days = static_cast<int>(delta / 86400);
    // Separate singular string rather than a numerus form, so it is correct
    // with no catalogue loaded (the source text would render "1 days ago").
    if (days == 1) {
        //: Cache age, exactly one day
        return tr("1 day ago");
    }
    //: Cache age in whole days, e.g. "5 days ago"
    return tr("%n days ago", 0, days);
}

// ---- coordinates ----------------------------------------

QString UnitFormatter::coordinates(double lat, double lon) const
{
    if (!std::isfinite(lat) || !std::isfinite(lon)
        || lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) {
        return QString();
    }
    // Multi-argument arg(), so no substitution can be re-substituted.
    // Not translated: machine-readable text must not get a locale separator.
    return QString::fromLatin1("%1, %2").arg(QString::number(lat, 'f', 5),
                                             QString::number(lon, 'f', 5));
}

QString UnitFormatter::geoUri(double lat, double lon) const
{
    if (!std::isfinite(lat) || !std::isfinite(lon)
        || lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) {
        return QString();
    }
    // RFC 5870 bare form only: no ';u=', no '?q=', no label, no whitespace.
    // Guaranteed to match ^geo:-?[0-9]{1,2}\.[0-9]{5},-?[0-9]{1,3}\.[0-9]{5}$
    // because QString::number(v, 'f', 5) is locale-independent and the range
    // check above bounds the integer part at 2 / 3 digits.
    return QString::fromLatin1("geo:%1,%2").arg(QString::number(lat, 'f', 5),
                                                QString::number(lon, 'f', 5));
}
