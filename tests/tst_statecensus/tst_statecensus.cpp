// Every QML surface that switches on SearchController::State ends in a
// neutral default, never in a claim the state has not earned. The shipped
// binding bodies are extracted and evaluated in a bare QJSEngine with stub
// globals (no Silica or QQmlEngine needed):
//
//   qml/cover/CoverPage.qml   `text: {`                          -> a string
//   qml/pages/MapPage.qml     `message: {`                       -> a string
//   qml/pages/MainPage.qml    `readonly property int placeholderKind: {`
//                                                                -> an int
//   qml/pages/MapPage.qml     `outcomeText: {`                   -> a string
//
// The fourth switches on ManualOutcome instead and is kept out of the State
// claim table (the enums overlap numerically). A case label naming no real
// enumerator is `undefined` in QML, not an error, so only evaluating the arm
// catches it.
//
// A claim is earned by exactly one state:
//
//     "No toilets found"   earned only by Empty       (the server answered)
//     "Search failed"      earned only by Error       (a query failed)
//     "Not searched yet"   earned only by NotSearched (nobody has asked)
//     "No position"        earned only by NoPosition  (positioning said so)
//
// An unfindable subject must not read as a pass: every locator must be
// unique, every extraction must evaluate, and a wrong JS type (such as
// `undefined`) is a failure.

#include <QtTest>

#include <QChar>
#include <QFile>
#include <QJSEngine>
#include <QJSValue>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

// SAILTOILET_QML_DIR and SAILTOILET_SRC_DIR are compile-time paths.
// initTestCase() asserts both resolve into this tree and cleanupTestCase()
// re-reads every subject file (tests/support/BakedPaths.h).
#include "support/BakedPaths.h"
#include "support/TestWiring.h"

// Neither enum is transcribed here: the shipped enumerators are used at
// compile time, so a rename or deletion fails to build. Only the enums are
// used; SearchController.cpp is not linked.
#include "search/SearchController.h"

namespace {

// Sentences. Non-ASCII characters compared against are built from their code
// points: U+2026 and "..." look identical in review.

QString plain(const char *ascii)
{
    return QString::fromLatin1(ascii);
}

QString withEllipsis(const char *ascii)
{
    return QString::fromLatin1(ascii) + QChar(0x2026);   // U+2026 HORIZONTAL ELLIPSIS
}

// The nine states, in the header's declaration order.

struct StateRow
{
    const char *name;
    int value;
};

const StateRow kStates[] = {
    { "Idle",              SearchController::Idle },
    { "AcquiringPosition", SearchController::AcquiringPosition },
    { "LoadingCache",      SearchController::LoadingCache },
    { "Querying",          SearchController::Querying },
    { "Ready",             SearchController::Ready },
    { "Empty",             SearchController::Empty },
    { "Error",             SearchController::Error },
    { "NoPosition",        SearchController::NoPosition },
    { "NotSearched",       SearchController::NotSearched }
};
const int kStateCount = int(sizeof(kStates) / sizeof(kStates[0]));

int stateValue(const char *name)
{
    for (int i = 0; i < kStateCount; ++i) {
        if (qstrcmp(kStates[i].name, name) == 0) {
            return kStates[i].value;
        }
    }
    return -1;   // caller asserts; -1 is not a State value
}

// A value one past the largest State, derived so it follows the enum.
int probeStateValue()
{
    int maxValue = kStates[0].value;
    for (int i = 1; i < kStateCount; ++i) {
        maxValue = qMax(maxValue, kStates[i].value);
    }
    return maxValue + 1;
}

// The seven ManualOutcome values, in declaration order. An addition fails
// theManualOutcomeEnumIsExactlyTheSevenValuesThisCensusEnumerates().

struct OutcomeRow
{
    const char *name;
    int value;
};

const OutcomeRow kManualOutcomes[] = {
    { "NoManualOutcome",                SearchController::NoManualOutcome },
    { "ManualIssued",                   SearchController::ManualIssued },
    { "ManualDeclinedCovered",          SearchController::ManualDeclinedCovered },
    { "ManualDeclinedAnsweredRecently", SearchController::ManualDeclinedAnsweredRecently },
    { "ManualDeclinedFloor",            SearchController::ManualDeclinedFloor },
    { "ManualDeclinedPause",            SearchController::ManualDeclinedPause },
    { "ManualDeclinedBusy",             SearchController::ManualDeclinedBusy }
};
const int kManualOutcomeCount = int(sizeof(kManualOutcomes) / sizeof(kManualOutcomes[0]));

int manualOutcomeValue(const char *name)
{
    for (int i = 0; i < kManualOutcomeCount; ++i) {
        if (qstrcmp(kManualOutcomes[i].name, name) == 0) {
            return kManualOutcomes[i].value;
        }
    }
    return -1;   // caller asserts; -1 is not a ManualOutcome value
}

// A value one past the largest ManualOutcome: "a C++ value was added with no
// QML arm". It must land on the terminal statement.
int probeManualOutcomeValue()
{
    int maxValue = kManualOutcomes[0].value;
    for (int i = 1; i < kManualOutcomeCount; ++i) {
        maxValue = qMax(maxValue, kManualOutcomes[i].value);
    }
    return maxValue + 1;
}

// Reading source. Comment stripping is quote-aware; block comments, template
// literals and regex literals are refused rather than mis-read.

QString readTextFile(const QString &path, QString *err)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        *err = QStringLiteral("cannot open %1: %2").arg(path, f.errorString());
        return QString();
    }
    return QString::fromUtf8(f.readAll());
}

QString stripLineComments(const QString &src, const QString &what, QString *err)
{
    QString out;
    out.reserve(src.size());
    QChar quote;              // null while outside a string literal
    int quoteLine = 0;
    int line = 1;
    bool inComment = false;

    for (int i = 0; i < src.size(); ++i) {
        const QChar c = src.at(i);
        const bool newline = (c == QLatin1Char('\n'));

        if (inComment) {
            if (newline) {
                inComment = false;
                out.append(c);
                ++line;
            }
            continue;
        }
        if (!quote.isNull()) {
            if (newline) {
                *err = QStringLiteral("%1: unterminated string literal opened on line %2 "
                                      "(the comment stripper has lost track of quoting, so no "
                                      "extraction from this file can be trusted)")
                           .arg(what).arg(quoteLine);
                return QString();
            }
            if (c == QLatin1Char('\\') && i + 1 < src.size()) {
                out.append(c);
                out.append(src.at(i + 1));
                ++i;
                continue;
            }
            out.append(c);
            if (c == quote) {
                quote = QChar();
            }
            continue;
        }
        if (newline) {
            out.append(c);
            ++line;
            continue;
        }
        if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
            quote = c;
            quoteLine = line;
            out.append(c);
            continue;
        }
        if (c == QLatin1Char('`')) {
            *err = QStringLiteral("%1:%2: a template literal (backtick) is present. This stripper "
                                  "does not understand one and would mis-read every quote after "
                                  "it, so it refuses rather than guesses.").arg(what).arg(line);
            return QString();
        }
        if (c == QLatin1Char('/') && i + 1 < src.size()) {
            const QChar next = src.at(i + 1);
            if (next == QLatin1Char('/')) {
                inComment = true;
                ++i;
                continue;
            }
            if (next == QLatin1Char('*')) {
                *err = QStringLiteral("%1:%2: a /* block comment */ is present. This stripper "
                                      "handles // only and would leave the comment's text in the "
                                      "extracted body, so it refuses rather than guesses.")
                           .arg(what).arg(line);
                return QString();
            }
        }
        out.append(c);
    }

    if (!quote.isNull()) {
        *err = QStringLiteral("%1: string literal opened on line %2 is never closed")
                   .arg(what).arg(quoteLine);
        return QString();
    }
    return out;
}

