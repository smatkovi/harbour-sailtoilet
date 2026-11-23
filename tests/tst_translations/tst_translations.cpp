// Translations: every translations/*.ts is shipped, and no translation can
// change what a string means to the code that fills it in.
//
// A translation reaches the screen through the same Labels and Silica
// components as the English text, so it is held to the same rules:
//   - every file is harbour-sailtoilet-<lang>.ts (the name libsailfishapp
//     loads) and is in the .pro's TRANSLATIONS (a file missing there is never
//     compiled or installed, and the device silently shows English);
//   - it has exactly the English file's messages, each plural where the
//     English is, with the language's number of plural forms (run lupdate);
//   - a finished translation keeps the source's placeholders (%n in every
//     plural form: in Russian the first form also covers 21, 31, ...), its
//     numbers and its host names, and adds no markup, entity or URL;
//   - an error text that is clean in English stays clean: no digit, '/',
//     ':', '@', '%', host name, "overpass" or "verdict" (MIT-INP-05, as
//     tst_searchcontroller::everyErrorTextIsAuditedNotEyeballed applies it
//     to the English text).
// Unfinished messages are allowed: sailfishapp_i18n runs lrelease
// -nounfinished, so they show English. The test prints how many there are.
// The English file's plural messages must be finished with both forms, or the
// device shows a literal "(s)", and every finished English message is held to
// the same content rules as a finished translation (MIT-QML-21(b)): the
// English catalogue is installed above the system translator, so its text is
// what an English or a partly translated choice shows.
//
// The in-app language table (src/app/AppLanguage, FR-54/ADR-066) is tied to
// the shipped files in both directions (AC-21.12): one file per table code
// and one code per file, with the table's .qm base names naming those files,
// and AppLanguage::ownContexts() is exactly the English file's contexts
// (MIT-QML-21(d)).

#include <QtTest>
#include <QDir>
#include <QFile>
#include <QMap>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QXmlStreamReader>

#include "AppLanguage.h"

#include "support/BakedPaths.h"   // guards the baked source path
#include "support/TestWiring.h"

#ifndef SAILTOILET_SRC_ROOT
#  error "SAILTOILET_SRC_ROOT is not defined -- tst_translations.pro must set it"
#endif

namespace {

const char kSourceFile[] = "harbour-sailtoilet.ts";

struct Message {
    QStringList forms;      // one per <translation> text or <numerusform>
    QString type;           // "" when finished
    bool numerus = false;
};

struct TsFile {
    QString language;
    QStringList contexts;              // every <context><name>, in file order
    QMap<QString, Message> messages;   // key: context \x1f source \x1f comment
    QString error;
};

QString repoRoot()
{
    return QString::fromLatin1(SAILTOILET_SRC_ROOT);
}

QString keyText(const QString &key)
{
    QStringList parts = key.split(QChar(0x1f));
    return parts.value(0) + QLatin1String(" | ") + parts.value(1).left(60);
}

TsFile parseTs(const QString &path)
{
    TsFile ts;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        ts.error = QStringLiteral("cannot read %1").arg(path);
        return ts;
    }
    QXmlStreamReader xml(&f);
    QString context, source, comment;
    Message msg;
    bool inMessage = false;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            const QStringRef name = xml.name();
            if (name == QLatin1String("TS")) {
                ts.language = xml.attributes().value(QLatin1String("language")).toString();
            } else if (name == QLatin1String("name") && !inMessage) {
                context = xml.readElementText();
                ts.contexts << context;
            } else if (name == QLatin1String("message")) {
                inMessage = true;
                source.clear();
                comment.clear();
                msg = Message();
                msg.numerus = xml.attributes().value(QLatin1String("numerus")) == QLatin1String("yes");
            } else if (name == QLatin1String("source")) {
                source = xml.readElementText();
            } else if (name == QLatin1String("comment")) {
                comment = xml.readElementText();
            } else if (name == QLatin1String("translation")) {
                msg.type = xml.attributes().value(QLatin1String("type")).toString();
                if (!msg.numerus)
                    msg.forms << xml.readElementText();
            } else if (name == QLatin1String("numerusform")) {
                msg.forms << xml.readElementText();
            }
        } else if (xml.isEndElement() && xml.name() == QLatin1String("message")) {
            inMessage = false;
            const QString key = context + QChar(0x1f) + source + QChar(0x1f) + comment;
            if (ts.messages.contains(key))
                ts.error = QStringLiteral("duplicate message %1").arg(keyText(key));
            ts.messages.insert(key, msg);
        }
    }
    if (xml.hasError())
        ts.error = QStringLiteral("%1: XML error at line %2: %3")
                       .arg(path).arg(xml.lineNumber()).arg(xml.errorString());
    return ts;
}

