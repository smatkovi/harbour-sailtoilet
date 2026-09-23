// UnitFormatter: distance formatting, imperial conversion, the cover's
// width cap, and coordinates()/geoUri() (C locale, range-guarded, matching an
// exact anchored pattern).
//
// The suite runs under a de_DE default locale, where a QLocale slip would
// produce a malformed "geo:52,52010" handed to another app.

#include <QtTest>
#include <QObject>
#include <QLocale>
#include <QRegExp>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <cmath>
#include <limits>

#include "UnitFormatter.h"
#include "AppSettings.h"
#include "qmlsurface/QmlSurfaceAllowlist.h"
#include "support/TestWiring.h"

class tst_UnitFormatter : public QObject
{
    Q_OBJECT

private slots:
    void qmlSurfaceIsExactlyTheAllowlist();

    void initTestCase();
    void init();
    void cleanup();

    void testDistanceMetric_data();
    void testDistanceMetric();
    void testDistanceImperial_data();
    void testDistanceImperial();
    void testDistanceRejectsBadInput();

    void testCompactDistanceNeverWiderThanSevenChars();
    void testCompactDistanceContent();

    void testCardinalEightPoints_data();
    void testCardinalEightPoints();
    void testCardinalNormalisesAndRejects();

    void testAge();

    void testCoordinatesCLocale();
    void testGeoUriCLocale();
    void testGeoUriPatternOverLattice();
    void testCoordinatesAndGeoUriRangeGuard();

    void testFormatVersionBumpsWithUnits();

private:
    void setImperial(bool on);

    QTemporaryDir *m_tmp;
    AppSettings *m_settings;
    UnitFormatter *m_fmt;
};

void tst_UnitFormatter::initTestCase()
{
    TST_INSTALL_WIRING_MESSAGE_HANDLER();
    // Keep AppPaths (and settings.conf) in a temporary tree via XDG_DATA_HOME /
    // XDG_CACHE_HOME. QStandardPaths test mode points outside the build tree,
    // where a silently failing QSettings write would let the suite pass.
    QCoreApplication::setOrganizationName(QLatin1String("harbour-sailtoilet"));
    QCoreApplication::setApplicationName(QLatin1String("harbour-sailtoilet"));

    // Decimal comma and group dot: catches any formatter that uses QLocale.
    QLocale::setDefault(QLocale(QLatin1String("de_DE")));
}

void tst_UnitFormatter::init()
{
    m_tmp = new QTemporaryDir;
    QVERIFY(m_tmp->isValid());
    qputenv("XDG_DATA_HOME", m_tmp->path().toUtf8());
    qputenv("XDG_CACHE_HOME", m_tmp->path().toUtf8());
    m_settings = new AppSettings;
    m_settings->resetAll();
    m_fmt = new UnitFormatter(m_settings);
}

void tst_UnitFormatter::cleanup()
{
    delete m_fmt;
    m_fmt = 0;
    delete m_settings;
    m_settings = 0;
    delete m_tmp;
    m_tmp = 0;
}

void tst_UnitFormatter::setImperial(bool on)
{
    m_settings->setUnits(on ? int(AppSettings::Imperial) : int(AppSettings::Metric));
}

// ---- distance --------------------------------------------------------

void tst_UnitFormatter::testDistanceMetric_data()
{
    QTest::addColumn<double>("metres");
    QTest::addColumn<QString>("expected");

    QTest::newRow("zero") << 0.0 << QString("0 m");
    QTest::newRow("one metre") << 1.0 << QString("1 m");
    QTest::newRow("typical row") << 350.0 << QString("350 m");
    QTest::newRow("rounds to nearest metre") << 350.4 << QString("350 m");
    QTest::newRow("rounds up") << 350.6 << QString("351 m");
    QTest::newRow("just under the km switch") << 999.0 << QString("999 m");
    // Must not render as "1000 m": metres are used only below 1000 m.
    QTest::newRow("rounding must not produce 1000 m") << 999.6 << QString("1.0 km");
    QTest::newRow("exactly one km") << 1000.0 << QString("1.0 km");
    QTest::newRow("km to one decimal") << 1234.0 << QString("1.2 km");
    QTest::newRow("km rounds") << 1250.0 << QString("1.3 km");
    QTest::newRow("five km radius edge") << 5000.0 << QString("5.0 km");
    QTest::newRow("large") << 12345.0 << QString("12.3 km");
}

