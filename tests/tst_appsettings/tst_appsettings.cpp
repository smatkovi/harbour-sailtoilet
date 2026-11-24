// AppSettings: every key validated on read with corrupt values falling back
// to defaults, every writer validating its argument, the 3 dp quantisation of
// the stored search centre, resetAll(), and settings.conf being mode 0600.
//
// Corrupt-input cases are hand-written INI files, because the threat is a
// file edited by hand, truncated by power loss, or left by another build.

#include <QtTest>
#include <QObject>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTextStream>
#include <QDateTime>
#include <QMetaProperty>
#include <QSettings>
#include <QVariantMap>

#include <cmath>

#include "AppSettings.h"
#include "AppLanguage.h"
#include "AppPaths.h"
#include "qmlsurface/QmlSurfaceAllowlist.h"
#include "support/LogCapture.h"
#include "support/TestWiring.h"

class tst_AppSettings : public QObject
{
    Q_OBJECT

private slots:
    void qmlSurfaceIsExactlyTheAllowlist();

    void initTestCase();
    void init();
    void cleanup();

    void testDefaults();

    void testRadiusValidation_data();
    void testRadiusValidation();
    void testRadiusWriteRejectsOutOfSet();
    void testRadiusOptions();

    void testUnitsValidation_data();
    void testUnitsValidation();
    void testUnitsWriteRejectsUnknown();

    void testFilterCoercion_data();
    void testFilterCoercion();

    void testLastCentreValidation_data();
    void testLastCentreValidation();
    void testLastCentreQuantisedToThreeDecimals();
    void testLastCentreWriteRejectsOutOfRange();
    void testLastCentrePartialPairIsNoCentre();
    void testLastCentreUnchangedWriteIsSilent();

    void testUnknownKeysIgnored();
    void testSchemaMismatchResets();
    void testTruncatedAndGarbageFile();

    void testResetAll();
    void testResetAllErasesTheManualCentreKeysFromDisk();

    void testSettingsFileIsOwnerReadWriteOnly();
    void testDataDirIsOwnerOnly();

    // FR-54 / ADR-066 / MIT-STO-08 / MIT-LOG-02(v)
    void testLanguageDefaults();
    void testLanguageSetterAcceptsEveryChoice_data();
    void testLanguageSetterAcceptsEveryChoice();
    void testLanguageSetterRejectsSilently_data();
    void testLanguageSetterRejectsSilently();
    void testLanguageSameValueIsSilent();
    void testLanguageSystemRemovesTheKey();
    void testLanguageHostileStoredValues_data();
    void testLanguageHostileStoredValues();
    void testReadStartupLanguageMatchesConstructor_data();
    void testReadStartupLanguageMatchesConstructor();
    void testReadStartupLanguageCreatesNoFile();
    void testReadStartupLanguageSchemaMismatchIsReadOnly();
    void testRunningLanguageIsConstant();
    void testResetAllNotifiesLanguage();
    void testLanguageOptions();

private:
    static QByteArray fileBytes();
    // Writes settings.conf directly, then returns a fresh AppSettings over it.
    AppSettings *withFile(const QString &contents);

    QTemporaryDir *m_tmp;
    AppSettings *m_settings;
};

void tst_AppSettings::initTestCase()
{
    TST_INSTALL_WIRING_MESSAGE_HANDLER();
    QCoreApplication::setOrganizationName(QLatin1String("harbour-sailtoilet"));
    QCoreApplication::setApplicationName(QLatin1String("harbour-sailtoilet"));
}

void tst_AppSettings::init()
{
    m_tmp = new QTemporaryDir;
    QVERIFY(m_tmp->isValid());
    // See tst_unitformatter for why XDG_* and not setTestModeEnabled().
    qputenv("XDG_DATA_HOME", m_tmp->path().toUtf8());
    qputenv("XDG_CACHE_HOME", m_tmp->path().toUtf8());
    m_settings = 0;
}

void tst_AppSettings::cleanup()
{
    delete m_settings;
    m_settings = 0;
    delete m_tmp;
    m_tmp = 0;
}

AppSettings *tst_AppSettings::withFile(const QString &contents)
{
    const QString path = AppPaths::settingsPath();   // also creates dataDir
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return 0;
    }
    QTextStream out(&f);
    out << contents;
    out.flush();
    f.close();

    delete m_settings;
    m_settings = new AppSettings;
    return m_settings;
}

// ---- defaults --------------------------------------------------------

void tst_AppSettings::testDefaults()
{
    m_settings = new AppSettings;
    QCOMPARE(m_settings->radiusMetres(), 1000);          // the default radius
    QCOMPARE(m_settings->units(), int(AppSettings::Metric));
    QCOMPARE(m_settings->filterWheelchair(), false);
    QCOMPARE(m_settings->filterChangingTable(), false);
    QCOMPARE(m_settings->filterFree(), false);
    QCOMPARE(m_settings->filterOpenNow(), false);
    QCOMPARE(m_settings->hasLastCentre(), false);
    QCOMPARE(m_settings->lastCentreManual(), false);
}

// ---- radius ----------------------------------------------------------