// Plural forms Qt uses for each shipped language. A new language must be
// added here deliberately, so its form count is checked, not assumed.
int numerusFormsFor(const QString &language)
{
    const QString lang = language.section(QLatin1Char('_'), 0, 0);
    if (lang == QLatin1String("en") || lang == QLatin1String("sv")
            || lang == QLatin1String("es"))
        return 2;
    if (lang == QLatin1String("ru"))
        return 3;
    return -1;
}

QStringList sortedMatches(const QRegularExpression &re, const QString &s)
{
    QStringList out;
    QRegularExpressionMatchIterator it = re.globalMatch(s);
    while (it.hasNext())
        out << it.next().captured(0);
    out.sort();
    return out;
}

const QRegularExpression &placeholderRe()
{
    static const QRegularExpression re(QStringLiteral("%(\\d|n)"));
    return re;
}

// Host names and site paths, as the About page shows them: overpass-api.de,
// openstreetmap.org/copyright, gitea.com/Linuxman/harbour-sailtoilet.
const QRegularExpression &hostRe()
{
    static const QRegularExpression re(
        QStringLiteral("(?:[A-Za-z0-9-]+\\.)+[A-Za-z]{2,}(?:/[A-Za-z0-9_/-]+)?"));
    return re;
}

// Digit runs once placeholders are removed: "up to 7 days", "24/7", "1 km".
QStringList numbersOf(const QString &s)
{
    static const QRegularExpression digits(QStringLiteral("\\d+"));
    QString stripped = s;
    stripped.remove(placeholderRe());
    return sortedMatches(digits, stripped);
}

bool isCleanErrorText(const QString &s)
{
    static const QRegularExpression clean(QStringLiteral("^[^0-9/:@%]*$"));
    return clean.match(s).hasMatch() && !hostRe().match(s).hasMatch()
        && !s.contains(QLatin1String("overpass"), Qt::CaseInsensitive)
        && !s.contains(QLatin1String("verdict"), Qt::CaseInsensitive);
}

// Returns "" or the first reason a finished form changes what the source
// means to the code or to the rendering.
QString contentProblem(const QString &context, const QString &source,
                       const QString &form, bool numerus)
{
    if (form.trimmed().isEmpty())
        return QStringLiteral("empty translation");

    // In a plural message %n must be in every form; elsewhere %n is compared
    // like any other placeholder.
    QStringList want = sortedMatches(placeholderRe(), source);
    QStringList have = sortedMatches(placeholderRe(), form);
    if (numerus) {
        if (!form.contains(QLatin1String("%n")))
            return QStringLiteral("plural form without %n");
        want.removeAll(QStringLiteral("%n"));
        have.removeAll(QStringLiteral("%n"));
    }
    if (have != want)
        return QStringLiteral("placeholders [%1] differ from the source's [%2]")
            .arg(have.join(QLatin1Char(' ')), want.join(QLatin1Char(' ')));

    const char *const markup[] = { "<", ">", "&", "://" };
    for (const char *m : markup) {
        const QString token = QString::fromLatin1(m);
        if (form.contains(token) && !source.contains(token))
            return QStringLiteral("adds \"%1\", which the source does not have").arg(token);
    }
    if (sortedMatches(hostRe(), form) != sortedMatches(hostRe(), source))
        return QStringLiteral("host names [%1] differ from the source's [%2]")
            .arg(sortedMatches(hostRe(), form).join(QLatin1Char(' ')),
                 sortedMatches(hostRe(), source).join(QLatin1Char(' ')));
    if (numbersOf(form) != numbersOf(source))
        return QStringLiteral("numbers [%1] differ from the source's [%2]")
            .arg(numbersOf(form).join(QLatin1Char(' ')), numbersOf(source).join(QLatin1Char(' ')));
    if (context == QLatin1String("SearchController") && isCleanErrorText(source)
            && !isCleanErrorText(form))
        return QStringLiteral("error text must match ^[^0-9/:@%]*$ with no host name, "
                              "\"overpass\" or \"verdict\" (MIT-INP-05)");
    return QString();
}

