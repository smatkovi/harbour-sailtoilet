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
// (MIT-QML-21(d)) and exactly the contexts the translation calls in src/ and
// qml/ derive, the trees the device build hands lupdate, with the .pro's
// CONFIG keeping sailfishapp_i18n and neither its _unfinished nor its
// _idbased variant (MIT-QML-21(e)).

#include <QtTest>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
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

// ---- MIT-QML-21(e): the contexts lupdate would derive from the sources ----
//
// The device build runs `lupdate src qml` and `lrelease -nounfinished` on
// every build (sailfishapp_i18n.prf), so a context these tests never saw
// could ship. This scanner reads the same two trees and derives the context
// of every translation call form, by these rules:
//   QML/JS: qsTr( QT_TR_NOOP( qsTrNoOp( -> the file's base name;
//           qsTranslate( QT_TRANSLATE_NOOP( qsTranslateNoOp( -> the first
//           argument, which must be a string literal.
//   C++:    unqualified tr( trUtf8( QT_TR_NOOP( -> the file's base name, which
//           must name a Q_OBJECT class declared in src/; X::tr( -> X, and
//           QObject::tr( fails; QCoreApplication::translate( and
//           qApp->translate( and QT_TRANSLATE_NOOP( -> the first argument,
//           which must be a string literal.
//   Both:   qsTrId( qtTrId( QT_TRID_NOOP( (and their NoOp/N variants) fail.
// "Unqualified" means not preceded (whitespace aside) by an identifier
// character, '.', '->' or '::'. A member call obj->tr( / obj.tr( fails with a
// message: its context is obj's static type, which a text scan cannot know,
// and the app has no reason to write it. Any other translate( (a QTranslator
// override's declaration, OwnContextFallback::translate(const char *...)) is
// not a call form and is ignored, unless its first argument is a string
// literal: lupdate would take that as a context, so it fails too.

// Comments removed outside string literals. Both outputs have the input's
// length and newlines, so offsets and line numbers agree: `code` keeps the
// string literals, `blank` also replaces their contents with spaces (quotes
// kept), so a call name inside a string is not matched as a call.
struct Stripped {
    QString code;
    QString blank;
};

bool isIdentChar(QChar c)
{
    return c.isLetterOrNumber() || c == QLatin1Char('_');
}

Stripped stripComments(const QString &in, bool cpp)
{
    Stripped s;
    s.code = in;
    s.blank = in;
    const int n = in.size();
    int i = 0;
    while (i < n) {
        const QChar c = in.at(i);
        const QChar next = i + 1 < n ? in.at(i + 1) : QChar();
        if (c == QLatin1Char('/') && next == QLatin1Char('/')) {
            while (i < n && in.at(i) != QLatin1Char('\n')) {
                s.code[i] = s.blank[i] = QLatin1Char(' ');
                ++i;
            }
            continue;
        }
        if (c == QLatin1Char('/') && next == QLatin1Char('*')) {
            int j = in.indexOf(QLatin1String("*/"), i + 2);
            j = j < 0 ? n : j + 2;
            for (; i < j; ++i) {
                if (in.at(i) != QLatin1Char('\n'))
                    s.code[i] = s.blank[i] = QLatin1Char(' ');
            }
            continue;
        }
        // C++11 raw string R"delim( ... )delim", with an optional u8/u/U/L
        // prefix: no escapes inside, so it is skipped as a whole.
        if (cpp && c == QLatin1Char('R') && next == QLatin1Char('"')) {
            int p = i;   // start of the prefix
            while (p > 0 && (in.at(p - 1) == QLatin1Char('u') || in.at(p - 1) == QLatin1Char('U')
                             || in.at(p - 1) == QLatin1Char('L') || in.at(p - 1) == QLatin1Char('8')))
                --p;
            if (p == 0 || !isIdentChar(in.at(p - 1))) {
                const int open = in.indexOf(QLatin1Char('('), i + 2);
                if (open > 0) {
                    const QString close = QLatin1Char(')') + in.mid(i + 2, open - i - 2)
                                          + QLatin1Char('"');
                    int j = in.indexOf(close, open + 1);
                    j = j < 0 ? n : j + close.size();
                    for (int k = i + 2; k < j - 1; ++k) {
                        if (in.at(k) != QLatin1Char('\n'))
                            s.blank[k] = QLatin1Char(' ');
                    }
                    i = j;
                    continue;
                }
            }
        }
        const bool quote = c == QLatin1Char('"') || c == QLatin1Char('\'')
                           || (!cpp && c == QLatin1Char('`'));
        if (quote) {
            int j = i + 1;
            while (j < n && in.at(j) != c) {
                if (in.at(j) == QLatin1Char('\\') && j + 1 < n)
                    ++j;
                else if (in.at(j) == QLatin1Char('\n') && c != QLatin1Char('`'))
                    break;   // unterminated: never swallow the rest of the file
                ++j;
            }
            for (int k = i + 1; k < j && k < n; ++k) {
                if (in.at(k) != QLatin1Char('\n'))
                    s.blank[k] = QLatin1Char(' ');
            }
            i = j < n ? j + 1 : n;
            continue;
        }
        ++i;
    }
    return s;
}