void tst_UnitFormatter::testDistanceMetric()
{
    QFETCH(double, metres);
    QFETCH(QString, expected);
    setImperial(false);
    QCOMPARE(m_fmt->distance(metres), expected);
    // No locale decimal comma may leak into a distance either.
    QVERIFY(!m_fmt->distance(metres).contains(QLatin1Char(',')));
}

void tst_UnitFormatter::testDistanceImperial_data()
{
    QTest::addColumn<double>("metres");
    QTest::addColumn<QString>("expected");

    QTest::newRow("zero") << 0.0 << QString("0 ft");
    QTest::newRow("feet under a tenth of a mile") << 100.0 << QString("328 ft");
    QTest::newRow("just under 0.1 mi") << 160.0 << QString("525 ft");
    // 0.1 mi is 160.9344 m == 528 ft; at and above it the unit switches.
    QTest::newRow("exactly 0.1 mi") << 160.9344 << QString("0.1 mi");
    QTest::newRow("miles to one decimal") << 1127.0 << QString("0.7 mi");
    QTest::newRow("one mile") << 1609.344 << QString("1.0 mi");
    QTest::newRow("five km in miles") << 5000.0 << QString("3.1 mi");
}

void tst_UnitFormatter::testDistanceImperial()
{
    QFETCH(double, metres);
    QFETCH(QString, expected);
    setImperial(true);
    QCOMPARE(m_fmt->distance(metres), expected);
    QVERIFY(!m_fmt->distance(metres).contains(QLatin1Char(',')));
}

void tst_UnitFormatter::testDistanceRejectsBadInput()
{
    setImperial(false);
    QVERIFY(m_fmt->distance(qQNaN()).isEmpty());
    QVERIFY(m_fmt->distance(std::numeric_limits<double>::infinity()).isEmpty());
    QVERIFY(m_fmt->distance(-1.0).isEmpty());
    setImperial(true);
    QVERIFY(m_fmt->distance(qQNaN()).isEmpty());
    QVERIFY(m_fmt->distance(-0.5).isEmpty());
}

// ---- compact distance (cover) ----------------------------------------

void tst_UnitFormatter::testCompactDistanceNeverWiderThanSevenChars()
{
    // Swept, not sampled: the cover has no room to be wrong once.
    static const double extras[] = { 0.0, 0.4, 0.5, 0.6, 0.9, 0.99, 0.999 };

    for (int pass = 0; pass < 2; ++pass) {
        setImperial(pass == 1);
        for (double m = 0.0; m <= 60000.0; m += 1.0) {
            for (size_t e = 0; e < sizeof(extras) / sizeof(extras[0]); ++e) {
                const QString s = m_fmt->compactDistance(m + extras[e]);
                QVERIFY2(s.length() <= 7,
                         qPrintable(QString("'%1' (%2 chars) for %3 m")
                                    .arg(s).arg(s.length()).arg(m + extras[e])));
                QVERIFY(!s.isEmpty());
                QVERIFY(!s.contains(QLatin1Char(',')));
            }
        }
        // Absurd inputs must clamp, not overflow the width.
        QVERIFY(m_fmt->compactDistance(1.0e9).length() <= 7);
        QVERIFY(m_fmt->compactDistance(1.0e30).length() <= 7);
        QVERIFY(m_fmt->compactDistance(qQNaN()).isEmpty());
        QVERIFY(m_fmt->compactDistance(-1.0).isEmpty());
    }
}

void tst_UnitFormatter::testCompactDistanceContent()
{
    setImperial(false);
    QCOMPARE(m_fmt->compactDistance(350.0), QString("350 m"));
    QCOMPARE(m_fmt->compactDistance(999.0), QString("999 m"));
    QCOMPARE(m_fmt->compactDistance(1234.0), QString("1.2 km"));
    QCOMPARE(m_fmt->compactDistance(99900.0), QString("99.9 km"));
    QCOMPARE(m_fmt->compactDistance(150000.0), QString("150 km"));

    setImperial(true);
    QCOMPARE(m_fmt->compactDistance(100.0), QString("328 ft"));
    QCOMPARE(m_fmt->compactDistance(1127.0), QString("0.7 mi"));
    QCOMPARE(m_fmt->compactDistance(1609344.0), QString("1000 mi"));
}

// ---- bearing ---------------------------------------------------------