void tst_AppSettings::testRadiusValidation_data()
{
    QTest::addColumn<QString>("stored");
    QTest::addColumn<int>("expected");

    QTest::newRow("valid 500") << "500" << 500;
    QTest::newRow("valid 1000") << "1000" << 1000;
    QTest::newRow("valid 2000") << "2000" << 2000;
    QTest::newRow("valid 5000") << "5000" << 5000;
    // Not in the allowed set: rejected, not clamped to a neighbour, so a
    // hand-edited file cannot widen the search.
    QTest::newRow("near miss below") << "999" << 1000;
    QTest::newRow("near miss above") << "1001" << 1000;
    QTest::newRow("whole city") << "100000" << 1000;
    QTest::newRow("negative") << "-500" << 1000;
    QTest::newRow("zero") << "0" << 1000;
    QTest::newRow("not a number") << "banana" << 1000;
    QTest::newRow("empty") << "" << 1000;
    QTest::newRow("float") << "1000.5" << 1000;
    QTest::newRow("hex") << "0x1f4" << 1000;
    QTest::newRow("overflows int") << "99999999999999999999" << 1000;
    QTest::newRow("leading space") << " 5000" << 5000;
}

void tst_AppSettings::testRadiusValidation()
{
    QFETCH(QString, stored);
    QFETCH(int, expected);
    AppSettings *s = withFile(QString("[schema]\nversion=1\n\n[search]\nradiusMetres=%1\n").arg(stored));
    QVERIFY(s);
    QCOMPARE(s->radiusMetres(), expected);
}

void tst_AppSettings::testRadiusWriteRejectsOutOfSet()
{
    m_settings = new AppSettings;
    QSignalSpy spy(m_settings, SIGNAL(radiusMetresChanged()));
    TST_VERIFY_SPY(spy);

    m_settings->setRadiusMetres(2000);
    QCOMPARE(m_settings->radiusMetres(), 2000);
    QCOMPARE(spy.count(), 1);

    // Silently ignored, and no spurious notify.
    m_settings->setRadiusMetres(1500);
    QCOMPARE(m_settings->radiusMetres(), 2000);
    m_settings->setRadiusMetres(-1);
    QCOMPARE(m_settings->radiusMetres(), 2000);
    m_settings->setRadiusMetres(0);
    QCOMPARE(m_settings->radiusMetres(), 2000);
    m_settings->setRadiusMetres(1000000);
    QCOMPARE(m_settings->radiusMetres(), 2000);
    QCOMPARE(spy.count(), 1);
}

void tst_AppSettings::testRadiusOptions()
{
    m_settings = new AppSettings;
    const QStringList opts = m_settings->radiusOptions();
    QCOMPARE(opts.size(), 4);
    QCOMPARE(opts.at(0), QString("500"));
    QCOMPARE(opts.at(1), QString("1000"));
    QCOMPARE(opts.at(2), QString("2000"));
    QCOMPARE(opts.at(3), QString("5000"));
    // Every offered option must be one the writer actually accepts.
    for (int i = 0; i < opts.size(); ++i) {
        m_settings->setRadiusMetres(opts.at(i).toInt());
        QCOMPARE(m_settings->radiusMetres(), opts.at(i).toInt());
    }
}

// ---- units -----------------------------------------------------------

void tst_AppSettings::testUnitsValidation_data()
{
    QTest::addColumn<QString>("stored");
    QTest::addColumn<int>("expected");

    QTest::newRow("metric") << "0" << 0;
    QTest::newRow("imperial") << "1" << 1;
    QTest::newRow("out of range") << "2" << 0;
    QTest::newRow("negative") << "-1" << 0;
    QTest::newRow("word") << "imperial" << 0;
    QTest::newRow("empty") << "" << 0;
    QTest::newRow("float") << "1.0" << 0;
}

void tst_AppSettings::testUnitsValidation()
{
    QFETCH(QString, stored);
    QFETCH(int, expected);
    AppSettings *s = withFile(QString("[schema]\nversion=1\n\n[display]\nunits=%1\n").arg(stored));
    QVERIFY(s);
    QCOMPARE(s->units(), expected);
}

void tst_AppSettings::testUnitsWriteRejectsUnknown()
{
    m_settings = new AppSettings;
    m_settings->setUnits(int(AppSettings::Imperial));
    QCOMPARE(m_settings->units(), 1);
    m_settings->setUnits(7);
    QCOMPARE(m_settings->units(), 1);
    m_settings->setUnits(-3);
    QCOMPARE(m_settings->units(), 1);
}

// ---- filters ---------------------------------------------------------

void tst_AppSettings::testFilterCoercion_data()
{
    QTest::addColumn<QString>("stored");
    QTest::addColumn<bool>("expected");

    QTest::newRow("true") << "true" << true;
    QTest::newRow("one") << "1" << true;
    QTest::newRow("false") << "false" << false;
    QTest::newRow("zero") << "0" << false;
    QTest::newRow("mixed case true") << "TRUE" << true;
    // Anything unrecognised coerces to false, the safe direction (it shows
    // more results). Stricter than QVariant::toBool(), which would read most
    // non-empty strings as true.
    QTest::newRow("garbage") << "yes please" << false;
    QTest::newRow("empty") << "" << false;
    QTest::newRow("negative") << "-1" << false;
    QTest::newRow("two") << "2" << false;
    QTest::newRow("on") << "on" << false;
}

