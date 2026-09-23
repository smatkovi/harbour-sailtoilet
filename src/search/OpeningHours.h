#ifndef SAILTOILET_OPENINGHOURS_H
#define SAILTOILET_OPENINGHOURS_H

// OpeningHours — pure subset parser + evaluator for the OSM `opening_hours`
// tag.
//
// Two entry points, both static, both pure:
//
//   parse(raw)              -> RuleSet   (never throws; parsed=false on
//                                         anything outside the subset)
//   evaluate(rs, localNow)  -> Status    (Unknown whenever !parsed)
//
// parse() runs on the StorageWorker thread (once per loaded candidate);
// evaluate() runs on the GUI thread on every ClockService minute tick, so
// the RuleSet value type crosses the thread boundary and carries metatype
// declarations.
//
// SUPPORTED SUBSET
//   24/7
//   weekday ranges and lists          Mo-Fr | Sa,Su | Mo-Fr,Su | We
//   PH                                accepted in a selector, never
//                                     evaluated as a day (the rule still
//                                     parses; it simply contributes no day)
//   time ranges                       HH:MM-HH:MM, incl. 24:00 and
//                                     overnight (22:00-02:00 spills into
//                                     the following day)
//   several ranges per rule           08:00-12:00,13:00-18:00
//   several rules, ';' separated      later rules override earlier ones
//                                     FOR THE DAYS THEY MENTION
//   off / closed as a rule value
//   a rule with no weekday selector   applies to every day
//   trailing quoted comment           "by appointment"  (ignored)
//   case-insensitive keywords, free surrounding whitespace
//
// NOT SUPPORTED -> parsed=false -> Unknown
//   sunrise/sunset/dawn/dusk, months, weeks, years, dates, SH, easter,
//   '||' fallbacks, 'open'/'unknown' modifiers, open-ended '+' times,
//   and every token the tokenizer does not recognise.
//
// If any rule in the string fails to parse, the whole string is
// parsed=false. The app never claims Open on a partial parse: a wrong
// "Open" sends the user to a locked door.
//
// Bounds against hostile input, all enforced in parse():
//   * input longer than kMaxInputChars (255) is rejected outright
//   * one forward pass, no recursion, no regular expressions at all
//     (hand-written linear tokenizer — so there is no backtracking engine
//     to blow up on adversarial input)
//   * hard caps: kMaxRules (32) rules, kMaxRangesPerRule (16) time ranges
//     per rule, kMaxTokensPerRule (64), kMaxTokensTotal (1024); hitting
//     any cap sets parsed=false rather than growing a buffer
//   * allocation is proportional to the token count only
//   * evaluate() is O(rules x ranges) with no allocation at all

#include <QDateTime>
#include <QMetaType>
#include <QString>
#include <QVector>
#include <QtGlobal>

class OpeningHours
{
public:
    // Bit positions in Rule::days. Monday is bit 0 so that
    // QDate::dayOfWeek() (1 = Monday .. 7 = Sunday) maps as (dow - 1).
    enum Day {
        Monday = 1 << 0, Tuesday = 1 << 1, Wednesday = 1 << 2,
        Thursday = 1 << 3, Friday = 1 << 4, Saturday = 1 << 5, Sunday = 1 << 6,
        AllDays = 0x7f
    };

    // Minutes since local midnight. `endMin` may exceed 1440 for an
    // overnight range (22:00-02:00 is stored as 1320..1560), which is how
    // the spill into the following day is represented without a second
    // rule. start < end always holds after a successful parse.
    struct TimeRange {
        qint32 startMin = 0;
        qint32 endMin = 0;
    };

    struct Rule {
        quint8 days = 0;                 // bitmask of Day; 0 = "no day"
        bool closed = false;             // the rule's value was off/closed
        QVector<TimeRange> ranges;       // empty iff closed
    };

    struct RuleSet {
        bool parsed = false;             // false => Unknown, always
        bool always = false;             // one all-days, non-closed rule 00:00-24:00
                                         // (24/7, Mo-Su 00:00-24:00, ...): Open at every
                                         // instant; evaluate() never reads the clock for it
        QVector<Rule> rules;
    };

    enum Status { Unknown = 0, Open = 1, Closed = 2 };

    static RuleSet parse(const QString &raw);

    // localNow must be a *local* QDateTime (the device time zone; the
    // toilets are by construction near the user).
    static Status evaluate(const RuleSet &rs, const QDateTime &localNow);

    // Parser caps, public so tests can assert against them.

    static const int kMaxInputChars = 255;
    static const int kMaxRules = 32;
    static const int kMaxRangesPerRule = 16;
    static const int kMaxTokensPerRule = 64;
    static const int kMaxTokensTotal = 1024;

    // Registers RuleSet and QVector<RuleSet> with the metatype system.
    // Called from StorageWorker::registerMetaTypes(); idempotent.
    static void registerMetaTypes();

private:
    OpeningHours();
};

Q_DECLARE_METATYPE(OpeningHours::RuleSet)
Q_DECLARE_METATYPE(QVector<OpeningHours::RuleSet>)

#endif // SAILTOILET_OPENINGHOURS_H