// Returns the text between the `{` on the one line equal to `locator` and its
// matching `}`. Zero or two matches are both failures.
QString extractBlockBody(const QString &stripped, const QString &what,
                         const QString &locator, QString *err)
{
    QVector<int> starts;
    QVector<int> lineNumbers;
    int lineStart = 0;
    int lineNo = 1;
    for (int i = 0; i <= stripped.size(); ++i) {
        if (i == stripped.size() || stripped.at(i) == QLatin1Char('\n')) {
            const QString lineText = stripped.mid(lineStart, i - lineStart);
            if (lineText.trimmed() == locator) {
                starts.append(lineStart);
                lineNumbers.append(lineNo);
            }
            lineStart = i + 1;
            ++lineNo;
        }
    }

    if (starts.size() != 1) {
        QStringList where;
        for (int i = 0; i < lineNumbers.size(); ++i) {
            where.append(QString::number(lineNumbers.at(i)));
        }
        *err = QStringLiteral("%1: the locator \"%2\" matched %3 line(s)%4 -- it must match exactly "
                              "one. A subject this suite cannot find MUST NOT read as a pass: "
                              "either the binding moved (repoint the locator) or it is gone "
                              "(and AC-14.36 needs re-scoping).")
                   .arg(what, locator)
                   .arg(starts.size())
                   .arg(where.isEmpty() ? QString() : QStringLiteral(" (lines %1)").arg(where.join(QStringLiteral(", "))));
        return QString();
    }

    const int lineEnd = stripped.indexOf(QLatin1Char('\n'), starts.at(0));
    const int limit = (lineEnd < 0) ? stripped.size() : lineEnd;
    const int open = stripped.indexOf(QLatin1Char('{'), starts.at(0));
    if (open < 0 || open > limit) {
        *err = QStringLiteral("%1: the locator line %2 carries no '{'").arg(what).arg(lineNumbers.at(0));
        return QString();
    }

    int depth = 0;
    QChar quote;
    for (int i = open; i < stripped.size(); ++i) {
        const QChar c = stripped.at(i);
        if (!quote.isNull()) {
            if (c == QLatin1Char('\\')) {
                ++i;
                continue;
            }
            if (c == quote) {
                quote = QChar();
            }
            continue;
        }
        if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
            quote = c;
            continue;
        }
        if (c == QLatin1Char('{')) {
            ++depth;
        } else if (c == QLatin1Char('}')) {
            --depth;
            if (depth == 0) {
                return stripped.mid(open + 1, i - open - 1);
            }
        }
    }

    *err = QStringLiteral("%1: the block opened on line %2 is never closed -- brace matching ran "
                          "off the end of the file").arg(what).arg(lineNumbers.at(0));
    return QString();
}

QString qmlPath(const char *relative)
{
    return QStringLiteral(SAILTOILET_QML_DIR) + QString::fromLatin1(relative);
}

QString srcPath(const char *relative)
{
    return QStringLiteral(SAILTOILET_SRC_DIR) + QString::fromLatin1(relative);
}

// Reads a file, strips its // comments and extracts one brace-delimited
// block. Every failure is reported through `err`; none yields an empty body.
QString loadBlock(const QString &path, const QString &what, const QString &locator, QString *err)
{
    const QString text = readTextFile(path, err);
    if (!err->isEmpty()) {
        return QString();
    }
    const QString stripped = stripLineComments(text, what, err);
    if (!err->isEmpty()) {
        return QString();
    }
    const QString body = extractBlockBody(stripped, what, locator, err);
    if (!err->isEmpty()) {
        return QString();
    }
    if (body.trimmed().isEmpty()) {
        *err = QStringLiteral("%1: the extracted block is empty").arg(what);
        return QString();
    }
    return body;
}

// The evaluation sandbox: the stub globals the four bodies read.

class Sandbox
{
public:
    Sandbox() {}

    // Returns an empty string on success, else the reason.
    QString install()
    {
        QJSValue global = m_engine.globalObject();

        // qsTr() is the identity: the suite is about which source string an
        // arm returns, not about translation.
        const QJSValue tr = m_engine.evaluate(QStringLiteral("(function (s) { return s })"));
        if (tr.isError() || !tr.isCallable()) {
            return QStringLiteral("could not build the qsTr stub: %1").arg(tr.toString());
        }
        global.setProperty(QStringLiteral("qsTr"), tr);

        m_search = m_engine.newObject();
        for (int i = 0; i < kStateCount; ++i) {
            // The state names carry their real numbers, as QML sees them
            // through Q_ENUM.
            m_search.setProperty(QString::fromLatin1(kStates[i].name), kStates[i].value);
        }
        m_search.setProperty(QStringLiteral("state"), int(SearchController::Idle));
        m_search.setProperty(QStringLiteral("hasCentre"), true);
        m_search.setProperty(QStringLiteral("lastErrorText"), QString());

        // The ManualOutcome names on the same stub, with their real numbers.
        // No ManualOutcome name collides with a State name.
        for (int i = 0; i < kManualOutcomeCount; ++i) {
            m_search.setProperty(QString::fromLatin1(kManualOutcomes[i].name),
                                 kManualOutcomes[i].value);
        }
        m_search.setProperty(QStringLiteral("lastManualOutcome"),
                             int(SearchController::NoManualOutcome));

        global.setProperty(QStringLiteral("ToiletSearch"), m_search);

        m_model = m_engine.newObject();
        m_model.setProperty(QStringLiteral("count"), 0);
        m_model.setProperty(QStringLiteral("candidateCount"), 0);
        global.setProperty(QStringLiteral("ToiletModel"), m_model);

        return QString();
    }

    void setState(int v) { m_search.setProperty(QStringLiteral("state"), v); }
    void setLastManualOutcome(int v) { m_search.setProperty(QStringLiteral("lastManualOutcome"), v); }
    void setHasCentre(bool v) { m_search.setProperty(QStringLiteral("hasCentre"), v); }
    void setLastErrorText(const QString &v) { m_search.setProperty(QStringLiteral("lastErrorText"), v); }
    void setCount(int v) { m_model.setProperty(QStringLiteral("count"), v); }
    void setCandidateCount(int v) { m_model.setProperty(QStringLiteral("candidateCount"), v); }

    // MainPage's block reads page-scope names, which are plain globals here.
    void setGlobalBool(const char *name, bool v)
    {
        m_engine.globalObject().setProperty(QString::fromLatin1(name), v);
    }
    void setGlobalInt(const QString &name, int v)
    {
        m_engine.globalObject().setProperty(name, v);
    }

    QJSValue eval(const QString &body, const QString &what, QString *err)
    {
        const QString program = QStringLiteral("(function () {\n") + body + QStringLiteral("\n})()");
        const QJSValue v = m_engine.evaluate(program, what);
        if (v.isError()) {
            *err = QStringLiteral("%1: the extracted binding body did NOT evaluate: %2\n"
                                  "---- extracted text begins ----\n%3\n---- extracted text ends ----")
                       .arg(what, v.toString(), body);
        }
        return v;
    }

private:
    QJSEngine m_engine;
    QJSValue m_search;
    QJSValue m_model;
};

// Claims, as data.

enum Claim {
    NoClaim = 0,
    ClaimNoToilets,        // "the result set is empty for this centre/radius"
    ClaimSearchFailed,     // "a query was made and it failed"
    ClaimNotSearched,      // "nobody has asked the server"
    ClaimNoPosition,       // "the device has no position"
    ClaimNothingMatches    // "candidates exist and the filters removed them"
};

const char *claimName(Claim c)
{
    switch (c) {
    case NoClaim:             return "-";
    case ClaimNoToilets:      return "NO-TOILETS";
    case ClaimSearchFailed:   return "SEARCH-FAILED";
    case ClaimNotSearched:    return "NOT-SEARCHED";
    case ClaimNoPosition:     return "NO-POSITION";
    case ClaimNothingMatches: return "NOTHING-MATCHES";
    }
    return "?";
}

// The one state that earns each claim.
int claimEarnedBy(Claim c)
{
    switch (c) {
    case ClaimNoToilets:      return SearchController::Empty;
    case ClaimSearchFailed:   return SearchController::Error;
    case ClaimNotSearched:    return SearchController::NotSearched;
    case ClaimNoPosition:     return SearchController::NoPosition;
    // Ready is the only state in which candidates exist, so it is the only
    // one that can truthfully say the filters removed them.
    case ClaimNothingMatches: return SearchController::Ready;
    case NoClaim:             break;
    }
    return -1;
}

// The claim a sentence makes, for the two string surfaces. ("No position
// yet" is not a claim: it states the `!hasCentre` predicate.)
Claim claimForSentence(const QString &sentence)
{
    if (sentence == plain("No toilets found")) {
        return ClaimNoToilets;
    }
    if (sentence == plain("Search failed")) {
        return ClaimSearchFailed;
    }
    if (sentence == plain("Not searched yet")) {
        return ClaimNotSearched;
    }
    if (sentence == plain("No position")) {
        return ClaimNoPosition;
    }
    return NoClaim;
}

// The claim a MainPage placeholder kind makes; each kind shows one fixed
// EmptyState text:
//   kEmptyRadius  -> "No toilets within %1"
//   kError        -> "Could not search"
//   kNotSearched  -> "Not searched yet"
//   kNoPosition   -> "No position"
//   kEmptyFilters -> "Nothing matches: %1"
// All other kinds make no claim.
Claim claimForKind(const QString &kindName)
{
    if (kindName == QStringLiteral("kEmptyRadius")) {
        return ClaimNoToilets;
    }
    if (kindName == QStringLiteral("kError")) {
        return ClaimSearchFailed;
    }
    if (kindName == QStringLiteral("kNotSearched")) {
        return ClaimNotSearched;
    }
    if (kindName == QStringLiteral("kNoPosition")) {
        return ClaimNoPosition;
    }
    if (kindName == QStringLiteral("kEmptyFilters")) {
        return ClaimNothingMatches;
    }
    return NoClaim;
}