void tst_AppSettings::testFilterCoercion()
{
    QFETCH(QString, stored);
    QFETCH(bool, expected);
    AppSettings *s = withFile(QString("[schema]\nversion=1\n\n[filters]\n"
                                      "wheelchair=%1\nchangingTable=%1\nfree=%1\nopenNow=%1\n")
                              .arg(stored));
    QVERIFY(s);
    QCOMPARE(s->filterWheelchair(), expected);
    QCOMPARE(s->filterChangingTable(), expected);
    QCOMPARE(s->filterFree(), expected);
    QCOMPARE(s->filterOpenNow(), expected);
}

// ---- last centre -----------------------------------------------------

void tst_AppSettings::testLastCentreValidation_data()
{
    QTest::addColumn<QString>("lat");
    QTest::addColumn<QString>("lon");
    QTest::addColumn<bool>("expectHas");

    QTest::newRow("valid") << "52.520" << "13.405" << true;
    QTest::newRow("valid negative") << "-33.869" << "-70.669" << true;
    QTest::newRow("exact bounds") << "90" << "180" << true;
    QTest::newRow("lat too high") << "90.001" << "13.405" << false;
    QTest::newRow("lat too low") << "-91" << "13.405" << false;
    QTest::newRow("lon too high") << "52.520" << "180.001" << false;
    QTest::newRow("lon too low") << "52.520" << "-181" << false;
    QTest::newRow("lat nan") << "nan" << "13.405" << false;
    QTest::newRow("lon inf") << "52.520" << "inf" << false;
    QTest::newRow("lat garbage") << "north" << "13.405" << false;
    QTest::newRow("lat empty") << "" << "13.405" << false;
    QTest::newRow("both garbage") << "!!" << "??" << false;
}

void tst_AppSettings::testLastCentreValidation()
{
    QFETCH(QString, lat);
    QFETCH(QString, lon);
    QFETCH(bool, expectHas);

    AppSettings *s = withFile(QString("[schema]\nversion=1\n\n[search]\n"
                                      "lastCentreLat=%1\nlastCentreLon=%2\nlastCentreManual=true\n")
                              .arg(lat, lon));
    QVERIFY(s);
    QCOMPARE(s->hasLastCentre(), expectHas);
    if (!expectHas) {
        // Must degrade to "no stored centre", never to (0, 0).
        QCOMPARE(s->lastCentreLat(), 0.0);
        QCOMPARE(s->lastCentreLon(), 0.0);
    }
    QVERIFY(std::isfinite(s->lastCentreLat()));
    QVERIFY(std::isfinite(s->lastCentreLon()));
    QVERIFY(s->lastCentreLat() >= -90.0 && s->lastCentreLat() <= 90.0);
    QVERIFY(s->lastCentreLon() >= -180.0 && s->lastCentreLon() <= 180.0);
}

void tst_AppSettings::testLastCentreQuantisedToThreeDecimals()
{
    m_settings = new AppSettings;
    m_settings->setLastCentre(52.5200066, 13.4049540, true);
    QVERIFY(m_settings->hasLastCentre());
    QCOMPARE(m_settings->lastCentreManual(), true);

    // ~110 m. A full-precision fix must never reach the file.
    QVERIFY(std::fabs(m_settings->lastCentreLat() - 52.520) < 1e-9);
    QVERIFY(std::fabs(m_settings->lastCentreLon() - 13.405) < 1e-9);

    m_settings->setLastCentre(-33.8688123, -70.6693987, false);
    QVERIFY(std::fabs(m_settings->lastCentreLat() - (-33.869)) < 1e-9);
    QVERIFY(std::fabs(m_settings->lastCentreLon() - (-70.669)) < 1e-9);
    QCOMPARE(m_settings->lastCentreManual(), false);

    // The quantisation must survive the round trip to disk, not just live
    // in the QSettings cache.
    m_settings->sync();
    delete m_settings;
    m_settings = new AppSettings;
    QVERIFY(std::fabs(m_settings->lastCentreLat() - (-33.869)) < 1e-9);
    QVERIFY(std::fabs(m_settings->lastCentreLon() - (-70.669)) < 1e-9);

    // And nothing more precise is anywhere in the bytes on disk.
    QFile f(AppPaths::settingsPath());
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(f.readAll());
    QVERIFY(!text.contains(QLatin1String("8688")));
    QVERIFY(!text.contains(QLatin1String("6693")));

    // Individual setters quantise too.
    m_settings->setLastCentreLat(1.23456789);
    QVERIFY(std::fabs(m_settings->lastCentreLat() - 1.235) < 1e-9);
    m_settings->setLastCentreLon(-1.23456789);
    QVERIFY(std::fabs(m_settings->lastCentreLon() - (-1.235)) < 1e-9);
}

void tst_AppSettings::testLastCentreUnchangedWriteIsSilent()
{
    m_settings = new AppSettings;
    QSignalSpy spy(m_settings, SIGNAL(lastCentreChanged()));
    m_settings->setLastCentre(52.5200066, 13.4049540, true);
    QCOMPARE(spy.count(), 1);

    // Same ~110 m cell, same mode: no file rewrite and no notify.
    m_settings->setLastCentre(52.5201, 13.4051, true);
    m_settings->setLastCentre(52.520, 13.405, true);
    QCOMPARE(spy.count(), 1);

    // A different cell or a different mode is still a real change.
    m_settings->setLastCentre(52.520, 13.405, false);
    QCOMPARE(spy.count(), 2);
    m_settings->setLastCentre(52.530, 13.405, false);
    QCOMPARE(spy.count(), 3);
}