int lineAt(const QString &text, int offset)
{
    return text.leftRef(offset).count(QLatin1Char('\n')) + 1;
}

// The string literal that is the whole first argument after the '(' at
// `paren`, or a null QString if the argument is anything else. Simple
// escapes (\" \\ \') are undone; contexts are plain identifiers anyway.
QString firstArgumentLiteral(const Stripped &s, int paren, bool cpp)
{
    const int n = s.code.size();
    int i = paren + 1;
    while (i < n && s.code.at(i).isSpace())
        ++i;
    if (i >= n)
        return QString();
    const QChar q = s.code.at(i);
    if (q != QLatin1Char('"') && !(!cpp && q == QLatin1Char('\'')))
        return QString();
    QString out;
    int j = i + 1;
    for (; j < n && s.code.at(j) != q; ++j) {
        if (s.code.at(j) == QLatin1Char('\\') && j + 1 < n)
            ++j;
        if (s.code.at(j) == QLatin1Char('\n'))
            return QString();
        out += s.code.at(j);
    }
    if (j >= n)
        return QString();
    int k = j + 1;
    while (k < n && s.code.at(k).isSpace())
        ++k;
    // The literal must end the argument: "a" + x or "a" "b" is not a context.
    if (k >= n || s.code.at(k) != QLatin1Char(','))
        return QString();
    return out.isNull() ? QString(QLatin1String("")) : out;
}

// What precedes the call name at `pos` (whitespace skipped): "" when
// unqualified, "." or "->" for member access, "::" for a global qualifier,
// otherwise the full qualifier ("X" for X::tr, "A::B" for A::B::tr) or, for
// qApp->translate, "qApp->".
QString qualifierBefore(const QString &blank, int pos)
{
    int i = pos - 1;
    while (i >= 0 && blank.at(i).isSpace())
        --i;
    if (i >= 0 && blank.at(i) == QLatin1Char('.'))
        return QStringLiteral(".");
    if (i >= 1 && blank.at(i) == QLatin1Char('>') && blank.at(i - 1) == QLatin1Char('-')) {
        int e = i - 2;
        while (e >= 0 && blank.at(e).isSpace())
            --e;
        int b = e;
        while (b >= 0 && isIdentChar(blank.at(b)))
            --b;
        const QString obj = blank.mid(b + 1, e - b);
        return obj == QLatin1String("qApp") ? QStringLiteral("qApp->") : QStringLiteral("->");
    }
    if (i >= 1 && blank.at(i) == QLatin1Char(':') && blank.at(i - 1) == QLatin1Char(':')) {
        QStringList parts;
        int e = i - 2;
        for (;;) {
            while (e >= 0 && blank.at(e).isSpace())
                --e;
            int b = e;
            while (b >= 0 && isIdentChar(blank.at(b)))
                --b;
            const QString id = blank.mid(b + 1, e - b);
            if (id.isEmpty())
                break;
            parts.prepend(id);
            e = b;
            while (e >= 0 && blank.at(e).isSpace())
                --e;
            if (e >= 1 && blank.at(e) == QLatin1Char(':') && blank.at(e - 1) == QLatin1Char(':'))
                e -= 2;
            else
                break;
        }
        return parts.isEmpty() ? QStringLiteral("::") : parts.join(QStringLiteral("::"));
    }
    return QString(QLatin1String(""));
}