// The items of `a` that are not in `b`, sorted. QSet::fromList / toSet are
// avoided: deprecated on newer host Qt 5, which --werror would reject.
QStringList missingFrom(const QStringList &a, const QStringList &b)
{
    QStringList out;
    for (const QString &x : a) {
        if (!b.contains(x) && !out.contains(x))
            out << x;
    }
    out.sort();
    return out;
}

// "" when `want` and `have` hold the same items, else both directions named.
QString setDifference(const QString &wantName, const QStringList &want,
                      const QString &haveName, const QStringList &have)
{
    const QStringList notInHave = missingFrom(want, have);
    const QStringList notInWant = missingFrom(have, want);
    if (notInHave.isEmpty() && notInWant.isEmpty())
        return QString();
    return QStringLiteral("in %1 but not in %2: [%3]; in %2 but not in %1: [%4]")
        .arg(wantName, haveName, notInHave.join(QStringLiteral(", ")),
             notInWant.join(QStringLiteral(", ")));
}

} // namespace

class tst_translations : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void everyFileIsListedInThePro();
    void languageTableMatchesShippedFiles();
    void ownContextsAreTheSourceFileContexts();
    void sourceFileFinishedMessagesPassContentRules();
    void sourceFilePluralsAreFinished();
    void translationsMatchTheSource_data();
    void translationsMatchTheSource();
    void cleanupTestCase();

private:
    QStringList tsFiles() const;
    QStringList proTranslations() const;
    BakedPaths::Manifest m_manifest;
    TsFile m_source;
};

void tst_translations::initTestCase()
{
    TST_INSTALL_WIRING_MESSAGE_HANDLER();
    TST_VERIFY_BAKED_DIR(SAILTOILET_SRC_ROOT, "");
    QVERIFY2(tsFiles().contains(QLatin1String(kSourceFile)),
             "translations/harbour-sailtoilet.ts is missing");
    for (const QString &name : tsFiles())
        TST_BAKED_RECORD(m_manifest, repoRoot() + QLatin1String("/translations/") + name);
    TST_BAKED_RECORD(m_manifest, repoRoot() + QLatin1String("/harbour-sailtoilet.pro"));
    m_source = parseTs(repoRoot() + QLatin1String("/translations/") + QLatin1String(kSourceFile));
    QVERIFY2(m_source.error.isEmpty(), qPrintable(m_source.error));
    QVERIFY2(m_source.messages.size() > 100,
             qPrintable(QStringLiteral("only %1 source messages parsed").arg(m_source.messages.size())));
}

QStringList tst_translations::tsFiles() const
{
    return QDir(repoRoot() + QLatin1String("/translations"))
        .entryList(QStringList() << QStringLiteral("*.ts"), QDir::Files, QDir::Name);
}

// The file names in the .pro's TRANSLATIONS assignment, with its backslash
// continuation lines, sorted. Empty if the .pro cannot be read.
QStringList tst_translations::proTranslations() const
{
    QFile pro(repoRoot() + QLatin1String("/harbour-sailtoilet.pro"));
    if (!pro.open(QIODevice::ReadOnly | QIODevice::Text))
        return QStringList();
    QStringList listed;
    bool inList = false;
    for (const QString &raw : QString::fromUtf8(pro.readAll()).split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.startsWith(QLatin1String("TRANSLATIONS")))
            inList = true;
        if (!inList)
            continue;
        static const QRegularExpression ts(QStringLiteral("translations/([\\w.-]+\\.ts)"));
        QRegularExpressionMatchIterator it = ts.globalMatch(line);
        while (it.hasNext())
            listed << it.next().captured(1);
        if (!line.endsWith(QLatin1Char('\\')))
            inList = false;
    }
    listed.sort();
    return listed;
}

void tst_translations::everyFileIsListedInThePro()
{
    const QStringList listed = proTranslations();
    QVERIFY2(!listed.isEmpty(), "no TRANSLATIONS entries read from harbour-sailtoilet.pro");
    QCOMPARE(listed, tsFiles());
}