void tst_AppSettings::testLastCentreWriteRejectsOutOfRange()
{
    m_settings = new AppSettings;
    m_settings->setLastCentre(52.520, 13.405, true);

    // Rejected, and the previous good value is left intact.
    m_settings->setLastCentre(qQNaN(), 13.405, true);
    QVERIFY(std::fabs(m_settings->lastCentreLat() - 52.520) < 1e-9);
    m_settings->setLastCentre(52.520, qInf(), true);
    QVERIFY(std::fabs(m_settings->lastCentreLon() - 13.405) < 1e-9);
    m_settings->setLastCentre(91.0, 13.405, true);
    QVERIFY(std::fabs(m_settings->lastCentreLat() - 52.520) < 1e-9);
    m_settings->setLastCentre(52.520, 181.0, true);
    QVERIFY(std::fabs(m_settings->lastCentreLon() - 13.405) < 1e-9);

    m_settings->setLastCentreLat(-90.5);
    QVERIFY(std::fabs(m_settings->lastCentreLat() - 52.520) < 1e-9);
    m_settings->setLastCentreLon(qQNaN());
    QVERIFY(std::fabs(m_settings->lastCentreLon() - 13.405) < 1e-9);

    QVERIFY(m_settings->hasLastCentre());
    m_settings->clearLastCentre();
    QVERIFY(!m_settings->hasLastCentre());
}

void tst_AppSettings::testLastCentrePartialPairIsNoCentre()
{
    // A half-written pair must read as "no stored centre" rather than as a
    // point on the prime meridian.
    AppSettings *s = withFile("[schema]\nversion=1\n\n[search]\nlastCentreLat=52.520\n");
    QVERIFY(s);
    QCOMPARE(s->hasLastCentre(), false);

    s = withFile("[schema]\nversion=1\n\n[search]\nlastCentreLon=13.405\n");
    QVERIFY(s);
    QCOMPARE(s->hasLastCentre(), false);
}

// ---- whole-file robustness -------------------------------------------

void tst_AppSettings::testUnknownKeysIgnored()
{
    AppSettings *s = withFile(
        "[schema]\nversion=1\n\n"
        "[search]\nradiusMetres=2000\nsomethingElse=42\n\n"
        "[telemetry]\nendpoint=https://evil.example/collect\nenabled=true\n\n"
        "[display]\nunits=1\ntheme=hotpink\n");
    QVERIFY(s);
    // Known keys still read correctly; unknown ones are simply never read.
    QCOMPARE(s->radiusMetres(), 2000);
    QCOMPARE(s->units(), 1);
    // ... and resetAll() removes them entirely rather than leaving them.
    s->resetAll();
    QFile f(AppPaths::settingsPath());
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(f.readAll());
    QVERIFY(!text.contains(QLatin1String("telemetry")));
    QVERIFY(!text.contains(QLatin1String("hotpink")));
}

void tst_AppSettings::testSchemaMismatchResets()
{
    AppSettings *s = withFile("[schema]\nversion=99\n\n[search]\nradiusMetres=5000\n"
                              "lastCentreLat=52.520\nlastCentreLon=13.405\n\n"
                              "[display]\nunits=1\n");
    QVERIFY(s);
    QCOMPARE(s->radiusMetres(), 1000);
    QCOMPARE(s->units(), 0);
    QCOMPARE(s->hasLastCentre(), false);

    s = withFile("[schema]\nversion=not-a-number\n\n[search]\nradiusMetres=5000\n");
    QVERIFY(s);
    QCOMPARE(s->radiusMetres(), 1000);

    // A file with no schema stamp at all is stamped, not wiped -- there is
    // nothing to disagree with.
    s = withFile("[search]\nradiusMetres=5000\n");
    QVERIFY(s);
    QCOMPARE(s->radiusMetres(), 5000);
}

void tst_AppSettings::testTruncatedAndGarbageFile()
{
    // None of these may crash, hang, or produce an out-of-range value.
    AppSettings *s = withFile("[search");                       // truncated header
    QVERIFY(s);
    QCOMPARE(s->radiusMetres(), 1000);

    s = withFile("radiusMetres=5000\n");                        // no section
    QVERIFY(s);
    QCOMPARE(s->radiusMetres(), 1000);

    s = withFile(QString(4096, QLatin1Char('\xff')));           // binary junk
    QVERIFY(s);
    QCOMPARE(s->radiusMetres(), 1000);
    QCOMPARE(s->units(), 0);
    QCOMPARE(s->hasLastCentre(), false);

    s = withFile("[search]\nradiusMetres=");                    // key, no value
    QVERIFY(s);
    QCOMPARE(s->radiusMetres(), 1000);

    s = withFile("");                                           // empty file
    QVERIFY(s);
    QCOMPARE(s->radiusMetres(), 1000);
}

