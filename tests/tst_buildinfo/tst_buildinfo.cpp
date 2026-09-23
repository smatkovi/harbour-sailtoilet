// BuildInfo: the version compiled in is non-empty, has the shape x.y.z,
// equals harbour-sailtoilet.pro and the RPM spec on disk, and the User-Agent
// built from it is exact and carries nothing device-, user- or locale-derived.
//
// BuildInfo.h #errors on an undefined APP_VERSION, but an empty one would
// still compile and ship "harbour-sailtoilet/ (SailfishOS; +...)", hence the
// shape check. The .pro and .spec are read back off disk (via
// SAILTOILET_SRC_ROOT) rather than comparing the compiled value with itself.

#include <QtTest>
#include <QCoreApplication>
#include <QFile>
#include <QLocale>
#include <QRegExp>
#include <QString>
#include <QSysInfo>

#include "app/BuildInfo.h"
#include "net/Endpoints.h"
#include "support/BakedPaths.h"   // guards the baked source path
#include "support/TestWiring.h"

#ifndef SAILTOILET_SRC_ROOT
#  error "SAILTOILET_SRC_ROOT is not defined -- tst_buildinfo.pro must set it"
#endif

namespace {

QString repoRoot()
{
    return QString::fromLatin1(SAILTOILET_SRC_ROOT);
}

// Reads a whole text file, or an empty string. The caller asserts.
QString readAll(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }
    return QString::fromUtf8(f.readAll());
}

// First capture of `re` over the file's lines, or a null QString.
QString firstMatch(const QString &text, const QString &pattern)
{
    QRegExp re(pattern);
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (int i = 0; i < lines.size(); ++i) {
        if (re.indexIn(lines.at(i)) >= 0) {
            return re.cap(1).trimmed();
        }
    }
    return QString();
}

} // namespace

class tst_buildinfo : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        TST_INSTALL_WIRING_MESSAGE_HANDLER();
        // SAILTOILET_SRC_ROOT must be this tree's root.
        TST_VERIFY_BAKED_DIR(SAILTOILET_SRC_ROOT, "");
    }
    void versionHasReleaseShape();
    void versionEqualsTheProOnDisk();
    void versionEqualsTheSpecOnDisk();
    void userAgentIsByteExact();
    void publishToApplicationSetsApplicationVersion();
    void userAgentCarriesNoDeviceUserOrLocaleContent();
};

// An empty or malformed APP_VERSION would blank the version field of every
// request's User-Agent.
void tst_buildinfo::versionHasReleaseShape()
{
    const QString v = BuildInfo::appVersion();
    QVERIFY2(!v.isEmpty(), "APP_VERSION compiled in EMPTY -- a build file's sed derivation is broken");
    QRegExp shape(QLatin1String("^[0-9]+\\.[0-9]+\\.[0-9]+$"));
    QVERIFY2(shape.exactMatch(v),
             qPrintable(QStringLiteral("APP_VERSION is not x.y.z: '%1'").arg(v)));
}

void tst_buildinfo::versionEqualsTheProOnDisk()
{
    const QString path = repoRoot() + QLatin1String("/harbour-sailtoilet.pro");
    const QString text = readAll(path);
    QVERIFY2(!text.isEmpty(), qPrintable(QStringLiteral("cannot read %1").arg(path)));

    const QString onDisk = firstMatch(text, QLatin1String("^VERSION = (.*)$"));
    QVERIFY2(!onDisk.isEmpty(), "no `VERSION = x.y.z` line in harbour-sailtoilet.pro");
    QCOMPARE(BuildInfo::appVersion(), onDisk);
}

void tst_buildinfo::versionEqualsTheSpecOnDisk()
{
    const QString path = repoRoot() + QLatin1String("/rpm/harbour-sailtoilet.spec");
    const QString text = readAll(path);
    QVERIFY2(!text.isEmpty(), qPrintable(QStringLiteral("cannot read %1").arg(path)));

    const QString onDisk = firstMatch(text, QLatin1String("^Version:\\s*(.*)$"));
    QVERIFY2(!onDisk.isEmpty(), "no `Version:` line in rpm/harbour-sailtoilet.spec");
    QCOMPARE(BuildInfo::appVersion(), onDisk);
}

