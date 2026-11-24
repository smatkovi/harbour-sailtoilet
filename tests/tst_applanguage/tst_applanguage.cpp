// AppLanguage: the in-app language choice (FR-54, ADR-066).
//
//   - MIT-STO-08(a): fromStored() turns every hostile stored value into
//     "system"; isChoice() is exact.
//   - MIT-STO-08(b): qmBaseName() is one of four literals with no '/', '\'
//     or '.', and a non-code installs nothing.
//   - MIT-STO-08(c): a missing or unusable catalogue installs nothing, T0
//     still answers (AC-21.9), and the one fault line is logged once.
//   - MIT-QML-21(a): the endonyms are short, markup- and digit-free, exact.
//   - MIT-QML-21(d): chain integrity over a pre-installed fake T0 (the -sv
//     fixture, standing in for libsailfishapp's system-language translator):
//     own contexts answered by the chosen language or English, plurals with
//     no "(s)", null-context ids and foreign contexts still reach T0.
//
// The fixture catalogues are compiled into this directory by
// tst_applanguage.pro at qmake time; SAILTOILET_QM_DIR names it.

#include <QtTest>
#include <cstring>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QScopedPointer>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTranslator>
#include <QVariant>
#include <QXmlStreamReader>

#include "AppLanguage.h"

#include "support/BakedPaths.h"
#include "support/LogCapture.h"
#include "support/TestWiring.h"

#ifndef SAILTOILET_QM_DIR
#  error "SAILTOILET_QM_DIR is not defined -- tst_applanguage.pro must set it"
#endif
#ifndef SAILTOILET_SRC_ROOT
#  error "SAILTOILET_SRC_ROOT is not defined -- tst_applanguage.pro must set it"
#endif

namespace {

const char kFaultLine[] = "app language catalogue not loaded; following the system";
const char kAppCategory[] = "sailtoilet.app";

const char *const kCatalogues[] = {
    "harbour-sailtoilet", "harbour-sailtoilet-es", "harbour-sailtoilet-ru",
    "harbour-sailtoilet-sv", "empty",
};

QString qmDir()
{
    return QString::fromLatin1(SAILTOILET_QM_DIR);
}

QString tr8(const char *context, const char *source, int n = -1)
{
    return QCoreApplication::translate(context, source, Q_NULLPTR, n);
}

// install() parents everything it builds to the application. The fake T0 is
// deliberately NOT a child of it, so this counts (and cleanup() deletes)
// exactly what install() left behind.
QList<QTranslator *> appTranslators()
{
    return QCoreApplication::instance()->findChildren<QTranslator *>(
        QString(), Qt::FindDirectChildrenOnly);
}

// Copies every compiled fixture into `dir`, so a case can delete or replace
// one without touching the suite's own build directory.
bool copyCatalogues(const QString &dir)
{
    for (const char *base : kCatalogues) {
        const QString name = QLatin1String(base) + QLatin1String(".qm");
        if (!QFile::copy(qmDir() + QLatin1Char('/') + name, dir + QLatin1Char('/') + name))
            return false;
    }
    return true;
}

QStringList tsContexts(const QString &path, QString *err)
{
    QStringList out;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        *err = QStringLiteral("cannot read %1").arg(path);
        return out;
    }
    QXmlStreamReader xml(&f);
    bool inContext = false;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement() && xml.name() == QLatin1String("context")) {
            inContext = true;
        } else if (xml.isEndElement() && xml.name() == QLatin1String("context")) {
            inContext = false;
        } else if (inContext && xml.isStartElement() && xml.name() == QLatin1String("name")) {
            out.append(xml.readElementText());
        }
    }
    if (xml.hasError())
        *err = QStringLiteral("%1: %2").arg(path, xml.errorString());
    return out;
}

} // namespace