void tst_AppSettings::testResetAll()
{
    m_settings = new AppSettings;
    m_settings->setRadiusMetres(5000);
    m_settings->setUnits(int(AppSettings::Imperial));
    m_settings->setFilterWheelchair(true);
    m_settings->setFilterChangingTable(true);
    m_settings->setFilterFree(true);
    m_settings->setFilterOpenNow(true);
    m_settings->setLastCentre(52.520, 13.405, true);
    m_settings->sync();

    QSignalSpy radiusSpy(m_settings, SIGNAL(radiusMetresChanged()));
    TST_VERIFY_SPY(radiusSpy);
    QSignalSpy centreSpy(m_settings, SIGNAL(lastCentreChanged()));
    TST_VERIFY_SPY(centreSpy);

    m_settings->resetAll();

    QCOMPARE(m_settings->radiusMetres(), 1000);
    QCOMPARE(m_settings->units(), 0);
    QCOMPARE(m_settings->filterWheelchair(), false);
    QCOMPARE(m_settings->filterChangingTable(), false);
    QCOMPARE(m_settings->filterFree(), false);
    QCOMPARE(m_settings->filterOpenNow(), false);
    QCOMPARE(m_settings->hasLastCentre(), false);
    QCOMPARE(m_settings->lastCentreManual(), false);
    QVERIFY(radiusSpy.count() >= 1);
    QVERIFY(centreSpy.count() >= 1);

    // The coordinate is gone from the bytes on disk, not just the accessor.
    // resetAll() syncs, so this is the on-disk state.
    QFile f(AppPaths::settingsPath());
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(f.readAll());
    QVERIFY(!text.contains(QLatin1String("52.52")));
    QVERIFY(!text.contains(QLatin1String("13.405")));
    QVERIFY(!text.contains(QLatin1String("lastCentre")));

    // And it survives a reload.
    delete m_settings;
    m_settings = new AppSettings;
    QCOMPARE(m_settings->radiusMetres(), 1000);
    QCOMPARE(m_settings->hasLastCentre(), false);
}

// After resetAll() none of the three last-centre key names remains in
// settings.conf, not just their values: a leftover `lastCentreManual` line
// still records that a place was once chosen by hand. The manual flag is set
// to true so the key is really written first.
void tst_AppSettings::testResetAllErasesTheManualCentreKeysFromDisk()
{
    m_settings = new AppSettings;
    m_settings->setLastCentre(52.520, 13.405, true);
    m_settings->sync();

    // Precondition: all three keys really ARE on disk, or the assertions
    // below would pass against a file that never had them.
    QFile before(AppPaths::settingsPath());
    QVERIFY(before.open(QIODevice::ReadOnly));
    const QString beforeText = QString::fromUtf8(before.readAll());
    before.close();
    QVERIFY2(beforeText.contains(QLatin1String("lastCentreLat")), qPrintable(beforeText));
    QVERIFY2(beforeText.contains(QLatin1String("lastCentreLon")), qPrintable(beforeText));
    QVERIFY2(beforeText.contains(QLatin1String("lastCentreManual")), qPrintable(beforeText));
    QCOMPARE(m_settings->hasLastCentre(), true);
    QCOMPARE(m_settings->lastCentreManual(), true);

    m_settings->resetAll();

    QCOMPARE(m_settings->hasLastCentre(), false);
    QCOMPARE(m_settings->lastCentreManual(), false);

    // resetAll() syncs, so this is the on-disk state.
    QFile after(AppPaths::settingsPath());
    QVERIFY(after.open(QIODevice::ReadOnly));
    const QString afterText = QString::fromUtf8(after.readAll());
    after.close();
    QVERIFY2(!afterText.contains(QLatin1String("lastCentreLat")), qPrintable(afterText));
    QVERIFY2(!afterText.contains(QLatin1String("lastCentreLon")), qPrintable(afterText));
    QVERIFY2(!afterText.contains(QLatin1String("lastCentreManual")), qPrintable(afterText));
    // And the values, for completeness.
    QVERIFY2(!afterText.contains(QLatin1String("52.52")), qPrintable(afterText));
    QVERIFY2(!afterText.contains(QLatin1String("13.405")), qPrintable(afterText));

    // A fresh reader over the same file agrees.
    delete m_settings;
    m_settings = new AppSettings;
    QCOMPARE(m_settings->hasLastCentre(), false);
    QCOMPARE(m_settings->lastCentreManual(), false);
}

// ---- file permissions ------------------------------------------------

void tst_AppSettings::testSettingsFileIsOwnerReadWriteOnly()
{
    m_settings = new AppSettings;
    m_settings->setRadiusMetres(2000);
    m_settings->sync();

    const QString path = AppPaths::settingsPath();
    QVERIFY2(QFileInfo(path).exists(), qPrintable(path));

    const QFile::Permissions p = QFile::permissions(path);
    QVERIFY(p & QFileDevice::ReadOwner);
    QVERIFY(p & QFileDevice::WriteOwner);
    // 0600: nothing for group or other, and not executable.
    QVERIFY(!(p & QFileDevice::ExeOwner));
    QVERIFY(!(p & QFileDevice::ReadGroup));
    QVERIFY(!(p & QFileDevice::WriteGroup));
    QVERIFY(!(p & QFileDevice::ExeGroup));
    QVERIFY(!(p & QFileDevice::ReadOther));
    QVERIFY(!(p & QFileDevice::WriteOther));
    QVERIFY(!(p & QFileDevice::ExeOther));

    // A file left world-readable by an older build is tightened, not merely
    // created tight once.
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                | QFileDevice::ReadGroup | QFileDevice::ReadOther);
    m_settings->sync();
    const QFile::Permissions after = QFile::permissions(path);
    QVERIFY(!(after & QFileDevice::ReadGroup));
    QVERIFY(!(after & QFileDevice::ReadOther));
}