// Observations: one row of the census.

struct Observation
{
    Observation() : stateValue(-1), claim(NoClaim), isProbe(false) {}

    QString surface;      // "CoverPage.qml text"
    QString stateName;    // "Empty", or "<no such State value>" for the probe
    int stateValue;
    QString stubs;        // "hasCentre=true", "count=0 lastErrorText=\"\"", ...
    QString rendered;     // the produced string, or the kind's name
    Claim claim;
    bool isProbe;

    QString line() const
    {
        return QStringLiteral("  %1  %2 (%3)  %4  ->  \"%5\"  [%6]")
            .arg(surface, stateName)
            .arg(stateValue)
            .arg(stubs, rendered, QString::fromLatin1(claimName(claim)));
    }
};

struct Census
{
    QVector<Observation> obs;
    QString error;        // non-empty => the instrument failed, not the subject
};

// The rule itself, shared by the census test and the mutation tests so both
// run the same code.
QStringList unearnedClaims(const QVector<Observation> &obs)
{
    QStringList violations;
    for (int i = 0; i < obs.size(); ++i) {
        const Observation &o = obs.at(i);
        if (o.claim == NoClaim) {
            continue;
        }
        if (o.stateValue != claimEarnedBy(o.claim)) {
            violations.append(QStringLiteral("%1: state %2 (%3) produced \"%4\" -- that is the %5 "
                                             "claim, which only state %6 earns%7")
                                  .arg(o.surface, o.stateName)
                                  .arg(o.stateValue)
                                  .arg(o.rendered, QString::fromLatin1(claimName(o.claim)))
                                  .arg(claimEarnedBy(o.claim))
                                  .arg(o.isProbe
                                           ? QStringLiteral(" (and this is the TENTH-VALUE PROBE: "
                                                            "a state nobody has written an arm for "
                                                            "must never land on a claim)")
                                           : QStringLiteral(" [%1]").arg(o.stubs)));
        }
    }
    return violations;
}

void printCensus(const QString &title, const QVector<Observation> &obs)
{
    // Print the enumeration so a green run shows what each arm said.
    qDebug("%s", qPrintable(QStringLiteral("---- %1 (%2 rows) ----").arg(title).arg(obs.size())));
    for (int i = 0; i < obs.size(); ++i) {
        qDebug("%s", qPrintable(obs.at(i).line()));
    }
}

// The State enumerations. Each drives the real extracted body.

const char *kCoverWhat = "CoverPage.qml text";
const char *kMapWhat = "MapPage.qml message";
const char *kMainWhat = "MainPage.qml placeholderKind";
const char *kMapOutcomeWhat = "MapPage.qml outcomeText";   // the ManualOutcome surface

Census enumerateCover(const QString &body)
{
    Census out;
    Sandbox box;
    out.error = box.install();
    if (!out.error.isEmpty()) {
        return out;
    }

    for (int h = 0; h < 2; ++h) {
        const bool hasCentre = (h == 0);
        box.setHasCentre(hasCentre);
        for (int s = 0; s <= kStateCount; ++s) {
            const bool probe = (s == kStateCount);
            const int value = probe ? probeStateValue() : kStates[s].value;
            box.setState(value);

            QString err;
            const QJSValue v = box.eval(body, QString::fromLatin1(kCoverWhat), &err);
            if (!err.isEmpty()) {
                out.error = err;
                return out;
            }
            if (!v.isString()) {
                // A binding that falls off the end yields `undefined`; typed
                // here so it can never read as a pass.
                out.error = QStringLiteral("%1: state %2 produced a non-string (%3) -- the cover "
                                           "placeholder must always be a sentence")
                                .arg(QString::fromLatin1(kCoverWhat)).arg(value).arg(v.toString());
                return out;
            }

            Observation o;
            o.surface = QString::fromLatin1(kCoverWhat);
            o.stateName = probe ? QStringLiteral("<no such State value>")
                                : QString::fromLatin1(kStates[s].name);
            o.stateValue = value;
            o.stubs = QStringLiteral("hasCentre=%1").arg(hasCentre ? QStringLiteral("true")
                                                                   : QStringLiteral("false"));
            o.rendered = v.toString();
            o.claim = claimForSentence(o.rendered);
            o.isProbe = probe;
            out.obs.append(o);
        }
    }
    return out;
}

Census enumerateMap(const QString &body)
{
    Census out;
    Sandbox box;
    out.error = box.install();
    if (!out.error.isEmpty()) {
        return out;
    }

    const QString errorTexts[2] = { QString(), QStringLiteral("boom") };
    for (int e = 0; e < 2; ++e) {
        box.setLastErrorText(errorTexts[e]);
        for (int c = 0; c < 2; ++c) {
            box.setCount(c);
            for (int s = 0; s <= kStateCount; ++s) {
                const bool probe = (s == kStateCount);
                const int value = probe ? probeStateValue() : kStates[s].value;
                box.setState(value);

                QString err;
                const QJSValue v = box.eval(body, QString::fromLatin1(kMapWhat), &err);
                if (!err.isEmpty()) {
                    out.error = err;
                    return out;
                }
                if (!v.isString()) {
                    out.error = QStringLiteral("%1: state %2 produced a non-string (%3) -- "
                                               "SearchOutcomeNote's message must always be a "
                                               "string, including the empty one")
                                    .arg(QString::fromLatin1(kMapWhat)).arg(value).arg(v.toString());
                    return out;
                }

                Observation o;
                o.surface = QString::fromLatin1(kMapWhat);
                o.stateName = probe ? QStringLiteral("<no such State value>")
                                    : QString::fromLatin1(kStates[s].name);
                o.stateValue = value;
                o.stubs = QStringLiteral("count=%1 lastErrorText=\"%2\"").arg(c).arg(errorTexts[e]);
                o.rendered = v.toString();
                o.claim = claimForSentence(o.rendered);
                o.isProbe = probe;
                out.obs.append(o);
            }
        }
    }
    return out;
}

Census enumerateMain(const QString &body, const QMap<QString, int> &kinds)
{
    Census out;
    Sandbox box;
    out.error = box.install();
    if (!out.error.isEmpty()) {
        return out;
    }

    // The kind constants are parsed from MainPage.qml (parseKindConstants),
    // not written here, so a renumber moves both together.
    QMap<QString, int>::const_iterator k = kinds.constBegin();
    for (; k != kinds.constEnd(); ++k) {
        box.setGlobalInt(k.key(), k.value());
    }

    const int candidateCounts[2] = { 0, 3 };
    for (int r = 0; r < 2; ++r) {
        const bool hasRows = (r == 0);
        box.setGlobalBool("hasRows", hasRows);
        for (int cc = 0; cc < 2; ++cc) {
            box.setCandidateCount(candidateCounts[cc]);
            for (int s = 0; s <= kStateCount; ++s) {
                const bool probe = (s == kStateCount);
                const int value = probe ? probeStateValue() : kStates[s].value;
                box.setState(value);

                QString err;
                const QJSValue v = box.eval(body, QString::fromLatin1(kMainWhat), &err);
                if (!err.isEmpty()) {
                    out.error = err;
                    return out;
                }
                if (!v.isNumber()) {
                    out.error = QStringLiteral("%1: state %2 produced a non-number (%3) -- "
                                               "placeholderKind is an int and every EmptyState "
                                               "compares against it with ===")
                                    .arg(QString::fromLatin1(kMainWhat)).arg(value).arg(v.toString());
                    return out;
                }

                const int kind = v.toInt();
                QString kindName = QStringLiteral("<kind %1, named by no kX constant>").arg(kind);
                QMap<QString, int>::const_iterator it = kinds.constBegin();
                for (; it != kinds.constEnd(); ++it) {
                    if (it.value() == kind) {
                        kindName = it.key();
                        break;
                    }
                }

                Observation o;
                o.surface = QString::fromLatin1(kMainWhat);
                o.stateName = probe ? QStringLiteral("<no such State value>")
                                    : QString::fromLatin1(kStates[s].name);
                o.stateValue = value;
                o.stubs = QStringLiteral("hasRows=%1 candidateCount=%2")
                              .arg(hasRows ? QStringLiteral("true") : QStringLiteral("false"))
                              .arg(candidateCounts[cc]);
                o.rendered = kindName;
                o.claim = claimForKind(kindName);
                o.isProbe = probe;
                out.obs.append(o);
            }
        }
    }
    return out;
}