class tst_applanguage : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();
    void cleanupTestCase();

    // Pure table and validation.
    void codesAreTheTableInDisplayOrder();
    void fromStoredRejectsHostileValues_data();
    void fromStoredRejectsHostileValues();
    void fromStoredAcceptsEachTableCode();
    void isChoiceIsExact_data();
    void isChoiceIsExact();
    void qmBaseNameIsAFixedLiteral();
    void endonymsAreExactAndInert();
    void ownContextsMatchTheEnglishCatalogue();

    // OwnContextFallback.
    void fallbackAnswersOnlyOwnContexts();

    // The Qt behaviour install() relies on.
    void emptyDelimitersDisableFuzzyLoad();

    // install().
    void installNonChoiceInstallsNothing_data();
    void installNonChoiceInstallsNothing();
    void installEnglishOverT0();
    void installRussianPluralForms();
    void installSpanishUnfinishedShowsEnglish();
    void installSwedishOverT0();
    void missingCatalogueInstallsNothing_data();
    void missingCatalogueInstallsNothing();
    void rejectedInstallInstallsNothing();

private:
    void verifyOnlyT0Answers();

    BakedPaths::Manifest m_manifest;
    QScopedPointer<QTranslator> m_t0;
};

void tst_applanguage::initTestCase()
{
    TST_INSTALL_WIRING_MESSAGE_HANDLER();
    TST_VERIFY_BAKED_DIR(SAILTOILET_QM_DIR, "tests/tst_applanguage");
    TST_VERIFY_BAKED_DIR(SAILTOILET_SRC_ROOT, "");

    const QString fixtures = QString::fromLatin1(SAILTOILET_SRC_ROOT)
                             + QLatin1String("/tests/tst_applanguage/fixtures/");
    for (const char *base : kCatalogues) {
        const QString ts = fixtures + QLatin1String(base) + QLatin1String(".ts");
        const QString qm = qmDir() + QLatin1Char('/') + QLatin1String(base) + QLatin1String(".qm");
        TST_BAKED_RECORD(m_manifest, ts);
        TST_BAKED_RECORD(m_manifest, qm);
        // A fixture edited after the last qmake run would test the old text.
        QVERIFY2(QFileInfo(qm).lastModified() >= QFileInfo(ts).lastModified(),
                 qPrintable(QStringLiteral("%1.qm is older than its fixture; re-run qmake")
                                .arg(QLatin1String(base))));
    }

    QVERIFY2(appTranslators().isEmpty(), "the application already has QTranslator children");

    // The fake T0: libsailfishapp's system-language translator, here Swedish.
    m_t0.reset(new QTranslator);
    QVERIFY(m_t0->load(QStringLiteral("harbour-sailtoilet-sv"), qmDir(),
                       QStringLiteral(""), QStringLiteral(".qm")));
    QVERIFY(QCoreApplication::installTranslator(m_t0.data()));
    verifyOnlyT0Answers();
}

void tst_applanguage::init()
{
    QVERIFY2(appTranslators().isEmpty(), "a previous case left translators installed");
}

void tst_applanguage::cleanup()
{
    // ~QTranslator removes the translator from the application.
    qDeleteAll(appTranslators());
    QVERIFY(appTranslators().isEmpty());
}

void tst_applanguage::cleanupTestCase()
{
    m_t0.reset();
    TST_BAKED_VERIFY_UNCHANGED(m_manifest);
}

// T0 alone: Swedish in own contexts, plus its platform-shaped messages.
void tst_applanguage::verifyOnlyT0Answers()
{
    QCOMPARE(tr8("SettingsPage", "Language"), QString::fromUtf8("Spr\xc3\xa5k"));
    QCOMPARE(tr8("SearchController", "No connection."), QStringLiteral("Ingen anslutning."));
    QCOMPARE(tr8("SettingsPage", "%n toilet(s)", 1), QStringLiteral("1 toalett"));
    QCOMPARE(qtTrId("sailtoilet-fixture-platform-id"), QStringLiteral("Plattformstext"));
    QCOMPARE(tr8("QQuickTextEdit", "Paste"), QStringLiteral("Klistra in"));
}

