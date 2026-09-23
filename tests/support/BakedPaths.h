// Guards for suites that read their subject (QML or C++ source) from disk at
// a path baked in at qmake time (SAILTOILET_QML_DIR, SAILTOILET_SRC_DIR,
// SAILTOILET_SRC_ROOT).
//
// A stale binary built against another checkout would otherwise test files
// nobody is looking at and still report a pass. Two halves:
//   - tests/support/baked-paths.pri makes objects depend on the .pro, so a
//     changed -D forces a rebuild.
//   - This header checks at runtime that each baked path resolves into the
//     tree the running binary sits in (<tree>/tests/<suite>/<binary>), and
//     fails initTestCase() otherwise, which fails the whole suite.
//
// A shadow build is indistinguishable from a stale binary here, so it fails
// on purpose; there is no escape hatch. Build in-source.
//
// Manifest records the size and SHA-1 of every subject file read, and
// verifyUnchanged() re-checks them at the end of the run to catch a tree that
// changed mid-run.
#ifndef TESTS_SUPPORT_BAKEDPATHS_H
#define TESTS_SUPPORT_BAKEDPATHS_H

#include <QByteArray>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QtGlobal>

namespace BakedPaths {

// The project tree the running binary lives in, derived at runtime and from
// nothing that was compiled in. Returns "" and sets `err` on any failure.
inline QString treeFromRunningBinary(QString *err)
{
    if (!QCoreApplication::instance()) {
        *err = QStringLiteral("BakedPaths: no QCoreApplication exists yet, so "
                              "applicationDirPath() cannot be trusted. Call this from "
                              "initTestCase(), not from a static initialiser.");
        return QString();
    }
    const QString appDir = QDir(QCoreApplication::applicationDirPath()).canonicalPath();
    if (appDir.isEmpty()) {
        *err = QStringLiteral("BakedPaths: applicationDirPath() (%1) does not canonicalise "
                              "to an existing directory")
                   .arg(QCoreApplication::applicationDirPath());
        return QString();
    }
    // <tree>/tests/<suite>/<binary>  — the `tests` component by name.
    const QDir suiteDir(appDir);
    QDir parent(appDir);
    if (!parent.cdUp()) {
        *err = QStringLiteral("BakedPaths: cannot ascend from the suite directory %1").arg(appDir);
        return QString();
    }
    if (parent.dirName() != QStringLiteral("tests")) {
        *err = QStringLiteral("BakedPaths: the running binary is at %1, whose parent directory is "
                              "\"%2\" and not \"tests\". This guard's whole relation is "
                              "<tree>/tests/<suite>/<binary>; if the layout has changed, change "
                              "this function deliberately -- do not delete the check, because a "
                              "suite that cannot locate its own tree cannot say which files its "
                              "result is about.")
                   .arg(suiteDir.absolutePath(), parent.dirName());
        return QString();
    }
    if (!parent.cdUp()) {
        *err = QStringLiteral("BakedPaths: cannot ascend from %1 to the project root")
                   .arg(parent.absolutePath());
        return QString();
    }
    return parent.canonicalPath();
}

// Verifies that a compile-time directory macro resolves into the tree the
// running binary lives in. `relative` is the macro's intended location under
// the project root ("qml", "src", or "" for the root itself).
// Returns "" on success, else the reason, already written for a reader who
// has just been handed a green run they should not trust.
inline QString verifyDir(const QString &baked, const char *macroName, const QString &relative)
{
    QString err;
    const QString tree = treeFromRunningBinary(&err);
    if (!err.isEmpty()) {
        return err;
    }
    const QString wantPath = relative.isEmpty() ? tree : (tree + QLatin1Char('/') + relative);
    const QString want = QDir(wantPath).canonicalPath();
    if (want.isEmpty()) {
        return QStringLiteral("BakedPaths: %1 should name %2, but that directory does not exist "
                              "in the tree the running binary lives in (%3)")
            .arg(QString::fromLatin1(macroName), wantPath, tree);
    }
    const QString got = QDir(baked).canonicalPath();
    if (got.isEmpty()) {
        return QStringLiteral("BakedPaths: %1 was compiled in as \"%2\", which does not exist or "
                              "is not a directory. This suite reads its subject from disk at that "
                              "path; it has nothing to read and MUST NOT report a pass.")
            .arg(QString::fromLatin1(macroName), baked);
    }
    if (got != want) {
        // Kept short: QtTest truncates long QVERIFY2 messages.
        return QStringLiteral("BakedPaths: HARNESS ARTEFACT -- THIS RESULT IS ABOUT FILES YOU ARE "
                              "NOT LOOKING AT.\n"
                              "      %1 compiled in as : %2\n"
                              "      canonicalises to  : %3\n"
                              "      binary's own tree : %4\n"
                              "      should have been  : %5\n"
                              "      Drop this suite's objects/Makefile/moc and rebuild before "
                              "believing any number it prints. See tests/support/BakedPaths.h.")
            .arg(QString::fromLatin1(macroName), baked, got, tree, want);
    }
    return QString();
}

// The subject manifest: what the suite actually read, by content.
class Manifest
{
public:
    // Returns "" on success, else the reason. Records size and SHA-1.
    QString record(const QString &path)
    {
        QString digest;
        const QString err = digestOf(path, &digest);
        if (!err.isEmpty()) {
            return err;
        }
        m_seen.insert(QFileInfo(path).canonicalFilePath(), digest);
        return QString();
    }