void tst_AppSettings::testDataDirIsOwnerOnly()
{
    const QString dir = AppPaths::dataDir();
    QVERIFY(QFileInfo(dir).isDir());

    QFile::Permissions p = QFile::permissions(dir);
    QVERIFY(p & QFileDevice::ReadOwner);
    QVERIFY(p & QFileDevice::WriteOwner);
    QVERIFY(p & QFileDevice::ExeOwner);
    QVERIFY(!(p & QFileDevice::ReadGroup));
    QVERIFY(!(p & QFileDevice::WriteGroup));
    QVERIFY(!(p & QFileDevice::ExeGroup));
    QVERIFY(!(p & QFileDevice::ReadOther));
    QVERIFY(!(p & QFileDevice::WriteOther));
    QVERIFY(!(p & QFileDevice::ExeOther));

    const QString tiles = AppPaths::tileCacheDir();
    QVERIFY(QFileInfo(tiles).isDir());
    p = QFile::permissions(tiles);
    QVERIFY(p & QFileDevice::ReadOwner);
    QVERIFY(!(p & QFileDevice::ReadGroup));
    QVERIFY(!(p & QFileDevice::ReadOther));

    // Loosened by hand, then tightened again on the next call.
    QFile::setPermissions(tiles, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                 | QFileDevice::ExeOwner | QFileDevice::ReadOther
                                 | QFileDevice::ExeOther);
    QVERIFY(!(QFile::permissions(AppPaths::tileCacheDir()) & QFileDevice::ReadOther));

    // The paths themselves are in the expected locations.
    QVERIFY(AppPaths::dbPath().endsWith(QLatin1String("/sailtoilet.db")));
    QVERIFY(AppPaths::settingsPath().endsWith(QLatin1String("/settings.conf")));
    QVERIFY(AppPaths::tileCacheDir().endsWith(QLatin1String("/tiles")));
    QVERIFY(AppPaths::dbPath().startsWith(AppPaths::dataDir()));
    QVERIFY(AppPaths::settingsPath().startsWith(AppPaths::dataDir()));
    QVERIFY(AppPaths::tileCacheDir().startsWith(AppPaths::cacheDir()));
}

// ---- language (FR-54, ADR-066, MIT-STO-08) -----------------------------

QByteArray tst_AppSettings::fileBytes()
{
    QFile f(AppPaths::settingsPath());
    if (!f.open(QIODevice::ReadOnly)) return QByteArray();
    return f.readAll();
}

void tst_AppSettings::testLanguageDefaults()
{
    m_settings = new AppSettings;
    QCOMPARE(m_settings->language(), QStringLiteral("system"));
    QCOMPARE(m_settings->runningLanguage(), QStringLiteral("system"));
    QCOMPARE(m_settings->property("language").toString(), QStringLiteral("system"));
    QCOMPARE(m_settings->property("runningLanguage").toString(), QStringLiteral("system"));
    // A fresh default file never carries the key.
    QVERIFY(!fileBytes().contains("language"));
}

void tst_AppSettings::testLanguageSetterAcceptsEveryChoice_data()
{
    QTest::addColumn<QString>("code");
    QTest::newRow("en") << "en";
    QTest::newRow("es") << "es";
    QTest::newRow("ru") << "ru";
    QTest::newRow("sv") << "sv";
    QTest::newRow("system") << "system";
}

void tst_AppSettings::testLanguageSetterAcceptsEveryChoice()
{
    QFETCH(QString, code);
    m_settings = new AppSettings;
    // "system" is the default, so start from another choice to make the
    // "system" row an actual change.
    if (code == QLatin1String("system")) {
        m_settings->setLanguage(QStringLiteral("sv"));
        QCOMPARE(m_settings->language(), QStringLiteral("sv"));
    }
    QSignalSpy spy(m_settings, SIGNAL(languageChanged()));
    TST_VERIFY_SPY(spy);

    TestLog::LogCapture capture;
    m_settings->setLanguage(code);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(m_settings->language(), code);
    TST_VERIFY_NO_UNEXPECTED_LOG(capture);

    // Persisted (setLanguage syncs): a separate reader over the same file
    // sees it without any further sync() from this object.
    QCOMPARE(AppSettings::readStartupLanguage(), code);
    AppSettings fresh;
    QCOMPARE(fresh.language(), code);
    QCOMPARE(fresh.runningLanguage(), code);
}

void tst_AppSettings::testLanguageSetterRejectsSilently_data()
{
    QTest::addColumn<QString>("value");
    QTest::newRow("empty") << QString();
    QTest::newRow("upper EN") << "EN";
    QTest::newRow("path") << "../x";
    QTest::newRow("trailing newline") << "sv\n";
    QTest::newRow("untranslated de") << "de";
    QTest::newRow("4 KiB") << QString(4096, QLatin1Char('q'));
}

