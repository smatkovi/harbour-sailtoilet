#include "OpeningHours.h"

// Deliberately no <QRegularExpression>: the tokenizer below is a
// hand-written single forward pass, so no input can make it run
// super-linearly.

namespace {

enum TokType {
    TokWeekday,   // value = 0..6, Monday = 0
    TokPH,        // public holiday selector: parses, contributes no day
    TokTime,      // value = minutes since midnight, 0..1440
    TokDash,
    TokComma,
    TokSemi,
    TokOff,       // "off" | "closed"
    TokAlways,    // "24/7"
    TokComment    // a quoted string
};

struct Token {
    quint8 type;
    qint32 value;
    Token() : type(0), value(0) {}
    Token(TokType t, qint32 v = 0) : type(quint8(t)), value(v) {}
};

inline bool isSpace(QChar c) { return c == QLatin1Char(' ') || c == QLatin1Char('\t'); }
inline bool isAlpha(QChar c)
{
    const ushort u = c.unicode();
    return (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z');
}
inline bool isDigit(QChar c)
{
    const ushort u = c.unicode();
    return u >= '0' && u <= '9';
}

// -1 when the word is not a keyword of the supported subset.
// Returns a TokType through *type and the weekday index through *value.
bool keywordToken(const QString &word, TokType *type, qint32 *value)
{
    // Only the exact keywords of the supported subset are accepted. Anything
    // else (sunrise, sunset, dawn, dusk, month names, SH, easter, open,
    // unknown, week, ...) deliberately falls through to "unsupported".
    static const char *const kDays[7] = { "mo", "tu", "we", "th", "fr", "sa", "su" };
    for (int i = 0; i < 7; ++i) {
        if (word == QLatin1String(kDays[i])) {
            *type = TokWeekday;
            *value = i;
            return true;
        }
    }
    if (word == QLatin1String("ph")) { *type = TokPH; *value = 0; return true; }
    if (word == QLatin1String("off") || word == QLatin1String("closed")) {
        *type = TokOff; *value = 0; return true;
    }
    return false;
}

// One forward pass. Returns false on the first unsupported construct; the
// caller then reports parsed=false for the whole string.
bool tokenize(const QString &s, QVector<Token> *out)
{
    const int n = s.size();
    int i = 0;
    while (i < n) {
        const QChar c = s.at(i);

        if (isSpace(c)) { ++i; continue; }

        if (out->size() >= OpeningHours::kMaxTokensTotal) {
            return false;                       // total-token cap
        }

        if (c == QLatin1Char('-')) { out->append(Token(TokDash)); ++i; continue; }
        if (c == QLatin1Char(',')) { out->append(Token(TokComma)); ++i; continue; }
        if (c == QLatin1Char(';')) { out->append(Token(TokSemi)); ++i; continue; }

        if (c == QLatin1Char('"')) {
            // Quoted comment. An unmatched quote is a parse failure, never
            // a "read to end of string" (that is how a truncated hostile
            // value would otherwise swallow the rest of the rule).
            int j = i + 1;
            while (j < n && s.at(j) != QLatin1Char('"')) {
                ++j;
            }
            if (j >= n) {
                return false;
            }
            out->append(Token(TokComment));
            i = j + 1;
            continue;
        }

        if (isAlpha(c)) {
            int j = i;
            while (j < n && isAlpha(s.at(j))) {
                ++j;
            }
            if (j - i > 8) {                    // no subset keyword is longer
                return false;
            }
            const QString word = s.mid(i, j - i).toLower();
            TokType t = TokOff;
            qint32 v = 0;
            if (!keywordToken(word, &t, &v)) {
                return false;
            }
            out->append(Token(t, v));
            i = j;
            continue;
        }

        if (isDigit(c)) {
            int j = i;
            while (j < n && isDigit(s.at(j))) {
                ++j;
            }
            const int digits = j - i;
            if (digits > 2) {
                return false;                   // years, "2026", "1234" ...
            }
            const int first = s.mid(i, digits).toInt();

            if (j < n && s.at(j) == QLatin1Char('/')) {
                // The only '/' construct in the subset is 24/7.
                if (first != 24 || j + 1 >= n || s.at(j + 1) != QLatin1Char('7')) {
                    return false;
                }
                // Guard against 24/70 and friends.
                if (j + 2 < n && isDigit(s.at(j + 2))) {
                    return false;
                }
                out->append(Token(TokAlways));
                i = j + 2;
                continue;
            }

            if (j >= n || s.at(j) != QLatin1Char(':')) {
                return false;                   // a bare number is not in the subset
            }
            // HH:MM — exactly two minute digits.
            const int mStart = j + 1;
            if (mStart + 1 >= n || !isDigit(s.at(mStart)) || !isDigit(s.at(mStart + 1))) {
                return false;
            }
            if (mStart + 2 < n && isDigit(s.at(mStart + 2))) {
                return false;                   // HH:MMM
            }
            const int minute = s.mid(mStart, 2).toInt();
            if (first > 24 || minute > 59 || (first == 24 && minute != 0)) {
                return false;                   // 25:00 (next-day form) unsupported
            }
            out->append(Token(TokTime, first * 60 + minute));
            i = mStart + 2;
            continue;
        }

        // '|' (fallback), '+' (open-ended), '.', '/', ':' out of place,
        // any non-ASCII byte: outside the subset.
        return false;
    }
    return true;
}

// Mask for a weekday range, wrapping through Sunday (Fr-Mo is legal).
quint8 rangeMask(int from, int to)
{
    quint8 mask = 0;
    int d = from;
    for (int guard = 0; guard < 7; ++guard) {
        mask |= quint8(1 << d);
        if (d == to) {
            break;
        }
        d = (d + 1) % 7;
    }
    return mask;
}

// Parses tokens [begin, end) as one rule. Returns false on any deviation.
bool parseRule(const QVector<Token> &tk, int begin, int end, OpeningHours::Rule *rule)
{
    if (end - begin > OpeningHours::kMaxTokensPerRule) {
        return false;                           // per-rule token cap
    }
    if (begin >= end) {
        return false;                           // an empty rule is malformed
    }

    int i = begin;

    // ---- 24/7 ---------------------------------------------------------
    if (tk.at(i).type == TokAlways) {
        ++i;
        if (i < end && tk.at(i).type == TokComment) {
            ++i;
        }
        if (i != end) {
            return false;
        }
        rule->days = OpeningHours::AllDays;
        rule->closed = false;
        OpeningHours::TimeRange all;
        all.startMin = 0;
        all.endMin = 1440;
        rule->ranges.append(all);
        return true;
    }

    // ---- weekday selector (optional) ----------------------------------
    quint8 days = 0;
    bool haveSelector = false;
    while (i < end && (tk.at(i).type == TokWeekday || tk.at(i).type == TokPH)) {
        haveSelector = true;
        if (tk.at(i).type == TokPH) {
            // PH parses but is never evaluated as a day: it adds
            // no bits, so "PH off" is a well-formed rule that does nothing.
            ++i;
        } else {
            const int from = tk.at(i).value;
            ++i;
            if (i < end && tk.at(i).type == TokDash) {
                ++i;
                if (i >= end || tk.at(i).type != TokWeekday) {
                    return false;
                }
                days |= rangeMask(from, tk.at(i).value);
                ++i;
            } else {
                days |= quint8(1 << from);
            }
        }
        if (i < end && tk.at(i).type == TokComma) {
            ++i;
            if (i >= end || (tk.at(i).type != TokWeekday && tk.at(i).type != TokPH)) {
                return false;                   // dangling comma in the selector
            }
            continue;
        }
        break;
    }
    // A rule with no weekday selector applies to every day.
    rule->days = haveSelector ? days : quint8(OpeningHours::AllDays);

    // ---- value --------------------------------------------------------
    if (i >= end) {
        return false;                           // bare selector, no value
    }

    if (tk.at(i).type == TokOff) {
        rule->closed = true;
        ++i;
    } else if (tk.at(i).type == TokTime) {
        rule->closed = false;
        for (;;) {
            if (i >= end || tk.at(i).type != TokTime) {
                return false;
            }
            const qint32 start = tk.at(i).value;
            ++i;
            if (i >= end || tk.at(i).type != TokDash) {
                return false;                   // open-ended "08:00+" etc.
            }
            ++i;
            if (i >= end || tk.at(i).type != TokTime) {
                return false;
            }
            qint32 stop = tk.at(i).value;
            ++i;

            if (start >= 1440) {
                return false;                   // 24:00 cannot start a range
            }
            if (stop == start) {
                return false;                   // ambiguous; not in the subset
            }
            if (stop < start) {
                stop += 1440;                   // overnight: 22:00-02:00
            }
            if (rule->ranges.size() >= OpeningHours::kMaxRangesPerRule) {
                return false;                   // per-rule range cap
            }
            OpeningHours::TimeRange r;
            r.startMin = start;
            r.endMin = stop;
            rule->ranges.append(r);

            if (i < end && tk.at(i).type == TokComma) {
                ++i;
                continue;
            }
            break;
        }
    } else {
        return false;
    }

    // ---- optional trailing comment ------------------------------------
    if (i < end && tk.at(i).type == TokComment) {
        ++i;
    }
    return i == end;
}

const OpeningHours::Rule *lastRuleForDay(const OpeningHours::RuleSet &rs, int dayIdx)
{
    // Later rules override earlier ones for the days they mention.
    for (int i = rs.rules.size() - 1; i >= 0; --i) {
        if (rs.rules.at(i).days & quint8(1 << dayIdx)) {
            return &rs.rules.at(i);
        }
    }
    return nullptr;
}

} // namespace

// Out-of-line definitions for the caps (see QueryPolicy.cpp).
const int OpeningHours::kMaxInputChars;
const int OpeningHours::kMaxRules;
const int OpeningHours::kMaxRangesPerRule;
const int OpeningHours::kMaxTokensPerRule;
const int OpeningHours::kMaxTokensTotal;

OpeningHours::OpeningHours()
{
}

void OpeningHours::registerMetaTypes()
{
    qRegisterMetaType<OpeningHours::RuleSet>("OpeningHours::RuleSet");
    qRegisterMetaType<QVector<OpeningHours::RuleSet> >("QVector<OpeningHours::RuleSet>");
}

OpeningHours::RuleSet OpeningHours::parse(const QString &raw)
{
    RuleSet rs;                                  // parsed = false by default

    // Length cap first, before a single character is examined. TextSanitizer
    // already caps tag values, but this class must not depend on that.
    if (raw.isEmpty() || raw.size() > kMaxInputChars) {
        return rs;
    }

    QVector<Token> tk;
    tk.reserve(qMin(raw.size(), kMaxTokensTotal));   // allocation ~ token count
    if (!tokenize(raw, &tk)) {
        return rs;
    }
    if (tk.isEmpty()) {
        return rs;
    }

    QVector<Rule> rules;
    int begin = 0;
    int spanCount = 0;
    for (int i = 0; i <= tk.size(); ++i) {
        const bool atEnd = (i == tk.size());
        if (!atEnd && tk.at(i).type != TokSemi) {
            continue;
        }
        // [begin, i) is one rule span.
        if (begin == i) {
            // Empty span. Tolerated only as a single trailing ';'.
            if (atEnd && begin == tk.size() && spanCount > 0) {
                break;
            }
            return rs;                          // ";;", leading ';', "; ;" ...
        }
        ++spanCount;
        if (spanCount > kMaxRules) {
            return rs;                          // rule cap
        }
        Rule rule;
        if (!parseRule(tk, begin, i, &rule)) {
            return rs;                          // confidence rule: all or nothing
        }
        rules.append(rule);
        begin = i + 1;
    }

    if (rules.isEmpty()) {
        return rs;
    }

    rs.parsed = true;
    rs.rules = rules;
    rs.always = (rules.size() == 1
                 && rules.at(0).days == quint8(AllDays)
                 && !rules.at(0).closed
                 && rules.at(0).ranges.size() == 1
                 && rules.at(0).ranges.at(0).startMin == 0
                 && rules.at(0).ranges.at(0).endMin == 1440);
    return rs;
}

OpeningHours::Status OpeningHours::evaluate(const RuleSet &rs, const QDateTime &localNow)
{
    if (!rs.parsed) {
        return Unknown;
    }
    if (rs.always) {
        return Open;
    }
    if (!localNow.isValid()) {
        return Unknown;
    }

    const int today = localNow.date().dayOfWeek() - 1;   // 0 = Monday
    if (today < 0 || today > 6) {
        return Unknown;
    }
    const int prev = (today + 6) % 7;
    const int minute = localNow.time().hour() * 60 + localNow.time().minute();

    // O(rules x ranges), no allocation.
    const Rule *rToday = lastRuleForDay(rs, today);
    if (rToday && !rToday->closed) {
        for (int i = 0; i < rToday->ranges.size(); ++i) {
            const TimeRange &r = rToday->ranges.at(i);
            const qint32 endToday = qMin(r.endMin, qint32(1440));
            if (minute >= r.startMin && minute < endToday) {
                return Open;
            }
        }
    }

    // Overnight spill from the previous day (22:00-02:00 on Mo keeps the
    // place open until 02:00 on Tu).
    const Rule *rPrev = lastRuleForDay(rs, prev);
    if (rPrev && !rPrev->closed) {
        for (int i = 0; i < rPrev->ranges.size(); ++i) {
            const TimeRange &r = rPrev->ranges.at(i);
            if (r.endMin > 1440 && minute < r.endMin - 1440) {
                return Open;
            }
        }
    }

    return Closed;
}