    // Re-reads every recorded file and reports each that changed. "" on
    // success. Call from cleanupTestCase().
    QString verifyUnchanged() const
    {
        // An empty manifest means nothing was verified, so it is a failure too.
        if (m_seen.isEmpty()) {
            return QStringLiteral("BakedPaths: the subject manifest is EMPTY. Nothing was "
                                  "recorded, so this check has verified nothing -- almost "
                                  "certainly because initTestCase() failed before reading any "
                                  "subject. Read the FIRST failure in this suite, not this one.");
        }
        QStringList moved;
        for (QMap<QString, QString>::const_iterator it = m_seen.constBegin();
             it != m_seen.constEnd(); ++it) {
            QString now;
            const QString err = digestOf(it.key(), &now);
            if (!err.isEmpty()) {
                moved.append(QStringLiteral("  %1 -- %2").arg(it.key(), err));
            } else if (now != it.value()) {
                moved.append(QStringLiteral("  %1\n      was %2\n      now %3")
                                 .arg(it.key(), it.value(), now));
            }
        }
        if (moved.isEmpty()) {
            return QString();
        }
        return QStringLiteral("BakedPaths: A SUBJECT FILE CHANGED WHILE THIS SUITE WAS RUNNING, "
                              "so the results above are about a tree that no longer exists:\n%1\n"
                              "      The most likely cause is two builds or two "
                              "tools/run-host-tests.sh runs at once -- which is the other half of "
                              "the process slip that produced cycle 7 stage 5's false PASS. Run "
                              "them serially and re-run this suite.")
            .arg(moved.join(QStringLiteral("\n")));
    }

    QStringList lines() const
    {
        QStringList out;
        for (QMap<QString, QString>::const_iterator it = m_seen.constBegin();
             it != m_seen.constEnd(); ++it) {
            out.append(QStringLiteral("  %1  sha1 %2").arg(it.key(), it.value()));
        }
        return out;
    }

    int size() const { return m_seen.size(); }

private:
    static QString digestOf(const QString &path, QString *out)
    {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            return QStringLiteral("cannot re-read %1: %2").arg(path, f.errorString());
        }
        const QByteArray bytes = f.readAll();
        f.close();
        *out = QStringLiteral("%1 (%2 bytes)")
                   .arg(QString::fromLatin1(
                            QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex()),
                        QString::number(bytes.size()));
        return QString();
    }

    QMap<QString, QString> m_seen;
};

} // namespace BakedPaths

// Fails the current test function (use it in initTestCase(), so the whole
// suite fails) if a baked directory macro does not resolve into the tree the
// running binary lives in. Prints the resolved path on success.
#define TST_VERIFY_BAKED_DIR(macroValue, relative)                                          \
    do {                                                                                    \
        const QString _bpReason =                                                           \
            ::BakedPaths::verifyDir(QString::fromLatin1(macroValue), #macroValue,            \
                                    QStringLiteral(relative));                              \
        QVERIFY2(_bpReason.isEmpty(), qPrintable(_bpReason));                                \
        qDebug("%s", qPrintable(QStringLiteral("baked-path guard: %1 -> %2")                 \
                                    .arg(QStringLiteral(#macroValue),                        \
                                         QDir(QString::fromLatin1(macroValue))               \
                                             .canonicalPath())));                           \
    } while (0)

// Records a subject file in the manifest; a file that cannot be read is a
// failure, never a silently empty subject.
#define TST_BAKED_RECORD(manifest, path)                                                    \
    do {                                                                                    \
        const QString _bpReason = (manifest).record(path);                                  \
        QVERIFY2(_bpReason.isEmpty(), qPrintable(_bpReason));                               \
    } while (0)

// Re-reads every recorded subject file. Call from cleanupTestCase().
#define TST_BAKED_VERIFY_UNCHANGED(manifest)                                                \
    do {                                                                                    \
        const QString _bpReason = (manifest).verifyUnchanged();                             \
        QVERIFY2(_bpReason.isEmpty(), qPrintable(_bpReason));                               \
        qDebug("%s", qPrintable(QStringLiteral("baked-path guard: %1 subject file(s) "       \
                                               "unchanged across the run:\n%2")              \
                                    .arg(QString::number((manifest).size()),                 \
                                         (manifest).lines().join(QStringLiteral("\n")))));   \
    } while (0)

#endif // TESTS_SUPPORT_BAKEDPATHS_H