void tst_UnitFormatter::testCardinalEightPoints_data()
{
    QTest::addColumn<double>("deg");
    QTest::addColumn<QString>("expected");

    QTest::newRow("north") << 0.0 << QString("N");
    QTest::newRow("north edge of NE") << 22.5 << QString("NE");
    QTest::newRow("north-east") << 45.0 << QString("NE");
    QTest::newRow("east") << 90.0 << QString("E");
    QTest::newRow("south-east") << 135.0 << QString("SE");
    QTest::newRow("south") << 180.0 << QString("S");
    QTest::newRow("south-west") << 225.0 << QString("SW");
    QTest::newRow("west") << 270.0 << QString("W");
    QTest::newRow("north-west") << 315.0 << QString("NW");
    QTest::newRow("wraps back to north") << 337.5 << QString("N");
    QTest::newRow("just under 360") << 359.9 << QString("N");
}

void tst_UnitFormatter::testCardinalEightPoints()
{
    QFETCH(double, deg);
    QFETCH(QString, expected);
    QCOMPARE(m_fmt->cardinal(deg), expected);
}

void tst_UnitFormatter::testCardinalNormalisesAndRejects()
{
    QCOMPARE(m_fmt->cardinal(360.0), QString("N"));
    QCOMPARE(m_fmt->cardinal(720.0), QString("N"));
    QCOMPARE(m_fmt->cardinal(-90.0), QString("W"));
    QCOMPARE(m_fmt->cardinal(-45.0), QString("NW"));
    QVERIFY(m_fmt->cardinal(qQNaN()).isEmpty());
    QVERIFY(m_fmt->cardinal(std::numeric_limits<double>::infinity()).isEmpty());

    // Never empty for any finite bearing.
    for (double d = -3600.0; d <= 3600.0; d += 0.25) {
        QVERIFY(!m_fmt->cardinal(d).isEmpty());
    }
}

// ---- cache age -------------------------------------------------------

void tst_UnitFormatter::testAge()
{
    const qint64 now = 1788000000LL;

    // Stored timestamps are coarsened to the hour, so anything inside the
    // current hour must not be reported as a minute count.
    QCOMPARE(m_fmt->age(now, now), QString("less than an hour ago"));
    QCOMPARE(m_fmt->age(now - 59, now), QString("less than an hour ago"));
    QCOMPARE(m_fmt->age(now - 3599, now), QString("less than an hour ago"));

    QCOMPARE(m_fmt->age(now - 3600, now), QString("1 h ago"));
    QCOMPARE(m_fmt->age(now - 3600 * 3, now), QString("3 h ago"));
    QCOMPARE(m_fmt->age(now - 86399, now), QString("23 h ago"));
    // The one-day singular is its own tr() string, so it is correct in the
    // source language with no catalogue installed. Everything else goes
    // through the %n plural form, which Qt substitutes verbatim when no
    // translator is loaded -- hence "23 h ago" / "5 days ago" here.
    QCOMPARE(m_fmt->age(now - 86400, now), QString("1 day ago"));
    QCOMPARE(m_fmt->age(now - 86400 * 2, now), QString("2 days ago"));
    QCOMPARE(m_fmt->age(now - 86400 * 5, now), QString("5 days ago"));
    // Cached data is kept for 7 days, so this is the oldest age ever shown.
    QCOMPARE(m_fmt->age(now - 86400 * 7, now), QString("7 days ago"));

    // A clock that moved backwards must not produce a negative or future age.
    QCOMPARE(m_fmt->age(now + 10000, now), QString("less than an hour ago"));

    // Missing/invalid timestamps produce nothing rather than "56 years ago".
    QVERIFY(m_fmt->age(0, now).isEmpty());
    QVERIFY(m_fmt->age(-1, now).isEmpty());
    QVERIFY(m_fmt->age(now, 0).isEmpty());
}

// ---- coordinates and geo: URI ----------------------------------------

void tst_UnitFormatter::testCoordinatesCLocale()
{
    QCOMPARE(QLocale().decimalPoint(), QChar(','));   // the trap is armed

    QCOMPARE(m_fmt->coordinates(52.5201, 13.404954), QString("52.52010, 13.40495"));
    QCOMPARE(m_fmt->coordinates(0.0, 0.0), QString("0.00000, 0.00000"));
    QCOMPARE(m_fmt->coordinates(-33.8688, -70.6693), QString("-33.86880, -70.66930"));
    QCOMPARE(m_fmt->coordinates(90.0, 180.0), QString("90.00000, 180.00000"));
}