// The class whose scope lupdate gives an unqualified tr() at `pos`: walking
// the open braces from the outermost inward, skipping namespace, extern and
// enum blocks, the owner is the name of a class/struct/union block, or the
// qualifier X of an `X::f(` function-definition header (an out-of-line
// member). Inside a function body, only a local class/struct changes the
// owner; control-flow headers are not read (they may contain calls such as
// QString::number(). Empty means no class owns the call (a free function or
// a file-scope initializer), which lupdate cannot attribute to the file.
QString enclosingTrOwner(const QString &blank, int pos)
{
    static const QRegularExpression typeHead(QStringLiteral(
        "\\b(?:class|struct|union)\\s+((?:\\w+\\s+)*\\w+)\\s*(?::[^{;()]*)?$"));
    // Read against the header up to its first '(' only, so a qualified call
    // in a default argument or an initializer list is never taken for it.
    static const QRegularExpression memberDef(QStringLiteral(
        "((?:\\w+\\s*::\\s*)*\\w+)\\s*::\\s*(?:~\\s*)?(?:operator\\b.*|\\w+)\\s*$"));
    static const QRegularExpression scopeHead(QStringLiteral(
        "^(?:inline\\s+)?(?:namespace\\b|extern\\b|enum\\b)"));
    static const QRegularExpression namedNamespace(QStringLiteral(
        "^(?:inline\\s+)?namespace\\s+(\\w+(?:\\s*::\\s*\\w+)*)\\s*$"));
    QStringList headers;
    int headerStart = 0;
    for (int i = 0; i < pos && i < blank.size(); ++i) {
        const QChar c = blank.at(i);
        if (c == QLatin1Char('{')) {
            headers.append(blank.mid(headerStart, i - headerStart));
            headerStart = i + 1;
        } else if (c == QLatin1Char('}')) {
            if (!headers.isEmpty())
                headers.removeLast();
            headerStart = i + 1;
        } else if (c == QLatin1Char(';')) {
            headerStart = i + 1;
        }
    }
    // Named namespaces and outer classes are part of lupdate's context
    // (ns::X, Outer::X), so they are kept and the result compared whole.
    QStringList scopes;
    QString owner;
    bool inFunction = false;
    for (QString h : headers) {
        // Drop preprocessor lines and access labels, then normalise space.
        QStringList kept;
        for (const QString &line : h.split(QLatin1Char('\n'))) {
            if (!line.trimmed().startsWith(QLatin1Char('#')))
                kept << line;
        }
        h = kept.join(QLatin1Char(' ')).simplified();
        h.remove(QRegularExpression(QStringLiteral("^(?:(?:public|protected|private)"
                                                   "(?:\\s+(?:slots|Q_SLOTS))?\\s*:(?!:)\\s*)+")));
        if (!inFunction && scopeHead.match(h).hasMatch()) {
            const QRegularExpressionMatch ns = namedNamespace.match(h);
            if (ns.hasMatch())
                scopes << ns.captured(1).remove(QLatin1Char(' '));
            continue;
        }
        const QRegularExpressionMatch t = typeHead.match(h);
        if (t.hasMatch()) {
            QStringList words = t.captured(1).split(QLatin1Char(' '));
            words.removeAll(QStringLiteral("final"));
            const QString name = words.isEmpty() ? QString() : words.last();
            if (inFunction)
                scopes = QStringList();   // a local class: lupdate names it alone
            if (!owner.isEmpty() && !inFunction)
                scopes << owner;          // nested class: Outer::Inner
            owner = name;
            inFunction = false;
            continue;
        }
        if (inFunction)
            continue;   // a block inside a function body: if/for/lambda/initializer
        inFunction = true;
        if (owner.isEmpty()) {
            const int paren = h.indexOf(QLatin1Char('('));
            const QRegularExpressionMatch d = memberDef.match(paren < 0 ? QString() : h.left(paren));
            if (d.hasMatch())
                owner = d.captured(1).remove(QLatin1Char(' '));
        }
    }
    if (owner.isEmpty())
        return owner;
    scopes << owner;
    return scopes.join(QStringLiteral("::"));
}