void tst_applanguage::codesAreTheTableInDisplayOrder()
{
    QCOMPARE(AppLanguage::codes(),
             QStringList() << QStringLiteral("en") << QStringLiteral("es")
                           << QStringLiteral("ru") << QStringLiteral("sv"));
    QCOMPARE(QString::fromLatin1(AppLanguage::kSystem), QStringLiteral("system"));
    QVERIFY(!AppLanguage::codes().contains(QLatin1String(AppLanguage::kSystem)));
}

void tst_applanguage::fromStoredRejectsHostileValues_data()
{
    QTest::addColumn<QVariant>("stored");
    QTest::newRow("absent (invalid)") << QVariant();
    QTest::newRow("path ../x") << QVariant(QStringLiteral("../x"));
    QTest::newRow("empty") << QVariant(QString(QLatin1String("")));
    QTest::newRow("null string") << QVariant(QString());
    QTest::newRow("wrong case EN") << QVariant(QStringLiteral("EN"));
    QTest::newRow("trailing newline sv\\n") << QVariant(QStringLiteral("sv\n"));
    QTest::newRow("leading space") << QVariant(QStringLiteral(" ru"));
    QTest::newRow("qm base name") << QVariant(QStringLiteral("harbour-sailtoilet-es"));
    QTest::newRow("locale form sv_SE") << QVariant(QStringLiteral("sv_SE"));
    QTest::newRow("QStringList (INI comma)")
        << QVariant(QStringList() << QStringLiteral("en") << QStringLiteral("es"));
    QTest::newRow("single-element QStringList") << QVariant(QStringList() << QStringLiteral("en"));
    QTest::newRow("int") << QVariant(1);
    QTest::newRow("QByteArray en") << QVariant(QByteArray("en"));
    QTest::newRow("4 KiB string") << QVariant(QString(4096, QLatin1Char('e')));
    QTest::newRow("4 KiB starting with a code")
        << QVariant(QStringLiteral("en") + QString(4094, QLatin1Char(' ')));
    QTest::newRow("system") << QVariant(QStringLiteral("system"));
}

void tst_applanguage::fromStoredRejectsHostileValues()
{
    QFETCH(QVariant, stored);
    QCOMPARE(AppLanguage::fromStored(stored), QStringLiteral("system"));
}

void tst_applanguage::fromStoredAcceptsEachTableCode()
{
    const QStringList codes = AppLanguage::codes();
    QCOMPARE(codes.size(), 4);
    for (const QString &code : codes)
        QCOMPARE(AppLanguage::fromStored(QVariant(code)), code);
}

void tst_applanguage::isChoiceIsExact_data()
{
    QTest::addColumn<QString>("value");
    QTest::addColumn<bool>("accepted");
    QTest::newRow("system") << QStringLiteral("system") << true;
    QTest::newRow("en") << QStringLiteral("en") << true;
    QTest::newRow("es") << QStringLiteral("es") << true;
    QTest::newRow("ru") << QStringLiteral("ru") << true;
    QTest::newRow("sv") << QStringLiteral("sv") << true;
    QTest::newRow("null") << QString() << false;
    QTest::newRow("empty") << QString(QLatin1String("")) << false;
    QTest::newRow("SYSTEM") << QStringLiteral("SYSTEM") << false;
    QTest::newRow("Sv") << QStringLiteral("Sv") << false;
    QTest::newRow("sv ") << QStringLiteral("sv ") << false;
    QTest::newRow("de") << QStringLiteral("de") << false;
    QTest::newRow("../x") << QStringLiteral("../x") << false;
    QTest::newRow("harbour-sailtoilet") << QStringLiteral("harbour-sailtoilet") << false;
}