// Finds an observation by its coordinates. Returns false if the census has
// no such cell, which the caller treats as a failure.
bool observationFor(const QVector<Observation> &obs, int stateValue, const QString &stubs,
                    Observation *found)
{
    for (int i = 0; i < obs.size(); ++i) {
        if (obs.at(i).stateValue == stateValue && obs.at(i).stubs == stubs) {
            *found = obs.at(i);
            return true;
        }
    }
    return false;
}

// Surface 4: MapPage.qml's `outcomeText`, switching on ManualOutcome. Its own
// row type keeps it away from the State claim checker (the enums overlap
// numerically).

// The terminal statement. Not "" here: this note is an overlay on a map that
// is already drawing, and the sentence is true of every decline category. It
// is reachable only by an outcome no case label mentions.
QString mapOutcomeTerminalStatement()
{
    return plain("No new search was made.");
}

struct OutcomeObservation
{
    OutcomeObservation() : value(-1), isProbe(false) {}

    QString outcomeName;   // "ManualDeclinedCovered", or "<no such ManualOutcome value>"
    int value;
    QString rendered;
    bool isProbe;

    QString line() const
    {
        return QStringLiteral("  %1  %2 (%3)  ->  \"%4\"")
            .arg(QString::fromLatin1(kMapOutcomeWhat), outcomeName)
            .arg(value)
            .arg(rendered);
    }
};

struct OutcomeCensus
{
    QVector<OutcomeObservation> obs;
    QString error;        // non-empty => the instrument failed, not the subject
};

OutcomeCensus enumerateMapOutcome(const QString &body)
{
    OutcomeCensus out;
    Sandbox box;
    out.error = box.install();
    if (!out.error.isEmpty()) {
        return out;
    }

    // `outcomeText` reads ToiletSearch.lastManualOutcome and nothing else
    // (initTestCase checks the name is in the body), so there is one axis.
    for (int i = 0; i <= kManualOutcomeCount; ++i) {
        const bool probe = (i == kManualOutcomeCount);
        const int value = probe ? probeManualOutcomeValue() : kManualOutcomes[i].value;
        box.setLastManualOutcome(value);

        QString err;
        const QJSValue v = box.eval(body, QString::fromLatin1(kMapOutcomeWhat), &err);
        if (!err.isEmpty()) {
            out.error = err;
            return out;
        }
        if (!v.isString()) {
            // Same typed refusal as the State surfaces: a switch that lost
            // its terminal `return` would yield `undefined`, which would
            // otherwise be drawn as the text "undefined".
            out.error = QStringLiteral("%1: outcome %2 produced a non-string (%3) -- "
                                       "SearchOutcomeNote's outcomeText must always be a string, "
                                       "including the empty one")
                            .arg(QString::fromLatin1(kMapOutcomeWhat)).arg(value).arg(v.toString());
            return out;
        }

        OutcomeObservation o;
        o.outcomeName = probe ? QStringLiteral("<no such ManualOutcome value>")
                              : QString::fromLatin1(kManualOutcomes[i].name);
        o.value = value;
        o.rendered = v.toString();
        o.isProbe = probe;
        out.obs.append(o);
    }
    return out;
}

void printOutcomeCensus(const QString &title, const QVector<OutcomeObservation> &obs)
{
    qDebug("%s", qPrintable(QStringLiteral("---- %1 (%2 rows) ----").arg(title).arg(obs.size())));
    for (int i = 0; i < obs.size(); ++i) {
        qDebug("%s", qPrintable(obs.at(i).line()));
    }
}

// As observationFor(): a missing cell is a failure at the call site.
bool outcomeObservationFor(const QVector<OutcomeObservation> &obs, int value,
                           OutcomeObservation *found)
{
    for (int i = 0; i < obs.size(); ++i) {
        if (obs.at(i).value == value) {
            *found = obs.at(i);
            return true;
        }
    }
    return false;
}

// MainPage's kX constants, and SearchController::State's declaration, both
// parsed from source.

const char *kKindNames[] = {
    "kNone", "kStarting", "kAcquiring", "kNoPosition", "kSearching",
    "kEmptyRadius", "kEmptyFilters", "kNotSearched", "kError", "kUnmapped"
};
const int kKindCount = int(sizeof(kKindNames) / sizeof(kKindNames[0]));

QMap<QString, int> parseKindConstants(const QString &strippedMainPage, QString *err)
{
    QMap<QString, int> kinds;
    const QRegularExpression re(
        QStringLiteral("^\\s*readonly\\s+property\\s+int\\s+(k[A-Za-z0-9_]*)\\s*:\\s*(-?\\d+)\\s*$"));
    const QStringList lines = strippedMainPage.split(QLatin1Char('\n'));
    for (int i = 0; i < lines.size(); ++i) {
        const QRegularExpressionMatch m = re.match(lines.at(i));
        if (m.hasMatch()) {
            kinds.insert(m.captured(1), m.captured(2).toInt());
        }
    }

    QStringList missing;
    for (int i = 0; i < kKindCount; ++i) {
        if (!kinds.contains(QString::fromLatin1(kKindNames[i]))) {
            missing.append(QString::fromLatin1(kKindNames[i]));
        }
    }
    if (!missing.isEmpty()) {
        *err = QStringLiteral("MainPage.qml: no `readonly property int <name>: <n>` declaration "
                              "found for %1. The kind numbers are MainPage's own and are DERIVED "
                              "here rather than copied; if a name has changed, this census is "
                              "pointing at a page that no longer exists.")
                   .arg(missing.join(QStringLiteral(", ")));
    }
    return kinds;
}

struct Enumerator
{
    QString name;
    int value;
};

QVector<Enumerator> parseEnumDeclaration(const QString &path, const QString &enumName, QString *err)
{
    QVector<Enumerator> out;
    const QString text = readTextFile(path, err);
    if (!err->isEmpty()) {
        return out;
    }
    const QString what = QStringLiteral("SearchController.h %1").arg(enumName);
    const QString stripped = stripLineComments(text, what, err);
    if (!err->isEmpty()) {
        return out;
    }
    const QString body = extractBlockBody(stripped, what,
                                          QStringLiteral("enum %1 {").arg(enumName), err);
    if (!err->isEmpty()) {
        return out;
    }

    int previous = -1;
    const QStringList parts = body.split(QLatin1Char(','));
    for (int i = 0; i < parts.size(); ++i) {
        const QString piece = parts.at(i).trimmed();
        if (piece.isEmpty()) {
            continue;
        }
        Enumerator e;
        const int eq = piece.indexOf(QLatin1Char('='));
        if (eq < 0) {
            e.name = piece;
            e.value = previous + 1;
        } else {
            e.name = piece.left(eq).trimmed();
            bool ok = false;
            e.value = piece.mid(eq + 1).trimmed().toInt(&ok);
            if (!ok) {
                *err = QStringLiteral("%1: enumerator \"%2\" has an initialiser this parser cannot "
                                      "read; it must not be guessed").arg(what, piece);
                return QVector<Enumerator>();
            }
        }
        previous = e.value;
        out.append(e);
    }
    return out;
}

} // namespace

class tst_statecensus : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();

    void theStateEnumIsExactlyTheNineValuesThisCensusEnumerates();
    void coverPlaceholderProducesTheRightStringForEveryState();
    void mapMessageProducesTheRightStringForEveryState();
    void mainPlaceholderKindIsTotalAndEndsLoud();
    void noStateProducesASubstantiveClaimItHasNotEarned();
    void theCensusWouldGoRedOnBUG21();

    // ---- the ManualOutcome surface ----------------------------------------
    void theManualOutcomeEnumIsExactlyTheSevenValuesThisCensusEnumerates();
    void mapOutcomeTextProducesTheRightStringForEveryManualOutcome();
    void theCensusWouldGoRedOnARenamedQmlCaseLabel();

private:
    QString m_coverBody;
    QString m_mapBody;
    QString m_mainBody;
    QString m_mapOutcomeBody;
    QString m_coverFileText;   // the whole file, for the untouched-on-disk checks
    QString m_mapFileText;     // ditto
    QMap<QString, int> m_kinds;
    BakedPaths::Manifest m_subjects;   // what this run actually read, by content
};