// The names of every class/struct in `blank` (comment- and string-free code)
// with Q_OBJECT at its own brace depth.
QStringList qObjectClasses(const QString &blank)
{
    QStringList out;
    static const QRegularExpression head(QStringLiteral(
        "\\b(?:class|struct)\\s+((?:\\w+\\s+)*\\w+)\\s*(?::[^{;()]*)?\\{"));
    static const QRegularExpression qobj(QStringLiteral("\\bQ_OBJECT\\b"));
    QRegularExpressionMatchIterator it = head.globalMatch(blank);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        QStringList words = m.captured(1).split(QRegularExpression(QStringLiteral("\\s+")));
        words.removeAll(QStringLiteral("final"));
        const QString name = words.isEmpty() ? QString() : words.last();
        int depth = 0;
        QString body;
        for (int i = m.capturedEnd() - 1; i < blank.size(); ++i) {
            const QChar c = blank.at(i);
            if (c == QLatin1Char('{')) {
                ++depth;
            } else if (c == QLatin1Char('}')) {
                if (--depth == 0)
                    break;
            }
            body += depth == 1 ? c : QLatin1Char(' ');
        }
        if (qobj.match(body).hasMatch())
            out << name;
    }
    return out;
}

struct SourceScan {
    QStringList qmlContexts;    // sorted, unique
    QStringList cppContexts;    // sorted, unique
    QStringList qmlFiles;       // repo-relative
    QStringList cppFiles;       // repo-relative
    QStringList failures;       // "file:line: reason"
};

QStringList filesUnder(const QString &root, const QString &dir, const QStringList &patterns)
{
    QStringList out;
    QDirIterator it(root + QLatin1Char('/') + dir, patterns, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext())
        out << QDir(root).relativeFilePath(it.next());
    out.sort();
    return out;
}

void addUnique(QStringList *list, const QString &s)
{
    if (!list->contains(s))
        list->append(s);
}

