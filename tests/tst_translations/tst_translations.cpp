// Translations: every translations/*.ts is shipped, complete, and cannot
// change what a string means to the code that fills it in.
//
// A translation reaches the screen through the same Labels as the English
// text, so it is held to the same rules:
//   - every file is in the .pro's TRANSLATIONS (a file missing there is never
//     compiled or installed, and the device silently shows English);
//   - every translation file has exactly the English file's messages, all
//     finished and non-empty (run lupdate before merging);
//   - placeholders (%1..%9) are the source's, and plural messages carry the
//     language's number of forms (a wrong count shows the wrong form);
//   - no markup, entity or URL that the source does not have, and no digit
//     where the source has none (error text is built from fixed, digit-free
//     sentences, MIT-INP-05).
// The English file's plural messages must be finished with both forms, or the
// device shows a literal "(s)".

#include <QtTest>
#include <QDir>
#include <QFile>
#include <QMap>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QXmlStreamReader>

#include "support/BakedPaths.h"   // guards the baked source path
#include "support/TestWiring.h"

#ifndef SAILTOILET_SRC_ROOT
#  error "SAILTOILET_SRC_ROOT is not defined -- tst_translations.pro must set it"
#endif

namespace {

const char kSourceFile[] = "harbour-sailtoilet.ts";

struct Message {
    QStringList forms;      // one entry, or one per numerusform
    QString type;           // "" when finished
    bool numerus = false;
};

struct TsFile {
    QString language;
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

QStringList sortedPlaceholders(const QString &s, bool withN)
{
    static const QRegularExpression re(QStringLiteral("%(\\d|n)"));
    QStringList out;
    QRegularExpressionMatchIterator it = re.globalMatch(s);
    while (it.hasNext()) {
        const QString p = it.next().captured(0);
        if (withN || p != QLatin1String("%n"))
            out << p;
    }
    out.sort();
    return out;
}

// Returns "" or the first reason the translation changes what the source
// means to the code or to the rendering.
QString contentProblem(const QString &source, const QString &form)
{
    static const QRegularExpression digit(QStringLiteral("[0-9]"));
    if (form.trimmed().isEmpty())
        return QStringLiteral("empty translation");
    if (sortedPlaceholders(form, false) != sortedPlaceholders(source, false))
        return QStringLiteral("placeholders %1 differ from the source's %2")
            .arg(sortedPlaceholders(form, false).join(QLatin1Char(' ')),
                 sortedPlaceholders(source, false).join(QLatin1Char(' ')));
    const char *const markup[] = { "<", ">", "&", "://", "www." };
    for (const char *m : markup) {
        const QString token = QString::fromLatin1(m);
        if (form.contains(token) && !source.contains(token))
            return QStringLiteral("adds \"%1\", which the source does not have").arg(token);
    }
    if (form.contains(digit) && !source.contains(digit))
        return QStringLiteral("adds a digit to a digit-free source string");
    return QString();
}

} // namespace

class tst_translations : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void everyFileIsListedInThePro();
    void sourceFilePluralsAreFinished();
    void translationsMatchTheSource_data();
    void translationsMatchTheSource();
    void cleanupTestCase();

private:
    QStringList tsFiles() const;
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

void tst_translations::everyFileIsListedInThePro()
{
    QFile pro(repoRoot() + QLatin1String("/harbour-sailtoilet.pro"));
    QVERIFY(pro.open(QIODevice::ReadOnly | QIODevice::Text));
    // The TRANSLATIONS assignment, with its backslash continuation lines.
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
    QCOMPARE(listed, tsFiles());
}

void tst_translations::sourceFilePluralsAreFinished()
{
    for (auto it = m_source.messages.constBegin(); it != m_source.messages.constEnd(); ++it) {
        if (!it->numerus)
            continue;
        QVERIFY2(it->type.isEmpty() && it->forms.size() == 2
                     && !it->forms.at(0).isEmpty() && !it->forms.at(1).isEmpty(),
                 qPrintable(QStringLiteral("English plural not finished with both forms: %1")
                                .arg(keyText(it.key()))));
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
    const TsFile ts = parseTs(repoRoot() + QLatin1String("/translations/") + file);
    QVERIFY2(ts.error.isEmpty(), qPrintable(ts.error));

    const QString expectedLang = file.section(QLatin1Char('-'), -1).section(QLatin1Char('.'), 0, 0);
    QCOMPARE(ts.language.section(QLatin1Char('_'), 0, 0), expectedLang.section(QLatin1Char('_'), 0, 0));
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

    for (auto it = ts.messages.constBegin(); it != ts.messages.constEnd(); ++it) {
        const QString where = keyText(it.key());
        const QString source = it.key().section(QChar(0x1f), 1, 1);
        QVERIFY2(it->type.isEmpty(),
                 qPrintable(QStringLiteral("%1 is \"%2\": %3").arg(file, it->type, where)));
        if (it->numerus) {
            QVERIFY2(it->forms.size() == forms,
                     qPrintable(QStringLiteral("%1 has %2 plural forms, %3 expected: %4")
                                    .arg(file).arg(it->forms.size()).arg(forms).arg(where)));
            bool anyN = false;
            for (const QString &f : it->forms)
                anyN = anyN || f.contains(QLatin1String("%n"));
            QVERIFY2(anyN, qPrintable(QStringLiteral("%1 plural never shows %n: %2").arg(file, where)));
        }
        for (const QString &f : it->forms) {
            const QString problem = contentProblem(source, f);
            QVERIFY2(problem.isEmpty(),
                     qPrintable(QStringLiteral("%1: %2: %3 -> \"%4\"").arg(file, problem, where, f)));
        }
    }
}

void tst_translations::cleanupTestCase()
{
    TST_BAKED_VERIFY_UNCHANGED(m_manifest);
}

QTEST_GUILESS_MAIN(tst_translations)
#include "tst_translations.moc"