// The User-Agent's exact bytes, with nothing left unsubstituted.
void tst_buildinfo::userAgentIsByteExact()
{
    const QString ua = BuildInfo::userAgent();
    QCOMPARE(ua, QString(QLatin1String("harbour-sailtoilet/%1 (SailfishOS; +%2)"))
                    .arg(BuildInfo::appVersion(), QLatin1String(Endpoints::kProjectUrlName)));

    // No placeholder survived the .arg() chain.
    QVERIFY2(!ua.contains(QLatin1Char('%')),
             qPrintable(QStringLiteral("a %-placeholder survived: '%1'").arg(ua)));

    // Starts with the product token and a non-empty version.
    const QString prefix = QLatin1String("harbour-sailtoilet/");
    QVERIFY(ua.startsWith(prefix));
    const int sp = ua.indexOf(QLatin1Char(' '), prefix.length());
    QVERIFY(sp > prefix.length());
    const QString versionField = ua.mid(prefix.length(), sp - prefix.length());
    QVERIFY2(!versionField.isEmpty(), "the version field of the User-Agent is EMPTY");
    QCOMPARE(versionField, BuildInfo::appVersion());
    QVERIFY(ua.endsWith(QLatin1Char(')')));
}

// The About page shows QCoreApplication::applicationVersion(), which only
// publishToApplication() sets.
void tst_buildinfo::publishToApplicationSetsApplicationVersion()
{
    // The QCoreApplication exists because this suite uses QTEST_GUILESS_MAIN.
    QVERIFY2(QCoreApplication::instance() != 0, "no QCoreApplication -- use QTEST_GUILESS_MAIN");

    // Prove the call does something: the value must differ beforehand.
    QCoreApplication::setApplicationVersion(QString());
    QVERIFY(QCoreApplication::applicationVersion().isEmpty());
    QVERIFY(QCoreApplication::applicationVersion() != BuildInfo::appVersion());

    BuildInfo::publishToApplication();
    QCOMPARE(QCoreApplication::applicationVersion(), BuildInfo::appVersion());
}

// Explicit negatives for the User-Agent: no host name, OS description or
// locale. (QSysInfo is used here only; the security gates forbid it in src/.)
void tst_buildinfo::userAgentCarriesNoDeviceUserOrLocaleContent()
{
    const QString ua = BuildInfo::userAgent();

    const QString host = QSysInfo::machineHostName();
    if (!host.isEmpty() && host != QLatin1String("localhost")) {
        QVERIFY2(!ua.contains(host, Qt::CaseInsensitive), qPrintable(ua));
    }

    const QString pretty = QSysInfo::prettyProductName();
    if (!pretty.isEmpty()) {
        QVERIFY2(!ua.contains(pretty, Qt::CaseInsensitive), qPrintable(ua));
    }
    const QString kernel = QSysInfo::kernelVersion();
    if (!kernel.isEmpty()) {
        QVERIFY2(!ua.contains(kernel), qPrintable(ua));
    }
    const QString arch = QSysInfo::currentCpuArchitecture();
    if (!arch.isEmpty()) {
        QVERIFY2(!ua.contains(arch, Qt::CaseInsensitive), qPrintable(ua));
    }

    // Locale: "de_DE" / "en_GB" and the bare language tag.
    const QString locale = QLocale::system().name();
    if (!locale.isEmpty() && locale != QLatin1String("C")) {
        QVERIFY2(!ua.contains(locale, Qt::CaseInsensitive), qPrintable(ua));
    }

    // And, positively: the whole string is the two constants and the frame.
    const QString frame = QString(QLatin1String("harbour-sailtoilet/%1 (SailfishOS; +%2)"))
                             .arg(BuildInfo::appVersion(), QLatin1String(Endpoints::kProjectUrlName));
    QCOMPARE(ua, frame);
}

QTEST_GUILESS_MAIN(tst_buildinfo)
#include "tst_buildinfo.moc"