void tst_applanguage::isChoiceIsExact()
{
    QFETCH(QString, value);
    QFETCH(bool, accepted);
    QCOMPARE(AppLanguage::isChoice(value), accepted);
}

void tst_applanguage::qmBaseNameIsAFixedLiteral()
{
    QCOMPARE(QString::fromLatin1(AppLanguage::qmBaseName(QStringLiteral("en"))),
             QStringLiteral("harbour-sailtoilet"));
    QCOMPARE(QString::fromLatin1(AppLanguage::qmBaseName(QStringLiteral("es"))),
             QStringLiteral("harbour-sailtoilet-es"));
    QCOMPARE(QString::fromLatin1(AppLanguage::qmBaseName(QStringLiteral("ru"))),
             QStringLiteral("harbour-sailtoilet-ru"));
    QCOMPARE(QString::fromLatin1(AppLanguage::qmBaseName(QStringLiteral("sv"))),
             QStringLiteral("harbour-sailtoilet-sv"));

    QVERIFY(AppLanguage::qmBaseName(QStringLiteral("system")) == Q_NULLPTR);
    QVERIFY(AppLanguage::qmBaseName(QString()) == Q_NULLPTR);
    QVERIFY(AppLanguage::qmBaseName(QStringLiteral("../x")) == Q_NULLPTR);
    QVERIFY(AppLanguage::qmBaseName(QStringLiteral("EN")) == Q_NULLPTR);
    QVERIFY(AppLanguage::qmBaseName(QStringLiteral("de")) == Q_NULLPTR);

    // Same pointer on every call: a literal, not a buffer built from the code.
    for (const QString &code : AppLanguage::codes()) {
        const char *base = AppLanguage::qmBaseName(code);
        QVERIFY(base != Q_NULLPTR);
        QVERIFY(base == AppLanguage::qmBaseName(QString(code)));
        QVERIFY2(!std::strchr(base, '/') && !std::strchr(base, '\\') && !std::strchr(base, '.'),
                 base);
    }
}

void tst_applanguage::endonymsAreExactAndInert()
{
    // MIT-QML-21(a).
    QCOMPARE(AppLanguage::endonym(QStringLiteral("en")), QStringLiteral("English"));
    QCOMPARE(AppLanguage::endonym(QStringLiteral("es")), QString::fromUtf8("Espa\xc3\xb1ol"));
    QCOMPARE(AppLanguage::endonym(QStringLiteral("ru")),
             QString::fromUtf8("\xd0\xa0\xd1\x83\xd1\x81\xd1\x81\xd0\xba\xd0\xb8\xd0\xb9"));
    QCOMPARE(AppLanguage::endonym(QStringLiteral("sv")), QStringLiteral("Svenska"));

    const QRegularExpression forbidden(QStringLiteral("[<>&%/0-9]"));
    for (const QString &code : AppLanguage::codes()) {
        const QString name = AppLanguage::endonym(code);
        QVERIFY2(!name.isEmpty(), qPrintable(code));
        QVERIFY2(name.size() <= 16, qPrintable(code));
        QVERIFY2(!name.contains(forbidden), qPrintable(code));
        for (const QChar c : name)
            QVERIFY2(!c.isDigit() && c.isPrint(), qPrintable(code));
    }

    QVERIFY(AppLanguage::endonym(QStringLiteral("system")).isEmpty());
    QVERIFY(AppLanguage::endonym(QStringLiteral("de")).isEmpty());
    QVERIFY(AppLanguage::endonym(QString()).isEmpty());
}

void tst_applanguage::ownContextsMatchTheEnglishCatalogue()
{
    const QString path = QString::fromLatin1(SAILTOILET_SRC_ROOT)
                         + QLatin1String("/translations/harbour-sailtoilet.ts");
    TST_BAKED_RECORD(m_manifest, path);
    QString err;
    const QStringList fileContexts = tsContexts(path, &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));

    const QStringList own = AppLanguage::ownContexts();
    QSet<QString> ownSet, fileSet;
    for (const QString &c : own)
        ownSet.insert(c);
    for (const QString &c : fileContexts)
        fileSet.insert(c);
    QCOMPARE(own.size(), 13);
    QCOMPARE(ownSet.size(), own.size());
    QCOMPARE(fileContexts.size(), fileSet.size());
    QCOMPARE(ownSet, fileSet);
}