SourceScan scanSourceContexts(const QString &root)
{
    SourceScan scan;
    scan.qmlFiles = filesUnder(root, QStringLiteral("qml"),
                               QStringList() << QStringLiteral("*.qml") << QStringLiteral("*.js"));
    scan.cppFiles = filesUnder(root, QStringLiteral("src"),
                               QStringList() << QStringLiteral("*.cpp") << QStringLiteral("*.h"));

    // Pass 1: read and strip everything; collect the Q_OBJECT classes of src/.
    QMap<QString, Stripped> stripped;
    QStringList qobjectClasses;
    const QStringList all = scan.qmlFiles + scan.cppFiles;
    for (const QString &rel : all) {
        QFile f(root + QLatin1Char('/') + rel);
        if (!f.open(QIODevice::ReadOnly)) {
            scan.failures << rel + QLatin1String(": cannot be read");
            continue;
        }
        const bool cpp = rel.startsWith(QLatin1String("src/"));
        stripped.insert(rel, stripComments(QString::fromUtf8(f.readAll()), cpp));
        if (cpp)
            qobjectClasses << qObjectClasses(stripped.value(rel).blank);
    }

    static const QRegularExpression qmlCall(QStringLiteral(
        "\\b(qsTr|qsTrNoOp|QT_TR_NOOP|qsTranslate|qsTranslateNoOp|QT_TRANSLATE_NOOP"
        "|qsTrId|qsTrIdNoOp|qtTrId|QT_TRID_NOOP|QT_TRID_N_NOOP)\\s*\\("));
    static const QRegularExpression cppCall(QStringLiteral(
        "\\b(tr|trUtf8|QT_TR_NOOP|QT_TR_NOOP_UTF8|QT_TR_N_NOOP|translate"
        "|QT_TRANSLATE_NOOP|QT_TRANSLATE_NOOP3|QT_TRANSLATE_NOOP_UTF8|QT_TRANSLATE_N_NOOP"
        "|QT_TRANSLATE_N_NOOP3|qsTrId|qtTrId|QT_TRID_NOOP|QT_TRID_N_NOOP)\\s*\\("));

    for (const QString &rel : all) {
        if (!stripped.contains(rel))
            continue;
        const Stripped s = stripped.value(rel);
        const bool cpp = rel.startsWith(QLatin1String("src/"));
        const QString base = QFileInfo(rel).baseName();
        QStringList *contexts = cpp ? &scan.cppContexts : &scan.qmlContexts;
        if (cpp) {
            // A non-QObject class with its own tr() context: not used by the
            // app, and the scan would not see the context it declares.
            static const QRegularExpression declareTr(QStringLiteral(
                "\\bQ_DECLARE_TR_FUNCTIONS\\s*\\("));
            const QRegularExpressionMatch d = declareTr.match(s.blank);
            if (d.hasMatch())
                scan.failures << QStringLiteral("%1:%2: Q_DECLARE_TR_FUNCTIONS( declares a "
                                                "translation context outside the Q_OBJECT "
                                                "classes; use a Q_OBJECT class's X::tr")
                                     .arg(rel).arg(lineAt(s.code, d.capturedStart()));
        }
        QRegularExpressionMatchIterator it = (cpp ? cppCall : qmlCall).globalMatch(s.blank);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            const QString name = m.captured(1);
            const int paren = m.capturedEnd() - 1;
            const QString where = QStringLiteral("%1:%2: %3(").arg(rel).arg(lineAt(s.code, m.capturedStart()))
                                      .arg(name);
            const QString qual = qualifierBefore(s.blank, m.capturedStart(1));

            if (name.contains(QLatin1String("TrId")) || name.contains(QLatin1String("TRID"))) {
                scan.failures << where + QLatin1String(" is id-based; the app uses only "
                                                       "source-text translation");
                continue;
            }
            const bool byContext = name.startsWith(QLatin1String("qsTranslate"))
                                   || name.startsWith(QLatin1String("QT_TRANSLATE"))
                                   || name == QLatin1String("translate");
            if (!cpp) {
                if (!qual.isEmpty()) {
                    scan.failures << where + QStringLiteral(" is qualified by \"%1\"; call it "
                                                            "unqualified").arg(qual);
                    continue;
                }
                if (!byContext) {
                    addUnique(contexts, base);
                    continue;
                }
                const QString ctx = firstArgumentLiteral(s, paren, false);
                if (ctx.isNull())
                    scan.failures << where + QLatin1String(" has a first argument that is not a "
                                                           "string literal");
                else
                    addUnique(contexts, ctx);
                continue;
            }

            // C++.
            if (name == QLatin1String("translate")) {
                const bool appForm = qual == QLatin1String("QCoreApplication")
                                     || qual == QLatin1String("qApp->");
                const QString ctx = firstArgumentLiteral(s, paren, true);
                if (appForm) {
                    if (ctx.isNull())
                        scan.failures << where + QLatin1String(" has a first argument that is "
                                                               "not a string literal");
                    else
                        addUnique(contexts, ctx);
                } else if (!ctx.isNull()) {
                    scan.failures << where + QStringLiteral(" (qualifier \"%1\") passes a literal "
                                                            "context; use "
                                                            "QCoreApplication::translate").arg(qual);
                }
                // Otherwise not a call form (a declaration or override).
                continue;
            }
            if (byContext) {   // QT_TRANSLATE_NOOP*
                const QString ctx = qual.isEmpty() ? firstArgumentLiteral(s, paren, true) : QString();
                if (ctx.isNull())
                    scan.failures << where + QLatin1String(" needs an unqualified call with a "
                                                           "string-literal first argument");
                else
                    addUnique(contexts, ctx);
                continue;
            }
            // tr / trUtf8 / QT_TR_NOOP*.
            if (qual.isEmpty()) {
                // lupdate takes the context from the enclosing class, not
                // from the file name: the file's base name is the context
                // only if the call really sits in that class's scope.
                const QString owner = enclosingTrOwner(s.blank, m.capturedStart(1));
                if (owner != base)
                    scan.failures << where + QStringLiteral(" is unqualified inside the scope of "
                                                            "\"%1\", not of \"%2\"; lupdate would "
                                                            "use that context; use an explicit "
                                                            "context (X::tr)")
                                                 .arg(owner.isEmpty()
                                                          ? QStringLiteral("no class") : owner,
                                                      base);
                else if (qobjectClasses.contains(base))
                    addUnique(contexts, base);
                else
                    scan.failures << where + QStringLiteral(" is unqualified, but \"%1\" names no "
                                                            "Q_OBJECT class declared in src/; use "
                                                            "an explicit context (X::tr)").arg(base);
            } else if (qual == QLatin1String(".") || qual == QLatin1String("->")) {
                scan.failures << where + QStringLiteral(" is a member call (\"%1\"); its context "
                                                        "is the object's static type; use an "
                                                        "explicit context (X::tr)").arg(qual);
            } else if (qual == QLatin1String("QObject") || qual == QLatin1String("::")) {
                scan.failures << where + QStringLiteral(" is qualified by \"%1\"; use the "
                                                        "class's own context (X::tr)").arg(qual);
            } else if (name.startsWith(QLatin1String("QT_"))) {
                scan.failures << where + QLatin1String(" is a macro and cannot be qualified");
            } else {
                addUnique(contexts, qual);
            }
        }
    }
    scan.qmlContexts.sort();
    scan.cppContexts.sort();
    return scan;
}