// AC-21.12: the language table and the shipped catalogues name each other.
void tst_translations::languageTableMatchesShippedFiles()
{
    const QStringList codes = AppLanguage::codes();
    QVERIFY2(codes.contains(QStringLiteral("en")), "AppLanguage::codes() has no \"en\"");

    // The file each code implies by libsailfishapp's naming, and the file the
    // table's own .qm base-name literal names.
    QStringList implied, byBaseName;
    implied << QLatin1String(kSourceFile);
    for (const QString &c : codes) {
        if (c != QLatin1String("en"))
            implied << QStringLiteral("harbour-sailtoilet-%1.ts").arg(c);
        const char *base = AppLanguage::qmBaseName(c);
        QVERIFY2(base, qPrintable(QStringLiteral("qmBaseName(\"%1\") is null").arg(c)));
        const QString file = QString::fromLatin1(base) + QLatin1String(".ts");
        const QString want = c == QLatin1String("en")
            ? QString::fromLatin1(kSourceFile)
            : QStringLiteral("harbour-sailtoilet-%1.ts").arg(c);
        QVERIFY2(file == want,
                 qPrintable(QStringLiteral("qmBaseName(\"%1\") names %2, not %3")
                                .arg(c, file, want)));
        byBaseName << file;
    }
    QVERIFY2(!AppLanguage::qmBaseName(QLatin1String(AppLanguage::kSystem)),
             "qmBaseName(\"system\") must be null");

    const QStringList listed = proTranslations();
    QVERIFY2(!listed.isEmpty(), "no TRANSLATIONS entries read from harbour-sailtoilet.pro");
    QString diff = setDifference(QStringLiteral("the language table"), implied,
                                 QStringLiteral("the .pro's TRANSLATIONS"), listed);
    QVERIFY2(diff.isEmpty(), qPrintable(diff));
    diff = setDifference(QStringLiteral("the language table"), implied,
                         QStringLiteral("translations/*.ts on disk"), tsFiles());
    QVERIFY2(diff.isEmpty(), qPrintable(diff));
    diff = setDifference(QStringLiteral("the table's qmBaseName() files"), byBaseName,
                         QStringLiteral("the .pro's TRANSLATIONS"), listed);
    QVERIFY2(diff.isEmpty(), qPrintable(diff));
    QCOMPARE(codes.size(), listed.size());   // no duplicate code
}

// MIT-QML-21(d): OwnContextFallback answers exactly the app's own contexts.
void tst_translations::ownContextsAreTheSourceFileContexts()
{
    const QStringList own = AppLanguage::ownContexts();
    QVERIFY2(!m_source.contexts.isEmpty(), "no <context> parsed from the English file");
    const QString diff = setDifference(QStringLiteral("AppLanguage::ownContexts()"), own,
                                       QStringLiteral("translations/harbour-sailtoilet.ts"),
                                       m_source.contexts);
    QVERIFY2(diff.isEmpty(), qPrintable(diff));
    QVERIFY2(missingFrom(own, QStringList()).size() == own.size(),
             "AppLanguage::ownContexts() lists a context twice");
    qDebug("%d own context(s), equal to the English file's", int(own.size()));
}

// MIT-QML-21(b): a finished English message is shown as-is under every
// non-system choice, so it is held to the translation content rules.
void tst_translations::sourceFileFinishedMessagesPassContentRules()
{
    int finished = 0, checkedForms = 0, finishedInFile = 0;
    for (auto it = m_source.messages.constBegin(); it != m_source.messages.constEnd(); ++it) {
        if (it->type.isEmpty())
            ++finishedInFile;
    }
    for (auto it = m_source.messages.constBegin(); it != m_source.messages.constEnd(); ++it) {
        const QString where = keyText(it.key());
        QVERIFY2(it->type.isEmpty() || it->type == QLatin1String("unfinished"),
                 qPrintable(QStringLiteral("%1 is \"%2\" (run lupdate -no-obsolete): %3")
                                .arg(QLatin1String(kSourceFile), it->type, where)));
        if (!it->type.isEmpty())
            continue;
        ++finished;
        const QString context = it.key().section(QChar(0x1f), 0, 0);
        const QString source = it.key().section(QChar(0x1f), 1, 1);
        QVERIFY2(!it->forms.isEmpty(),
                 qPrintable(QStringLiteral("finished message has no form: %1").arg(where)));
        for (const QString &f : it->forms) {
            ++checkedForms;
            const QString problem = contentProblem(context, source, f, it->numerus);
            QVERIFY2(problem.isEmpty(),
                     qPrintable(QStringLiteral("%1: %2: %3 -> \"%4\"")
                                    .arg(QLatin1String(kSourceFile), problem, where, f)));
        }
    }
    QCOMPARE(finished, finishedInFile);
    QVERIFY2(finished > 0,
             "the English file has no finished message, so MIT-QML-21(b) checked nothing");
    qDebug("%s: %d finished message(s), %d form(s) checked against the content rules",
           kSourceFile, finished, checkedForms);
}