void tst_applanguage::fallbackAnswersOnlyOwnContexts()
{
    AppLanguage::OwnContextFallback fallback;
    QVERIFY(!fallback.isEmpty());

    for (const QString &ctx : AppLanguage::ownContexts()) {
        const QByteArray c = ctx.toLatin1();
        QCOMPARE(fallback.translate(c.constData(), "Language"), QStringLiteral("Language"));
    }
    QCOMPARE(fallback.translate("SettingsPage", "%n toilet(s)", Q_NULLPTR, 2),
             QStringLiteral("%n toilet(s)"));
    QCOMPARE(fallback.translate("SettingsPage", "Spr\xc3\xa5k"), QString::fromUtf8("Spr\xc3\xa5k"));

    QVERIFY(fallback.translate(Q_NULLPTR, "sailtoilet-fixture-platform-id").isNull());
    QVERIFY(fallback.translate("", "Language").isNull());
    QVERIFY(fallback.translate("QQuickTextEdit", "Paste").isNull());
    QVERIFY(fallback.translate("settingspage", "Language").isNull());
    QVERIFY(fallback.translate("SettingsPage ", "Language").isNull());
    QVERIFY(fallback.translate("SettingsPageX", "Language").isNull());

    // And installable: installTranslator() rejects an isEmpty() translator.
    QVERIFY(QCoreApplication::installTranslator(&fallback));
    QVERIFY(QCoreApplication::removeTranslator(&fallback));
}

void tst_applanguage::emptyDelimitersDisableFuzzyLoad()
{
    // Default (null) delimiters "_." truncate a missing name to a shorter one
    // that exists. install() passes "" so it never does (MIT-STO-08(b)).
    QTranslator fuzzy;
    QVERIFY(fuzzy.load(QStringLiteral("harbour-sailtoilet_xx"), qmDir(), QString(),
                       QStringLiteral(".qm")));
    QTranslator exact;
    QVERIFY(!exact.load(QStringLiteral("harbour-sailtoilet_xx"), qmDir(), QStringLiteral(""),
                        QStringLiteral(".qm")));
    QVERIFY(exact.load(QStringLiteral("harbour-sailtoilet"), qmDir(), QStringLiteral(""),
                       QStringLiteral(".qm")));
}

void tst_applanguage::installNonChoiceInstallsNothing_data()
{
    QTest::addColumn<QString>("code");
    QTest::newRow("system") << QStringLiteral("system");
    QTest::newRow("../x") << QStringLiteral("../x");
    QTest::newRow("EN") << QStringLiteral("EN");
    QTest::newRow("empty") << QString(QLatin1String(""));
    QTest::newRow("harbour-sailtoilet-sv") << QStringLiteral("harbour-sailtoilet-sv");
}

void tst_applanguage::installNonChoiceInstallsNothing()
{
    QFETCH(QString, code);
    TestLog::LogCapture capture;
    QVERIFY(!AppLanguage::install(QCoreApplication::instance(), code, qmDir()));
    QVERIFY(appTranslators().isEmpty());
    verifyOnlyT0Answers();
    // Silent: the normal "system" case says nothing.
    QVERIFY2(capture.messages().isEmpty(), qPrintable(capture.messages().join(QLatin1String(" | "))));
}