void tst_AppSettings::testLanguageSetterRejectsSilently()
{
    QFETCH(QString, value);
    m_settings = new AppSettings;
    m_settings->setLanguage(QStringLiteral("es"));
    const QByteArray before = fileBytes();
    QVERIFY(before.contains("language=es"));

    QSignalSpy spy(m_settings, SIGNAL(languageChanged()));
    TST_VERIFY_SPY(spy);
    TestLog::LogCapture capture;
    capture.allow("sailtoilet.app", "rejected unknown language value",
                  "the setter's one fixed rejection line (MIT-LOG-02(v))");
    m_settings->setLanguage(value);
    m_settings->sync();

    QCOMPARE(spy.count(), 0);
    QCOMPARE(m_settings->language(), QStringLiteral("es"));
    QCOMPARE(fileBytes(), before);
    QCOMPARE(capture.countContaining(QStringLiteral("rejected unknown language value")), 1);
    TST_VERIFY_NO_UNEXPECTED_LOG(capture);
    // The rejected value never reaches the log.
    if (!value.isEmpty()) {
        const QStringList all = capture.messages();
        for (int i = 0; i < all.size(); ++i) {
            QVERIFY2(!all.at(i).contains(value), qPrintable(all.at(i)));
        }
    }
}

void tst_AppSettings::testLanguageSameValueIsSilent()
{
    m_settings = new AppSettings;
    QSignalSpy spy(m_settings, SIGNAL(languageChanged()));
    TST_VERIFY_SPY(spy);

    m_settings->setLanguage(QStringLiteral("system"));       // already the default
    QCOMPARE(spy.count(), 0);
    m_settings->setLanguage(QStringLiteral("ru"));
    QCOMPARE(spy.count(), 1);
    m_settings->setLanguage(QStringLiteral("ru"));
    QCOMPARE(spy.count(), 1);
}

// "system" removes the key, so a file that went sv -> system is
// byte-identical to one that never had a language choice (the 1.8.12 shape).
void tst_AppSettings::testLanguageSystemRemovesTheKey()
{
    m_settings = new AppSettings;
    m_settings->sync();
    const QByteArray pristine = fileBytes();
    QVERIFY(!pristine.isEmpty());
    QVERIFY(!pristine.contains("language"));

    m_settings->setLanguage(QStringLiteral("sv"));
    QVERIFY2(fileBytes().contains("language=sv"), fileBytes().constData());

    m_settings->setLanguage(QStringLiteral("system"));
    m_settings->sync();
    const QByteArray after = fileBytes();
    QVERIFY2(!after.contains("language"), after.constData());
    QCOMPARE(after, pristine);

    const QSettings raw(AppPaths::settingsPath(), QSettings::IniFormat);
    QVERIFY(!raw.contains(QStringLiteral("display/language")));
}

void tst_AppSettings::testLanguageHostileStoredValues_data()
{
    QTest::addColumn<QString>("line");
    QTest::newRow("path") << "language=../x";
    QTest::newRow("upper") << "language=EN";
    QTest::newRow("comma list") << "language=a,b";
    QTest::newRow("comma with a code") << "language=sv,en";
    QTest::newRow("int") << "language=5";
    QTest::newRow("bytearray") << "language=@ByteArray(sv)";
    QTest::newRow("quoted") << "language=\"sv \"";
    QTest::newRow("untranslated") << "language=de";
    QTest::newRow("4 KiB") << (QStringLiteral("language=") + QString(4096, QLatin1Char('s')));
}

void tst_AppSettings::testLanguageHostileStoredValues()
{
    QFETCH(QString, line);
    const QString contents = QStringLiteral("[schema]\nversion=1\n\n[display]\n") + line
                             + QStringLiteral("\n");
    AppSettings *s = withFile(contents);
    QVERIFY(s);
    QCOMPARE(s->language(), QStringLiteral("system"));
    QCOMPARE(s->runningLanguage(), QStringLiteral("system"));
    QCOMPARE(AppSettings::readStartupLanguage(), QStringLiteral("system"));
}

void tst_AppSettings::testReadStartupLanguageMatchesConstructor_data()
{
    QTest::addColumn<QString>("code");
    QTest::newRow("en") << "en";
    QTest::newRow("es") << "es";
    QTest::newRow("ru") << "ru";
    QTest::newRow("sv") << "sv";
}

void tst_AppSettings::testReadStartupLanguageMatchesConstructor()
{
    QFETCH(QString, code);
    // Stored in the shape the setter writes, by hand, so neither side under
    // test produced it.
    const QString contents = QStringLiteral("[display]\nlanguage=") + code
                             + QStringLiteral("\n\n[schema]\nversion=1\n");
    const QString path = AppPaths::settingsPath();
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(contents.toUtf8());
    }
    const QByteArray before = fileBytes();
    const QString predicted = AppSettings::readStartupLanguage();
    QCOMPARE(fileBytes(), before);                  // read-only
    QCOMPARE(predicted, code);

    m_settings = new AppSettings;
    QCOMPARE(m_settings->language(), predicted);
    QCOMPARE(m_settings->runningLanguage(), predicted);
}

// MIT-STO-08(d): with no settings file, the startup read creates none --
// including in the destructor of its untouched QSettings.
void tst_AppSettings::testReadStartupLanguageCreatesNoFile()
{
    const QString path = AppPaths::settingsPath();
    QVERIFY(!QFileInfo(path).exists());

    // A bare, untouched QSettings writes nothing when destroyed.
    {
        const QSettings untouched(path, QSettings::IniFormat);
        QCOMPARE(untouched.value(QStringLiteral("display/language")).isValid(), false);
    }
    QVERIFY(!QFileInfo(path).exists());

    QCOMPARE(AppSettings::readStartupLanguage(), QStringLiteral("system"));
    QVERIFY(!QFileInfo(path).exists());
    QVERIFY(QDir(AppPaths::dataDir()).entryList(QDir::Files | QDir::Hidden).isEmpty());
}