void tst_translations::sourceFilePluralsAreFinished()
{
    for (auto it = m_source.messages.constBegin(); it != m_source.messages.constEnd(); ++it) {
        if (!it->numerus)
            continue;
        QVERIFY2(it->type.isEmpty() && it->forms.size() == 2
                     && it->forms.at(0).contains(QLatin1String("%n"))
                     && it->forms.at(1).contains(QLatin1String("%n")),
                 qPrintable(QStringLiteral("English plural not finished with both forms "
                                           "(each with %n): %1").arg(keyText(it.key()))));
    }
}

void tst_translations::translationsMatchTheSource_data()
{
    QTest::addColumn<QString>("file");
    for (const QString &name : tsFiles()) {
        if (name != QLatin1String(kSourceFile))
            QTest::newRow(qPrintable(name)) << name;
    }
}

void tst_translations::translationsMatchTheSource()
{
    QFETCH(QString, file);
    // libsailfishapp loads harbour-sailtoilet-<locale>.qm and nothing else.
    static const QRegularExpression nameRe(
        QStringLiteral("^harbour-sailtoilet-([a-z]{2,3})(?:_[A-Z]{2})?\\.ts$"));
    const QRegularExpressionMatch nm = nameRe.match(file);
    QVERIFY2(nm.hasMatch(), qPrintable(QStringLiteral("%1 is not named harbour-sailtoilet-<lang>.ts, "
                                                      "so the app would never load it").arg(file)));

    const TsFile ts = parseTs(repoRoot() + QLatin1String("/translations/") + file);
    QVERIFY2(ts.error.isEmpty(), qPrintable(ts.error));
    QCOMPARE(ts.language.section(QLatin1Char('_'), 0, 0), nm.captured(1));
    const int forms = numerusFormsFor(ts.language);
    QVERIFY2(forms > 0, qPrintable(QStringLiteral("no plural-form count for language \"%1\"; "
                                                  "add it to numerusFormsFor()").arg(ts.language)));

    for (const QString &k : m_source.messages.keys()) {
        if (!ts.messages.contains(k))
            QFAIL(qPrintable(QStringLiteral("missing (run lupdate): %1").arg(keyText(k))));
    }
    for (const QString &k : ts.messages.keys()) {
        if (!m_source.messages.contains(k))
            QFAIL(qPrintable(QStringLiteral("not in the source (run lupdate -no-obsolete): %1").arg(keyText(k))));
    }

    int unfinished = 0;
    for (auto it = ts.messages.constBegin(); it != ts.messages.constEnd(); ++it) {
        const QString where = keyText(it.key());
        const QString context = it.key().section(QChar(0x1f), 0, 0);
        const QString source = it.key().section(QChar(0x1f), 1, 1);
        const bool numerus = m_source.messages.value(it.key()).numerus;

        QVERIFY2(it->numerus == numerus,
                 qPrintable(QStringLiteral("%1: plural flag differs from the source: %2").arg(file, where)));
        const int wantForms = numerus ? forms : 1;
        QVERIFY2(it->forms.size() == wantForms,
                 qPrintable(QStringLiteral("%1 has %2 translation form(s), %3 expected: %4")
                                .arg(file).arg(it->forms.size()).arg(wantForms).arg(where)));
        if (it->type == QLatin1String("unfinished")) {
            ++unfinished;      // shipped as English by lrelease -nounfinished
            continue;
        }
        QVERIFY2(it->type.isEmpty(),
                 qPrintable(QStringLiteral("%1 is \"%2\" (run lupdate -no-obsolete): %3")
                                .arg(file, it->type, where)));
        for (const QString &f : it->forms) {
            const QString problem = contentProblem(context, source, f, numerus);
            QVERIFY2(problem.isEmpty(),
                     qPrintable(QStringLiteral("%1: %2: %3 -> \"%4\"").arg(file, problem, where, f)));
        }
    }
    qDebug("%s: %d of %d message(s) unfinished (shown in English)",
           qPrintable(file), unfinished, ts.messages.size());
}

void tst_translations::cleanupTestCase()
{
    TST_BAKED_VERIFY_UNCHANGED(m_manifest);
}

QTEST_GUILESS_MAIN(tst_translations)
#include "tst_translations.moc"