void tst_applanguage::installEnglishOverT0()
{
    TestLog::LogCapture capture;
    QVERIFY(AppLanguage::install(QCoreApplication::instance(), QStringLiteral("en"), qmDir()));
    QCOMPARE(appTranslators().size(), 2);   // fallback + English, no chosen

    // A QML context and a C++ context: English, not T0's Swedish.
    QCOMPARE(tr8("SettingsPage", "Language"), QStringLiteral("Language"));
    QCOMPARE(tr8("SearchController", "No connection."), QStringLiteral("No connection."));
    // Plurals from the English catalogue: no literal "(s)".
    QCOMPARE(tr8("SettingsPage", "%n toilet(s)", 1), QStringLiteral("1 toilet"));
    QCOMPARE(tr8("SettingsPage", "%n toilet(s)", 2), QStringLiteral("2 toilets"));
    QVERIFY(!tr8("SettingsPage", "%n toilet(s)", 1).contains(QLatin1String("(s)")));
    // Platform lookups still reach T0.
    QCOMPARE(qtTrId("sailtoilet-fixture-platform-id"), QStringLiteral("Plattformstext"));
    QCOMPARE(QCoreApplication::translate(Q_NULLPTR, "sailtoilet-fixture-platform-id"),
             QStringLiteral("Plattformstext"));
    QCOMPARE(tr8("QQuickTextEdit", "Paste"), QStringLiteral("Klistra in"));

    QVERIFY2(capture.messages().isEmpty(), qPrintable(capture.messages().join(QLatin1String(" | "))));

    // Removing the stack hands everything back to T0.
    cleanup();
    verifyOnlyT0Answers();
}

void tst_applanguage::installRussianPluralForms()
{
    QVERIFY(AppLanguage::install(QCoreApplication::instance(), QStringLiteral("ru"), qmDir()));
    QCOMPARE(appTranslators().size(), 3);
    QCOMPARE(tr8("SettingsPage", "%n toilet(s)", 1), QString::fromUtf8("1 \xd1\x82\xd1\x83\xd0\xb0\xd0\xbb\xd0\xb5\xd1\x82"));
    QCOMPARE(tr8("SettingsPage", "%n toilet(s)", 2),
             QString::fromUtf8("2 \xd1\x82\xd1\x83\xd0\xb0\xd0\xbb\xd0\xb5\xd1\x82\xd0\xb0"));
    QCOMPARE(tr8("SettingsPage", "%n toilet(s)", 5),
             QString::fromUtf8("5 \xd1\x82\xd1\x83\xd0\xb0\xd0\xbb\xd0\xb5\xd1\x82\xd0\xbe\xd0\xb2"));
    QCOMPARE(tr8("SettingsPage", "Language"), QString::fromUtf8("\xd0\xaf\xd0\xb7\xd1\x8b\xd0\xba"));
    QCOMPARE(qtTrId("sailtoilet-fixture-platform-id"), QStringLiteral("Plattformstext"));
}

void tst_applanguage::installSpanishUnfinishedShowsEnglish()
{
    QVERIFY(AppLanguage::install(QCoreApplication::instance(), QStringLiteral("es"), qmDir()));
    QCOMPARE(appTranslators().size(), 3);
    QCOMPARE(tr8("SettingsPage", "Language"), QStringLiteral("Idioma"));
    QCOMPARE(tr8("SettingsPage", "%n toilet(s)", 1), QStringLiteral("1 aseo"));
    // Unfinished in the -es fixture: English, not T0's "Ingen anslutning.".
    QCOMPARE(tr8("SearchController", "No connection."), QStringLiteral("No connection."));
    QCOMPARE(qtTrId("sailtoilet-fixture-platform-id"), QStringLiteral("Plattformstext"));
}

void tst_applanguage::installSwedishOverT0()
{
    QVERIFY(AppLanguage::install(QCoreApplication::instance(), QStringLiteral("sv"), qmDir()));
    QCOMPARE(appTranslators().size(), 3);
    QCOMPARE(tr8("SettingsPage", "Language"), QString::fromUtf8("Spr\xc3\xa5k"));
    QCOMPARE(tr8("SettingsPage", "%n toilet(s)", 2), QStringLiteral("2 toaletter"));
    QCOMPARE(tr8("QQuickTextEdit", "Paste"), QStringLiteral("Klistra in"));
}