// The words of every CONFIG +=/*= line in a .pro text (# comments dropped,
// backslash continuations joined), minus the words of every CONFIG -= line.
// A plain CONFIG = clears what came before. Scoped one-liners
// (`release:CONFIG += x`, `CONFIG(release, debug|release): CONFIG += x`) count
// as if unscoped: either branch can be the one the device build takes.
QStringList proConfigWords(const QString &proText)
{
    QStringList added, removed;
    static const QRegularExpression assign(QStringLiteral(
        "^(?:[^=#]*:\\s*)?CONFIG\\s*([-+*]?=)(.*)$"));
    QStringList *into = nullptr;
    for (const QString &raw : proText.split(QLatin1Char('\n'))) {
        QString line = raw;
        const int hash = line.indexOf(QLatin1Char('#'));
        if (hash >= 0)
            line.truncate(hash);
        line = line.trimmed();
        QString rest;
        if (into) {
            rest = line;
        } else {
            const QRegularExpressionMatch m = assign.match(line);
            if (!m.hasMatch())
                continue;
            if (m.captured(1) == QLatin1String("=")) {
                added.clear();
                removed.clear();
            }
            into = m.captured(1) == QLatin1String("-=") ? &removed : &added;
            rest = m.captured(2);
        }
        const bool continues = rest.endsWith(QLatin1Char('\\'));
        if (continues)
            rest.chop(1);
        // Empty words dropped by hand: SkipEmptyParts moved namespace in Qt 5.14.
        for (const QString &w : rest.split(QRegularExpression(QStringLiteral("\\s+")))) {
            if (!w.isEmpty())
                *into << w;
        }
        if (!continues)
            into = nullptr;
    }
    QStringList out;
    for (const QString &w : added) {
        if (!removed.contains(w) && !out.contains(w))
            out << w;
    }
    return out;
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
    void sourceContextsAreTheOwnContexts();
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

// MIT-QML-21(e), T-Q52: the contexts lupdate derives from `src` and `qml`
// (what sailfishapp_i18n compiles on every device build) are exactly
// AppLanguage::ownContexts(), and the .pro keeps the source-text,
// finished-only i18n mode that this suite checks.
void tst_translations::sourceContextsAreTheOwnContexts()
{
    const SourceScan scan = scanSourceContexts(repoRoot());
    QVERIFY2(!scan.qmlFiles.isEmpty(), "no *.qml/*.js file found under qml/");
    QVERIFY2(!scan.cppFiles.isEmpty(), "no *.cpp/*.h file found under src/");
    QVERIFY2(scan.failures.isEmpty(),
             qPrintable(QStringLiteral("%1 translation call(s) break MIT-QML-21(e):\n  %2")
                            .arg(scan.failures.size())
                            .arg(scan.failures.join(QStringLiteral("\n  ")))));

    const QString counts = QStringLiteral("%1 QML context(s) from %2 file(s), %3 C++ context(s) "
                                          "from %4 file(s)")
                               .arg(scan.qmlContexts.size()).arg(scan.qmlFiles.size())
                               .arg(scan.cppContexts.size()).arg(scan.cppFiles.size());
    QVERIFY2(!scan.qmlContexts.isEmpty(), qPrintable(QStringLiteral("no QML context derived: ") + counts));
    QVERIFY2(!scan.cppContexts.isEmpty(), qPrintable(QStringLiteral("no C++ context derived: ") + counts));

    // Positive controls: these two files mention qsTr() only in comments.
    for (const char *f : { "qml/components/EmptyState.qml", "qml/components/FactBadge.qml" }) {
        QVERIFY2(scan.qmlFiles.contains(QLatin1String(f)),
                 qPrintable(QStringLiteral("%1 was not scanned").arg(QLatin1String(f))));
        const QString ctx = QFileInfo(QLatin1String(f)).baseName();
        QVERIFY2(!scan.qmlContexts.contains(ctx),
                 qPrintable(QStringLiteral("%1 derived from a comment-only qsTr() mention: "
                                           "comment stripping is broken").arg(ctx)));
    }

    const QString diff = setDifference(QStringLiteral("AppLanguage::ownContexts()"),
                                       AppLanguage::ownContexts(),
                                       QStringLiteral("the contexts of src/ and qml/"),
                                       scan.qmlContexts + scan.cppContexts);
    QVERIFY2(diff.isEmpty(), qPrintable(diff + QStringLiteral(" (") + counts + QLatin1Char(')')));

    QFile pro(repoRoot() + QLatin1String("/harbour-sailtoilet.pro"));
    QVERIFY2(pro.open(QIODevice::ReadOnly | QIODevice::Text), "harbour-sailtoilet.pro cannot be read");
    const QStringList config = proConfigWords(QString::fromUtf8(pro.readAll()));
    const QString configText = config.join(QLatin1Char(' '));
    QVERIFY2(config.contains(QStringLiteral("sailfishapp_i18n")),
             qPrintable(QStringLiteral("CONFIG lacks sailfishapp_i18n: ") + configText));
    QVERIFY2(!config.contains(QStringLiteral("sailfishapp_i18n_unfinished")),
             qPrintable(QStringLiteral("CONFIG has sailfishapp_i18n_unfinished: ") + configText));
    QVERIFY2(!config.contains(QStringLiteral("sailfishapp_i18n_idbased")),
             qPrintable(QStringLiteral("CONFIG has sailfishapp_i18n_idbased: ") + configText));
    qDebug("%s, equal to AppLanguage::ownContexts()", qPrintable(counts));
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