// A schema mismatch means the constructor will wipe the file, so the startup
// read answers "system" -- and leaves the file exactly as it was for the
// constructor to deal with.
void tst_AppSettings::testReadStartupLanguageSchemaMismatchIsReadOnly()
{
    const QString path = AppPaths::settingsPath();
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("[schema]\nversion=99\n\n[display]\nlanguage=sv\n");
    }
    const QByteArray before = fileBytes();
    const QDateTime mtime = QFileInfo(path).lastModified();

    QCOMPARE(AppSettings::readStartupLanguage(), QStringLiteral("system"));
    QCOMPARE(fileBytes(), before);
    QCOMPARE(QFileInfo(path).lastModified(), mtime);

    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("[schema]\nversion=garbage\n\n[display]\nlanguage=ru\n");
    }
    const QByteArray before2 = fileBytes();
    QCOMPARE(AppSettings::readStartupLanguage(), QStringLiteral("system"));
    QCOMPARE(fileBytes(), before2);

    // And the constructor agrees with the prediction.
    TestLog::LogCapture capture;
    capture.allow("sailtoilet.app", "settings schema mismatch",
                  "the constructor's wipe of a mismatched file");
    m_settings = new AppSettings;
    QCOMPARE(m_settings->language(), QStringLiteral("system"));
    QCOMPARE(m_settings->runningLanguage(), QStringLiteral("system"));
    TST_VERIFY_NO_UNEXPECTED_LOG(capture);
}

void tst_AppSettings::testRunningLanguageIsConstant()
{
    const QMetaObject &mo = AppSettings::staticMetaObject;
    const QMetaProperty prop = mo.property(mo.indexOfProperty("runningLanguage"));
    QVERIFY(prop.isValid());
    QVERIFY(prop.isConstant());
    QVERIFY(!prop.isWritable());

    withFile(QStringLiteral("[schema]\nversion=1\n\n[display]\nlanguage=ru\n"));
    QVERIFY(m_settings);
    QCOMPARE(m_settings->runningLanguage(), QStringLiteral("ru"));

    m_settings->setLanguage(QStringLiteral("sv"));
    QCOMPARE(m_settings->language(), QStringLiteral("sv"));
    QCOMPARE(m_settings->runningLanguage(), QStringLiteral("ru"));

    m_settings->setLanguage(QStringLiteral("system"));
    QCOMPARE(m_settings->runningLanguage(), QStringLiteral("ru"));

    m_settings->setLanguage(QStringLiteral("en"));
    m_settings->resetAll();
    QCOMPARE(m_settings->language(), QStringLiteral("system"));
    QCOMPARE(m_settings->runningLanguage(), QStringLiteral("ru"));
}

void tst_AppSettings::testResetAllNotifiesLanguage()
{
    m_settings = new AppSettings;
    m_settings->setLanguage(QStringLiteral("es"));
    QSignalSpy spy(m_settings, SIGNAL(languageChanged()));
    TST_VERIFY_SPY(spy);

    m_settings->resetAll();
    QCOMPARE(spy.count(), 1);
    QCOMPARE(m_settings->language(), QStringLiteral("system"));
    QVERIFY2(!fileBytes().contains("language"), fileBytes().constData());
    QCOMPARE(AppSettings::readStartupLanguage(), QStringLiteral("system"));
}

void tst_AppSettings::testLanguageOptions()
{
    m_settings = new AppSettings;
    const QByteArray before = fileBytes();
    QSignalSpy spy(m_settings, SIGNAL(languageChanged()));
    TST_VERIFY_SPY(spy);

    const QVariantList options = m_settings->languageOptions();
    const QStringList codes = AppLanguage::codes();
    QCOMPARE(options.size(), 4);
    QCOMPARE(codes.size(), 4);
    for (int i = 0; i < options.size(); ++i) {
        QCOMPARE(options.at(i).type(), QVariant::Map);
        const QVariantMap entry = options.at(i).toMap();
        QCOMPARE(entry.size(), 2);
        QCOMPARE(entry.value(QStringLiteral("code")).toString(), codes.at(i));
        QCOMPARE(entry.value(QStringLiteral("name")).toString(), AppLanguage::endonym(codes.at(i)));
        QVERIFY(!entry.value(QStringLiteral("name")).toString().isEmpty());
    }

    // Also callable by name, as QML does, and side-effect free.
    QVariantList viaMeta;
    QVERIFY(QMetaObject::invokeMethod(m_settings, "languageOptions",
                                      Q_RETURN_ARG(QVariantList, viaMeta)));
    QCOMPARE(viaMeta, options);
    QCOMPARE(spy.count(), 0);
    QCOMPARE(m_settings->language(), QStringLiteral("system"));
    m_settings->sync();
    QCOMPARE(fileBytes(), before);
}

// The QML-visible surface of AppSettings is exactly the allowlisted one
// (tests/qmlsurface/QmlSurfaceAllowlist.h).
void tst_AppSettings::qmlSurfaceIsExactlyTheAllowlist()
{
    {
        QString why;
        QVERIFY2(assertQmlSurface(AppSettings::staticMetaObject, &why), qPrintable(why));
    }
}

QTEST_APPLESS_MAIN(tst_AppSettings)
#include "tst_appsettings.moc"