void tst_applanguage::missingCatalogueInstallsNothing_data()
{
    QTest::addColumn<QString>("code");
    QTest::addColumn<QString>("removed");
    QTest::newRow("en, English missing") << QStringLiteral("en") << QStringLiteral("harbour-sailtoilet.qm");
    QTest::newRow("es, English missing") << QStringLiteral("es") << QStringLiteral("harbour-sailtoilet.qm");
    QTest::newRow("es, -es missing") << QStringLiteral("es") << QStringLiteral("harbour-sailtoilet-es.qm");
    QTest::newRow("ru, -ru missing") << QStringLiteral("ru") << QStringLiteral("harbour-sailtoilet-ru.qm");
    QTest::newRow("sv, -sv missing") << QStringLiteral("sv") << QStringLiteral("harbour-sailtoilet-sv.qm");
    QTest::newRow("sv, directory missing") << QStringLiteral("sv") << QString();
}

void tst_applanguage::missingCatalogueInstallsNothing()
{
    QFETCH(QString, code);
    QFETCH(QString, removed);

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QString dir = tmp.path();
    if (removed.isEmpty()) {
        dir += QLatin1String("/does-not-exist");
    } else {
        QVERIFY(copyCatalogues(dir));
        // Control: the full copy installs.
        QVERIFY(AppLanguage::install(QCoreApplication::instance(), code, dir));
        cleanup();
        QVERIFY(QFile::remove(dir + QLatin1Char('/') + removed));
    }

    TestLog::LogCapture capture;
    capture.allow(kAppCategory, kFaultLine, "the one MIT-STO-08(c) fault line");
    QVERIFY(!AppLanguage::install(QCoreApplication::instance(), code, dir));
    QVERIFY(appTranslators().isEmpty());
    verifyOnlyT0Answers();   // AC-21.9: T0 alone serves
    QCOMPARE(capture.countContaining(QLatin1String(kFaultLine)), 1);
    QCOMPARE(capture.categoryPrefix("sailtoilet").size(), 1);
    TST_VERIFY_NO_UNEXPECTED_LOG(capture);
}

void tst_applanguage::rejectedInstallInstallsNothing()
{
#ifndef QT_NO_DEBUG
    QSKIP("install() Q_ASSERTs each installTranslator() result, so this path aborts in a "
          "debug build; it runs in the release build run-all.sh makes");
#endif
    // A catalogue that loads but is empty: installTranslator() returns false
    // for it, after the fallback and English were installed.
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QVERIFY(copyCatalogues(tmp.path()));
    const QString es = tmp.path() + QLatin1String("/harbour-sailtoilet-es.qm");
    QVERIFY(QFile::remove(es));
    QVERIFY(QFile::copy(tmp.path() + QLatin1String("/empty.qm"), es));
    {
        QTranslator probe;
        QVERIFY(probe.load(QStringLiteral("harbour-sailtoilet-es"), tmp.path(),
                           QStringLiteral(""), QStringLiteral(".qm")));
        QVERIFY(probe.isEmpty());
    }

    TestLog::LogCapture capture;
    capture.allow(kAppCategory, kFaultLine, "the one MIT-STO-08(c) fault line");
    QVERIFY(!AppLanguage::install(QCoreApplication::instance(), QStringLiteral("es"), tmp.path()));
    QVERIFY(appTranslators().isEmpty());
    verifyOnlyT0Answers();
    QCOMPARE(capture.countContaining(QLatin1String(kFaultLine)), 1);
    QCOMPARE(capture.categoryPrefix("sailtoilet").size(), 1);
    TST_VERIFY_NO_UNEXPECTED_LOG(capture);
}

QTEST_GUILESS_MAIN(tst_applanguage)
#include "tst_applanguage.moc"