void tst_UnitFormatter::testGeoUriCLocale()
{
    QCOMPARE(m_fmt->geoUri(52.5201, 13.404954), QString("geo:52.52010,13.40495"));
    QCOMPARE(m_fmt->geoUri(0.0, 0.0), QString("geo:0.00000,0.00000"));
    QCOMPARE(m_fmt->geoUri(-33.8688, -70.6693), QString("geo:-33.86880,-70.66930"));
}

void tst_UnitFormatter::testGeoUriPatternOverLattice()
{
    // The exact pattern the geo: URI must match.
    QRegExp pattern(QLatin1String("^geo:-?[0-9]{1,2}\\.[0-9]{5},-?[0-9]{1,3}\\.[0-9]{5}$"));
    QVERIFY(pattern.isValid());

    int checked = 0;
    for (double lat = -90.0; lat <= 90.0; lat += 0.37) {
        for (double lon = -180.0; lon <= 180.0; lon += 0.73) {
            const QString uri = m_fmt->geoUri(lat, lon);
            QVERIFY2(pattern.exactMatch(uri),
                     qPrintable(QString("geoUri(%1, %2) = '%3' does not match")
                                .arg(lat, 0, 'f', 6).arg(lon, 0, 'f', 6).arg(uri)));
            // No delimiter that would change the URI's meaning to a handler.
            QVERIFY(!uri.contains(QLatin1Char(';')));
            QVERIFY(!uri.contains(QLatin1Char('?')));
            QVERIFY(!uri.contains(QLatin1Char(' ')));
            ++checked;
        }
    }
    QVERIFY(checked > 100000);

    // Exact bounds.
    QVERIFY(pattern.exactMatch(m_fmt->geoUri(90.0, 180.0)));
    QVERIFY(pattern.exactMatch(m_fmt->geoUri(-90.0, -180.0)));
    QVERIFY(pattern.exactMatch(m_fmt->geoUri(-0.000001, -0.000001)));
}

void tst_UnitFormatter::testCoordinatesAndGeoUriRangeGuard()
{
    const double inf = std::numeric_limits<double>::infinity();
    static const double bad[] = { 90.00001, -90.00001, 1000.0, 1.0 / 0.0 };

    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) {
        QVERIFY(m_fmt->geoUri(bad[i], 0.0).isEmpty());
        QVERIFY(m_fmt->coordinates(bad[i], 0.0).isEmpty());
    }
    QVERIFY(m_fmt->geoUri(0.0, 180.00001).isEmpty());
    QVERIFY(m_fmt->geoUri(0.0, -180.00001).isEmpty());
    QVERIFY(m_fmt->coordinates(0.0, 180.00001).isEmpty());

    QVERIFY(m_fmt->geoUri(qQNaN(), 0.0).isEmpty());
    QVERIFY(m_fmt->geoUri(0.0, qQNaN()).isEmpty());
    QVERIFY(m_fmt->geoUri(inf, 0.0).isEmpty());
    QVERIFY(m_fmt->geoUri(0.0, -inf).isEmpty());
    QVERIFY(m_fmt->coordinates(qQNaN(), qQNaN()).isEmpty());
    QVERIFY(m_fmt->coordinates(inf, inf).isEmpty());
}

// ---- formatVersion ---------------------------------------------------

void tst_UnitFormatter::testFormatVersionBumpsWithUnits()
{
    QSignalSpy spy(m_fmt, SIGNAL(formatVersionChanged()));
    TST_VERIFY_SPY(spy);
    const int before = m_fmt->formatVersion();

    setImperial(true);
    QCOMPARE(spy.count(), 1);
    QVERIFY(m_fmt->formatVersion() > before);

    // Idempotent write: AppSettings does not re-emit, so neither do we.
    setImperial(true);
    QCOMPARE(spy.count(), 1);

    setImperial(false);
    QCOMPARE(spy.count(), 2);
}

// The QML-visible surface of UnitFormatter is exactly the allowlisted one
// (tests/qmlsurface/QmlSurfaceAllowlist.h).
void tst_UnitFormatter::qmlSurfaceIsExactlyTheAllowlist()
{
    {
        QString why;
        QVERIFY2(assertQmlSurface(UnitFormatter::staticMetaObject, &why), qPrintable(why));
    }
}

QTEST_APPLESS_MAIN(tst_UnitFormatter)
#include "tst_unitformatter.moc"