// Preconditions for every test: a failure here fails the whole suite, so an
// unfindable subject cannot read as a pass.
void tst_statecensus::initTestCase()
{
    QString err;

    TST_INSTALL_WIRING_MESSAGE_HANDLER();

    // Assert the baked paths resolve into this tree before reading anything,
    // and record every subject file.
    TST_VERIFY_BAKED_DIR(SAILTOILET_QML_DIR, "qml");
    TST_VERIFY_BAKED_DIR(SAILTOILET_SRC_DIR, "src");
    TST_BAKED_RECORD(m_subjects, qmlPath("/cover/CoverPage.qml"));
    TST_BAKED_RECORD(m_subjects, qmlPath("/pages/MapPage.qml"));
    TST_BAKED_RECORD(m_subjects, qmlPath("/pages/MainPage.qml"));
    TST_BAKED_RECORD(m_subjects, srcPath("/search/SearchController.h"));

    m_coverFileText = readTextFile(qmlPath("/cover/CoverPage.qml"), &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    m_coverBody = loadBlock(qmlPath("/cover/CoverPage.qml"), QString::fromLatin1(kCoverWhat),
                            QStringLiteral("text: {"), &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QVERIFY2(m_coverBody.contains(QStringLiteral("ToiletSearch.state")),
             "the block extracted from CoverPage.qml does not switch on ToiletSearch.state, so "
             "the locator has landed on some other binding");

    m_mapFileText = readTextFile(qmlPath("/pages/MapPage.qml"), &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    m_mapBody = loadBlock(qmlPath("/pages/MapPage.qml"), QString::fromLatin1(kMapWhat),
                          QStringLiteral("message: {"), &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QVERIFY2(m_mapBody.contains(QStringLiteral("ToiletSearch.state")),
             "the block extracted from MapPage.qml does not switch on ToiletSearch.state, so the "
             "locator has landed on some other binding");

    // The second binding on this page, switching on ManualOutcome.
    m_mapOutcomeBody = loadBlock(qmlPath("/pages/MapPage.qml"),
                                 QString::fromLatin1(kMapOutcomeWhat),
                                 QStringLiteral("outcomeText: {"), &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QVERIFY2(m_mapOutcomeBody.contains(QStringLiteral("ToiletSearch.lastManualOutcome")),
             "the block extracted from MapPage.qml does not switch on "
             "ToiletSearch.lastManualOutcome, so the locator has landed on some other binding");

    m_mainBody = loadBlock(qmlPath("/pages/MainPage.qml"), QString::fromLatin1(kMainWhat),
                           QStringLiteral("readonly property int placeholderKind: {"), &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QVERIFY2(m_mainBody.contains(QStringLiteral("ToiletSearch.state")),
             "the block extracted from MainPage.qml does not switch on ToiletSearch.state, so the "
             "locator has landed on some other binding");

    // The kind constants come from the comment-stripped file, so a
    // commented-out declaration cannot supply one.
    const QString mainText = readTextFile(qmlPath("/pages/MainPage.qml"), &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    const QString mainStripped = stripLineComments(mainText, QStringLiteral("MainPage.qml"), &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    m_kinds = parseKindConstants(mainStripped, &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QVERIFY2(m_kinds.size() >= kKindCount,
             qPrintable(QStringLiteral("MainPage.qml declares %1 kX constants; this census needs "
                                       "the %2 it names").arg(m_kinds.size()).arg(kKindCount)));
}

// Re-reads all four subject files and fails if any changed during the run
// (for example a concurrent build).
void tst_statecensus::cleanupTestCase()
{
    TST_BAKED_VERIFY_UNCHANGED(m_subjects);
}

// An added State enumerator must fail this suite by name. A rename or
// deletion is already a build error, but an addition compiles and would
// leave the new value enumerated nowhere.
void tst_statecensus::theStateEnumIsExactlyTheNineValuesThisCensusEnumerates()
{
    QString err;
    const QVector<Enumerator> declared =
        parseEnumDeclaration(srcPath("/search/SearchController.h"), QStringLiteral("State"), &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));

    QStringList declaredNames;
    for (int i = 0; i < declared.size(); ++i) {
        declaredNames.append(QStringLiteral("%1=%2").arg(declared.at(i).name).arg(declared.at(i).value));
    }
    qDebug("%s", qPrintable(QStringLiteral("SearchController::State = { %1 }")
                                .arg(declaredNames.join(QStringLiteral(", ")))));

    QVERIFY2(declared.size() == kStateCount,
             qPrintable(QStringLiteral("SearchController::State declares %1 enumerators; this "
                                       "census enumerates %2 (%3). A value that no surface census "
                                       "covers is a surface arm nobody has checked -- add it to "
                                       "kStates and re-run, do not delete this assertion.")
                            .arg(declared.size()).arg(kStateCount)
                            .arg(declaredNames.join(QStringLiteral(", ")))));

    for (int i = 0; i < kStateCount; ++i) {
        QCOMPARE(declared.at(i).name, QString::fromLatin1(kStates[i].name));
        QVERIFY2(declared.at(i).value == kStates[i].value,
                 qPrintable(QStringLiteral("SearchController::State::%1 is declared as %2 but "
                                           "compiles to %3 -- the header parse and the #include "
                                           "disagree, so one of the two readings is wrong")
                                .arg(declared.at(i).name).arg(declared.at(i).value)
                                .arg(kStates[i].value)));
    }

    // The probe must not be a real State, or the probe assertions would test
    // a real state by accident.
    for (int i = 0; i < kStateCount; ++i) {
        QVERIFY2(kStates[i].value != probeStateValue(),
                 "the tenth-value probe collides with a real State value");
    }
}

// Surface 1: CoverPage.qml's placeholder text, against a written table.
void tst_statecensus::coverPlaceholderProducesTheRightStringForEveryState()
{
    const Census census = enumerateCover(m_coverBody);
    QVERIFY2(census.error.isEmpty(), qPrintable(census.error));
    printCensus(QStringLiteral("CoverPage.qml  text"), census.obs);

    struct Row
    {
        const char *state;
        QString withCentre;
        QString withoutCentre;
    };
    const Row table[] = {
        // Decided before the `!hasCentre` test, so the centre makes no
        // difference. These rows also catch a leading `if (!hasCentre)`
        // guard, which would turn "No position" into "No position yet".
        { "Idle",              withEllipsis("Starting"),              withEllipsis("Starting") },
        { "NoPosition",        plain("No position"),                  plain("No position") },
        { "AcquiringPosition", plain("No position yet"),              plain("No position yet") },
        // Decided after it: each tests the centre first.
        { "LoadingCache",      withEllipsis("Loading saved results"), plain("No position yet") },
        { "Querying",          withEllipsis("Searching"),             plain("No position yet") },
        { "NotSearched",       plain("Not searched yet"),             plain("No position yet") },
        { "Empty",             plain("No toilets found"),             plain("No position yet") },
        { "Error",             plain("Search failed"),                plain("No position yet") },
        // Ready has no case: this label shows only when there is no record,
        // and Ready means at least one candidate is on screen, so Ready here
        // falls to the terminal statement.
        { "Ready",             withEllipsis("Starting"),              withEllipsis("Starting") }
    };
    const int rows = int(sizeof(table) / sizeof(table[0]));
    QCOMPARE(rows, kStateCount);

    for (int i = 0; i < rows; ++i) {
        const int value = stateValue(table[i].state);
        QVERIFY2(value >= 0, table[i].state);
        for (int h = 0; h < 2; ++h) {
            const bool hasCentre = (h == 0);
            const QString stubs = QStringLiteral("hasCentre=%1")
                                      .arg(hasCentre ? QStringLiteral("true")
                                                     : QStringLiteral("false"));
            Observation o;
            QVERIFY2(observationFor(census.obs, value, stubs, &o),
                     qPrintable(QStringLiteral("the census has no cell for %1 with %2 -- the "
                                               "enumeration is not total")
                                    .arg(QString::fromLatin1(table[i].state), stubs)));
            const QString expected = hasCentre ? table[i].withCentre : table[i].withoutCentre;
            QVERIFY2(o.rendered == expected,
                     qPrintable(QStringLiteral("CoverPage %1 (%2) produced \"%3\", expected \"%4\" "
                                               "-- the cover's sentence for this state has changed; "
                                               "if that is deliberate, change this table too")
                                    .arg(QString::fromLatin1(table[i].state), stubs, o.rendered,
                                         expected)));
        }
    }

    // A State value no arm mentions must land on the terminal statement (a
    // state word, no claim), with or without a centre.
    for (int h = 0; h < 2; ++h) {
        const bool hasCentre = (h == 0);
        Observation o;
        const QString stubs = QStringLiteral("hasCentre=%1").arg(hasCentre ? QStringLiteral("true")
                                                                           : QStringLiteral("false"));
        QVERIFY2(observationFor(census.obs, probeStateValue(), stubs, &o), qPrintable(stubs));
        QVERIFY2(o.rendered == withEllipsis("Starting"),
                 qPrintable(QStringLiteral("CoverPage's terminal statement produced \"%1\" for a "
                                           "State value it has no arm for (%2). AC-14.36: the "
                                           "default must be LOUD and must never be a claim.")
                                .arg(o.rendered, stubs)));
    }
}

// Surface 2: qml/pages/MapPage.qml, SearchOutcomeNote's message.
void tst_statecensus::mapMessageProducesTheRightStringForEveryState()
{
    const Census census = enumerateMap(m_mapBody);
    QVERIFY2(census.error.isEmpty(), qPrintable(census.error));
    printCensus(QStringLiteral("MapPage.qml  message"), census.obs);

    struct Row
    {
        const char *state;
        QString whenEmpty;     // ToiletModel.count === 0
        QString whenPopulated; // ToiletModel.count > 0
    };
    // With lastErrorText == "". Ready, Empty and Error are deliberately
    // silent here (the markers, noMarkersLabel and the error text speak
    // instead); Querying shows "Searching…" because the map may be blank.
    const Row table[] = {
        { "Idle",              withEllipsis("Starting"),              withEllipsis("Starting") },
        { "AcquiringPosition", withEllipsis("Acquiring position"),    withEllipsis("Acquiring position") },
        { "NoPosition",        plain("No position"),                  plain("No position") },
        { "LoadingCache",      withEllipsis("Loading saved results"), withEllipsis("Loading saved results") },
        { "NotSearched",       plain("Not searched yet"),             plain("") },
        { "Querying",          withEllipsis("Searching"),             withEllipsis("Searching") },
        { "Ready",             plain(""),                             plain("") },
        { "Empty",             plain(""),                             plain("") },
        { "Error",             plain(""),                             plain("") }
    };
    const int rows = int(sizeof(table) / sizeof(table[0]));
    QCOMPARE(rows, kStateCount);

    for (int i = 0; i < rows; ++i) {
        const int value = stateValue(table[i].state);
        QVERIFY2(value >= 0, table[i].state);
        for (int c = 0; c < 2; ++c) {
            const QString stubs = QStringLiteral("count=%1 lastErrorText=\"\"").arg(c);
            Observation o;
            QVERIFY2(observationFor(census.obs, value, stubs, &o),
                     qPrintable(QStringLiteral("the census has no cell for %1 with %2")
                                    .arg(QString::fromLatin1(table[i].state), stubs)));
            const QString expected = (c == 0) ? table[i].whenEmpty : table[i].whenPopulated;
            QVERIFY2(o.rendered == expected,
                     qPrintable(QStringLiteral("MapPage %1 (%2) produced \"%3\", expected \"%4\"")
                                    .arg(QString::fromLatin1(table[i].state), stubs, o.rendered,
                                         expected)));
        }
    }

    // A live error text beats every state cell: it is the binding's first
    // statement, which is why Error's own arm is silent.
    for (int i = 0; i < kStateCount; ++i) {
        for (int c = 0; c < 2; ++c) {
            const QString stubs = QStringLiteral("count=%1 lastErrorText=\"boom\"").arg(c);
            Observation o;
            QVERIFY2(observationFor(census.obs, kStates[i].value, stubs, &o), qPrintable(stubs));
            QVERIFY2(o.rendered == QStringLiteral("boom"),
                     qPrintable(QStringLiteral("MapPage %1 (%2) produced \"%3\" while the "
                                               "controller had an error text -- the state cell must "
                                               "never override what the server told us")
                                    .arg(QString::fromLatin1(kStates[i].name), stubs, o.rendered)));
        }
    }

    // The probe: the terminal statement returns ToiletSearch.lastErrorText,
    // so it is the error text when there is one and empty otherwise.
    {
        Observation withText;
        QVERIFY2(observationFor(census.obs, probeStateValue(),
                                QStringLiteral("count=0 lastErrorText=\"boom\""), &withText),
                 "no probe cell with an error text");
        QVERIFY2(withText.rendered == QStringLiteral("boom"),
                 qPrintable(QStringLiteral("MapPage's terminal statement produced \"%1\" for an "
                                           "unknown State value while an error text was live")
                                .arg(withText.rendered)));

        Observation withoutText;
        QVERIFY2(observationFor(census.obs, probeStateValue(),
                                QStringLiteral("count=0 lastErrorText=\"\""), &withoutText),
                 "no probe cell without an error text");
        QVERIFY2(withoutText.rendered.isEmpty(),
                 qPrintable(QStringLiteral("MapPage's terminal statement produced \"%1\" for an "
                                           "unknown State value with no error text; it returns "
                                           "ToiletSearch.lastErrorText, so \"\" is what it must be")
                                .arg(withoutText.rendered)));
        QVERIFY2(claimForSentence(withoutText.rendered) == NoClaim,
                 "the map's terminal statement must never be a claim");
    }
}

// Surface 3: qml/pages/MainPage.qml, placeholderKind. The only one that ends
// in an explicit `default:` and returns a routing value, not a sentence.
void tst_statecensus::mainPlaceholderKindIsTotalAndEndsLoud()
{
    const Census census = enumerateMain(m_mainBody, m_kinds);
    QVERIFY2(census.error.isEmpty(), qPrintable(census.error));
    printCensus(QStringLiteral("MainPage.qml  placeholderKind"), census.obs);

    struct Row
    {
        const char *state;
        const char *noCandidates;   // candidateCount == 0
        const char *withCandidates; // candidateCount > 0
    };
    // hasRows == false. Only Ready splits on candidateCount: Ready with zero
    // candidates cannot happen normally, so it goes to the loud default
    // instead of drawing nothing.
    const Row table[] = {
        { "Idle",              "kStarting",    "kStarting" },
        { "AcquiringPosition", "kAcquiring",   "kAcquiring" },
        { "NoPosition",        "kNoPosition",  "kNoPosition" },
        { "LoadingCache",      "kSearching",   "kSearching" },
        { "Querying",          "kSearching",   "kSearching" },
        { "Ready",             "kUnmapped",    "kEmptyFilters" },
        { "Empty",             "kEmptyRadius", "kEmptyRadius" },
        { "NotSearched",       "kNotSearched", "kNotSearched" },
        { "Error",             "kError",       "kError" }
    };
    const int rows = int(sizeof(table) / sizeof(table[0]));
    QCOMPARE(rows, kStateCount);

    const int candidateCounts[2] = { 0, 3 };
    for (int i = 0; i < rows; ++i) {
        const int value = stateValue(table[i].state);
        QVERIFY2(value >= 0, table[i].state);
        for (int cc = 0; cc < 2; ++cc) {
            // Rows on screen: the list is the content, whatever the state.
            Observation withRows;
            const QString rowStubs = QStringLiteral("hasRows=true candidateCount=%1")
                                         .arg(candidateCounts[cc]);
            QVERIFY2(observationFor(census.obs, value, rowStubs, &withRows), qPrintable(rowStubs));
            QVERIFY2(withRows.rendered == QStringLiteral("kNone"),
                     qPrintable(QStringLiteral("MainPage %1 (%2) drew %3 with rows on screen -- a "
                                               "placeholder over a populated list is the AC-9.8 "
                                               "double-placeholder defect")
                                    .arg(QString::fromLatin1(table[i].state), rowStubs,
                                         withRows.rendered)));

            Observation noRows;
            const QString stubs = QStringLiteral("hasRows=false candidateCount=%1")
                                      .arg(candidateCounts[cc]);
            QVERIFY2(observationFor(census.obs, value, stubs, &noRows), qPrintable(stubs));
            const QString expected = QString::fromLatin1(cc == 0 ? table[i].noCandidates
                                                                 : table[i].withCandidates);
            QVERIFY2(noRows.rendered == expected,
                     qPrintable(QStringLiteral("MainPage %1 (%2) produced %3, expected %4")
                                    .arg(QString::fromLatin1(table[i].state), stubs, noRows.rendered,
                                         expected)));
        }
    }

    // The probe hits the `default:` arm, which shows "Unmapped state" on the
    // device instead of a blank list, and must never be a claim.
    for (int cc = 0; cc < 2; ++cc) {
        Observation o;
        const QString stubs = QStringLiteral("hasRows=false candidateCount=%1").arg(candidateCounts[cc]);
        QVERIFY2(observationFor(census.obs, probeStateValue(), stubs, &o), qPrintable(stubs));
        QVERIFY2(o.rendered == QStringLiteral("kUnmapped"),
                 qPrintable(QStringLiteral("MainPage's default: arm produced %1 for a State value "
                                           "it has no case for (%2)").arg(o.rendered, stubs)));
        QVERIFY2(claimForKind(o.rendered) == NoClaim,
                 "kUnmapped must carry no claim -- it is the loud terminal kind");
    }
}

// Over all three State surfaces at once: no state produces a substantive
// claim it has not earned. The enumerations are recomputed here so this
// test fails on a broken extraction rather than checking an empty list.
void tst_statecensus::noStateProducesASubstantiveClaimItHasNotEarned()
{
    QVector<Observation> all;

    const Census cover = enumerateCover(m_coverBody);
    QVERIFY2(cover.error.isEmpty(), qPrintable(cover.error));
    all += cover.obs;

    const Census map = enumerateMap(m_mapBody);
    QVERIFY2(map.error.isEmpty(), qPrintable(map.error));
    all += map.obs;

    const Census main = enumerateMain(m_mainBody, m_kinds);
    QVERIFY2(main.error.isEmpty(), qPrintable(main.error));
    all += main.obs;

    const QStringList violations = unearnedClaims(all);
    QVERIFY2(violations.isEmpty(),
             qPrintable(QStringLiteral("AC-14.36: %1 surface cell(s) make a claim the state has "
                                       "not earned:\n  %2")
                            .arg(violations.size())
                            .arg(violations.join(QStringLiteral("\n  ")))));

    // Non-vacuity: the census must actually contain each claim, made by the
    // state that earns it.
    int claimsSeen = 0;
    QSet<int> earnersSeen;
    for (int i = 0; i < all.size(); ++i) {
        if (all.at(i).claim != NoClaim) {
            ++claimsSeen;
            earnersSeen.insert(int(all.at(i).claim));
        }
    }
    QVERIFY2(claimsSeen > 0, "no cell in the whole census makes any claim at all -- the claim "
                             "table has drifted off the app's vocabulary and this test is empty");
    QVERIFY2(earnersSeen.contains(int(ClaimNoToilets)),
             "nothing in the census says \"No toilets found\" / draws kEmptyRadius; BUG-21's "
             "subject has left the app and this instrument no longer watches it");
    QVERIFY2(earnersSeen.contains(int(ClaimSearchFailed)), "no failure claim in the census");
    QVERIFY2(earnersSeen.contains(int(ClaimNotSearched)), "no not-searched claim in the census");
    QVERIFY2(earnersSeen.contains(int(ClaimNoPosition)), "no no-position claim in the census");
    QVERIFY2(earnersSeen.contains(int(ClaimNothingMatches)),
             "no filters-removed-everything claim in the census");
    qDebug("%s", qPrintable(QStringLiteral("AC-14.36: %1 cells over three surfaces, %2 of them "
                                           "claims, 0 unearned")
                                .arg(all.size()).arg(claimsSeen)));

    // The probe, separately: a State value with no arm must produce no claim
    // on any surface.
    int probes = 0;
    for (int i = 0; i < all.size(); ++i) {
        const Observation &o = all.at(i);
        if (!o.isProbe) {
            continue;
        }
        ++probes;
        QVERIFY2(o.claim == NoClaim,
                 qPrintable(QStringLiteral("%1: an unknown State value (%2, %3) produced \"%4\", "
                                           "which is the %5 claim. A tenth State value must land "
                                           "on a loud terminal statement, never on a plausible "
                                           "false answer.")
                                .arg(o.surface).arg(o.stateValue)
                                .arg(o.stubs, o.rendered, QString::fromLatin1(claimName(o.claim)))));
    }
    QVERIFY2(probes >= 6, "the tenth-value probe is missing from at least one surface");
}

// Non-vacuity: CoverPage's LoadingCache arm is made to say "No toilets
// found" (in memory only) and the census checker must reject it.
void tst_statecensus::theCensusWouldGoRedOnBUG21()
{
    const QString honest = withEllipsis("Loading saved results");
    const QString bug21 = plain("No toilets found");

    QVERIFY2(m_coverBody.contains(honest),
             qPrintable(QStringLiteral("CoverPage's LoadingCache arm no longer contains \"%1\", so "
                                       "this mutation is no longer BUG-21 instance 1 and this "
                                       "non-vacuity proof has gone stale")
                            .arg(honest)));
    // Exactly one occurrence, so the replacement changes one arm only.
    QCOMPARE(m_coverBody.count(honest), 1);

    QString mutated = m_coverBody;
    mutated.replace(honest, bug21);
    QVERIFY2(mutated != m_coverBody, "the mutation changed nothing");

    const Census census = enumerateCover(mutated);
    QVERIFY2(census.error.isEmpty(), qPrintable(census.error));

    // (i) The mutation took: LoadingCache now claims the result set is
    // empty, with a centre, having asked nobody.
    Observation o;
    QVERIFY2(observationFor(census.obs, int(SearchController::LoadingCache),
                            QStringLiteral("hasCentre=true"), &o),
             "the mutated census has no LoadingCache cell");
    QCOMPARE(o.rendered, bug21);

    // (ii) The same checker the census test uses rejects it.
    const QStringList violations = unearnedClaims(census.obs);
    QVERIFY2(!violations.isEmpty(),
             "BUG-21 instance 1 was re-applied to the cover binding and the earned-claim checker "
             "did NOT reject it. This suite can no longer fail, which makes every other assertion "
             "in it worthless.");

    bool namesLoadingCache = false;
    for (int i = 0; i < violations.size(); ++i) {
        if (violations.at(i).contains(QStringLiteral("LoadingCache"))) {
            namesLoadingCache = true;
        }
    }
    QVERIFY2(namesLoadingCache,
             qPrintable(QStringLiteral("the checker rejected the mutated cover, but not for "
                                       "LoadingCache: %1").arg(violations.join(QStringLiteral("; ")))));
    qDebug("%s", qPrintable(QStringLiteral("BUG-21 mutation rejected, %1 violation(s); first: %2")
                                .arg(violations.size()).arg(violations.first())));

    // The file on disk is untouched: re-read it and compare with what
    // initTestCase() read.
    QString err;
    const QString onDisk = readTextFile(qmlPath("/cover/CoverPage.qml"), &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QVERIFY2(onDisk == m_coverFileText,
             "qml/cover/CoverPage.qml differs from what this suite read at startup -- the "
             "mutation must happen on a COPY IN MEMORY and never on the file");
    QVERIFY2(onDisk.contains(honest),
             "qml/cover/CoverPage.qml no longer contains the honest LoadingCache sentence");
}

// The ManualOutcome surface: a case label naming no real enumerator would
// fall to "No new search was made.", even after a successful search.

// An added ManualOutcome enumerator must fail this suite by name: an addition
// compiles, and would leave the new value with no QML arm and no row in the
// table below.
void tst_statecensus::theManualOutcomeEnumIsExactlyTheSevenValuesThisCensusEnumerates()
{
    QString err;
    const QVector<Enumerator> declared =
        parseEnumDeclaration(srcPath("/search/SearchController.h"),
                             QStringLiteral("ManualOutcome"), &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));

    QStringList declaredNames;
    for (int i = 0; i < declared.size(); ++i) {
        declaredNames.append(QStringLiteral("%1=%2").arg(declared.at(i).name).arg(declared.at(i).value));
    }
    qDebug("%s", qPrintable(QStringLiteral("SearchController::ManualOutcome = { %1 }")
                                .arg(declaredNames.join(QStringLiteral(", ")))));

    QVERIFY2(declared.size() == kManualOutcomeCount,
             qPrintable(QStringLiteral("SearchController::ManualOutcome declares %1 enumerators; "
                                       "this census enumerates %2 (%3). A value with no arm in "
                                       "MapPage.qml's outcomeText falls to the terminal statement "
                                       "-- add it to kManualOutcomes AND to the written table, "
                                       "and check the QML has an arm for it; do not delete this "
                                       "assertion.")
                            .arg(declared.size()).arg(kManualOutcomeCount)
                            .arg(declaredNames.join(QStringLiteral(", ")))));

    for (int i = 0; i < kManualOutcomeCount; ++i) {
        QCOMPARE(declared.at(i).name, QString::fromLatin1(kManualOutcomes[i].name));
        QVERIFY2(declared.at(i).value == kManualOutcomes[i].value,
                 qPrintable(QStringLiteral("SearchController::ManualOutcome::%1 is declared as %2 "
                                           "but compiles to %3 -- the header parse and the "
                                           "#include disagree, so one of the two readings is wrong")
                                .arg(declared.at(i).name).arg(declared.at(i).value)
                                .arg(kManualOutcomes[i].value)));
    }

    // The probe must not be a real ManualOutcome.
    for (int i = 0; i < kManualOutcomeCount; ++i) {
        QVERIFY2(kManualOutcomes[i].value != probeManualOutcomeValue(),
                 "the eighth-value probe collides with a real ManualOutcome value");
    }
}

// Surface 4: MapPage.qml's outcomeText, against a written table. Four
// outcomes are deliberately silent, and the two coverage outcomes share one
// sentence.
void tst_statecensus::mapOutcomeTextProducesTheRightStringForEveryManualOutcome()
{
    const OutcomeCensus census = enumerateMapOutcome(m_mapOutcomeBody);
    QVERIFY2(census.error.isEmpty(), qPrintable(census.error));
    printOutcomeCensus(QStringLiteral("MapPage.qml  outcomeText"), census.obs);

    const QString covered =
        plain("No new search was made. Recent results for this area are already saved. Pull down and tap Refresh to search again.");
    const QString floor =
        plain("No new search was made. The app waits a few seconds between searches.");

    struct Row
    {
        const char *outcome;
        QString text;
    };
    const Row table[] = {
        { "NoManualOutcome",                plain("") },
        { "ManualIssued",                   plain("") },
        { "ManualDeclinedCovered",          covered },
        { "ManualDeclinedAnsweredRecently", covered },
        { "ManualDeclinedFloor",            floor },
        { "ManualDeclinedPause",            plain("") },
        { "ManualDeclinedBusy",             plain("") }
    };
    const int rows = int(sizeof(table) / sizeof(table[0]));
    QCOMPARE(rows, kManualOutcomeCount);

    // Mismatches are collected, because how many rows moved is itself the
    // diagnosis: all of them moving at once has a single cause.
    QStringList mismatches;
    for (int i = 0; i < rows; ++i) {
        const int value = manualOutcomeValue(table[i].outcome);
        QVERIFY2(value >= 0, table[i].outcome);
        OutcomeObservation o;
        QVERIFY2(outcomeObservationFor(census.obs, value, &o),
                 qPrintable(QStringLiteral("the census has no cell for %1 -- the enumeration is "
                                           "not total").arg(QString::fromLatin1(table[i].outcome))));
        if (o.rendered != table[i].text) {
            mismatches.append(QStringLiteral("%1 (%2) produced \"%3\", expected \"%4\"")
                                  .arg(QString::fromLatin1(table[i].outcome))
                                  .arg(value)
                                  .arg(o.rendered, table[i].text));
        }
    }

    const QString diagnosis = (mismatches.size() == rows)
        ? QStringLiteral("EVERY ROW MOVED AT ONCE, AND THAT HAS ONE CAUSE: a "
                         "`case ToiletSearch.<Enumerator>:` label in that binding -- or the "
                         "`ToiletSearch.lastManualOutcome` it switches on -- NO LONGER NAMES A "
                         "REAL ENUMERATOR. In QML that is not an error, it is `undefined`; no "
                         "case matches any value and THE TERMINAL STATEMENT IS NOW RENDERING "
                         "PERMANENTLY, INCLUDING AFTER EVERY SUCCESSFUL SEARCH, where the "
                         "correct output is \"\". The app would tell the user \"No new search "
                         "was made.\" immediately after making one.")
        : QStringLiteral("If these sentences changed deliberately, change this table in the SAME "
                         "commit -- a table that still encodes the old wording is a test "
                         "asserting the deleted behaviour.");
    QVERIFY2(mismatches.isEmpty(),
             qPrintable(QStringLiteral("%1 of %2 MapPage.qml outcomeText arm(s) produced the wrong "
                                       "sentence:\n  %3\n%4")
                            .arg(mismatches.size()).arg(rows)
                            .arg(mismatches.join(QStringLiteral("\n  ")), diagnosis)));

    // The probe ("a C++ value was added with no QML arm") must land on the
    // terminal statement, and no real enumerator may render it.
    OutcomeObservation probe;
    QVERIFY2(outcomeObservationFor(census.obs, probeManualOutcomeValue(), &probe),
             "the census has no cell for the eighth-value probe");
    QVERIFY2(probe.rendered == mapOutcomeTerminalStatement(),
             qPrintable(QStringLiteral("MapPage's outcomeText terminal statement produced \"%1\" "
                                       "for a ManualOutcome value it has no arm for (%2)")
                            .arg(probe.rendered).arg(probe.value)));
    for (int i = 0; i < rows; ++i) {
        QVERIFY2(table[i].text != mapOutcomeTerminalStatement(),
                 qPrintable(QStringLiteral("the written table gives %1 the TERMINAL statement. "
                                           "That statement must be reachable only by a value no "
                                           "case label mentions, or the probe above proves "
                                           "nothing.").arg(QString::fromLatin1(table[i].outcome))));
    }
}

// Non-vacuity for the ManualOutcome surface: (a) one case label renamed moves
// one row; (b) the switch discriminant renamed moves every row. Both are
// applied in memory; the file on disk is checked untouched.
void tst_statecensus::theCensusWouldGoRedOnARenamedQmlCaseLabel()
{
    const QString terminal = mapOutcomeTerminalStatement();
    const QString covered =
        plain("No new search was made. Recent results for this area are already saved. Pull down and tap Refresh to search again.");

    // ---- (a) one case label that names no enumerator ----------------------
    const QString label = QStringLiteral("ToiletSearch.ManualDeclinedCovered:");
    QVERIFY2(m_mapOutcomeBody.contains(label),
             qPrintable(QStringLiteral("outcomeText no longer carries a `case %1` label, so this "
                                       "mutation is no longer the C4 defect and this non-vacuity "
                                       "proof has gone stale").arg(label)));
    // Exactly one occurrence. The trailing colon keeps this from matching a
    // longer enumerator name.
    QCOMPARE(m_mapOutcomeBody.count(label), 1);

    QString oneLabel = m_mapOutcomeBody;
    oneLabel.replace(label, QStringLiteral("ToiletSearch.ManualDeclinedCoveredArea:"));
    QVERIFY2(oneLabel != m_mapOutcomeBody, "the mutation changed nothing");

    const OutcomeCensus mutatedOne = enumerateMapOutcome(oneLabel);
    QVERIFY2(mutatedOne.error.isEmpty(), qPrintable(mutatedOne.error));

    OutcomeObservation coveredCell;
    QVERIFY2(outcomeObservationFor(mutatedOne.obs,
                                   int(SearchController::ManualDeclinedCovered), &coveredCell),
             "the mutated census has no ManualDeclinedCovered cell");
    QVERIFY2(coveredCell.rendered == terminal,
             qPrintable(QStringLiteral("a case label that names NO enumerator left the coverage "
                                       "arm producing \"%1\". It must fall to the terminal "
                                       "statement -- if it does not, this suite cannot see the "
                                       "defect it was built for and every green run of it means "
                                       "nothing.").arg(coveredCell.rendered)));

    // ...and only that row moved. ManualDeclinedAnsweredRecently shares the
    // arm's body through its own stacked label, so it is untouched, which is
    // why (b) is needed too.
    OutcomeObservation answeredCell;
    QVERIFY2(outcomeObservationFor(mutatedOne.obs,
                                   int(SearchController::ManualDeclinedAnsweredRecently),
                                   &answeredCell),
             "the mutated census has no ManualDeclinedAnsweredRecently cell");
    QCOMPARE(answeredCell.rendered, covered);

    // ---- (b) the discriminant renamed: every row at once -------------------
    const QString discriminant = QStringLiteral("ToiletSearch.lastManualOutcome");
    QCOMPARE(m_mapOutcomeBody.count(discriminant), 1);
    QString allRows = m_mapOutcomeBody;
    allRows.replace(discriminant, QStringLiteral("ToiletSearch.lastManualOucome"));   // a typo

    const OutcomeCensus mutatedAll = enumerateMapOutcome(allRows);
    QVERIFY2(mutatedAll.error.isEmpty(), qPrintable(mutatedAll.error));
    QCOMPARE(mutatedAll.obs.size(), kManualOutcomeCount + 1);
    for (int i = 0; i < mutatedAll.obs.size(); ++i) {
        QVERIFY2(mutatedAll.obs.at(i).rendered == terminal,
                 qPrintable(QStringLiteral("with the binding switching on a name that resolves to "
                                           "`undefined`, %1 produced \"%2\"; every value must fall "
                                           "to the terminal statement")
                                .arg(mutatedAll.obs.at(i).outcomeName,
                                     mutatedAll.obs.at(i).rendered)));
    }
    // The key case: the arm for a search that succeeded now says no search
    // was made.
    OutcomeObservation issuedCell;
    QVERIFY2(outcomeObservationFor(mutatedAll.obs, int(SearchController::ManualIssued),
                                   &issuedCell),
             "the mutated census has no ManualIssued cell");
    QVERIFY2(issuedCell.rendered == terminal && !issuedCell.rendered.isEmpty(),
             "ManualIssued must render \"\" on a healthy binding and the terminal statement on a "
             "broken one; this suite exists because nothing else in the tree can tell those apart");
    qDebug("%s", qPrintable(QStringLiteral("C4: one renamed label moved 1 row; a renamed "
                                           "discriminant moved all %1, ManualIssued included "
                                           "(\"%2\")")
                                .arg(mutatedAll.obs.size()).arg(terminal)));

    // The file on disk is untouched.
    QString err;
    const QString onDisk = readTextFile(qmlPath("/pages/MapPage.qml"), &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QVERIFY2(onDisk == m_mapFileText,
             "qml/pages/MapPage.qml differs from what this suite read at startup -- the mutation "
             "must happen on a COPY IN MEMORY and never on the file");
}

QTEST_MAIN(tst_statecensus)
#include "tst_statecensus.moc"
