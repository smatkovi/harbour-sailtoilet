// OpeningHours: the supported subset table and a fuzz time box.
//
// All reference instants are local times (the evaluator uses the device time
// zone). 2026-09-07 is a Monday, so the week used throughout is:
//   Mo 2026-09-07  Tu 08  We 09  Th 10  Fr 11  Sa 12  Su 13

#include <QtTest>
#include <QDateTime>
#include <QElapsedTimer>

#include "search/OpeningHours.h"
#include "support/TestWiring.h"

typedef OpeningHours OH;

static QDateTime at(int day, int hour, int minute)
{
    return QDateTime(QDate(2026, 9, day), QTime(hour, minute));
}

class tst_openinghours : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { TST_INSTALL_WIRING_MESSAGE_HANDLER(); }
    void table_data();
    void table();

    void confidenceRule();
    void laterRuleOverrides();
    void overnightSpill();
    void lengthCap();
    void ruleCap();
    void rangeCap();

    void fuzz_data();
    void fuzz();

    // RuleSet::always is decided at parse time, and evaluate() answers Open
    // for it before reading any clock.
    void alwaysFlag_data();
    void alwaysFlag();
    void alwaysNeverReadsTheClock_data();
    void alwaysNeverReadsTheClock();
};

void tst_openinghours::table_data()
{
    QTest::addColumn<QString>("value");
    QTest::addColumn<QDateTime>("when");
    QTest::addColumn<int>("expected");

    const int O = OH::Open, C = OH::Closed, U = OH::Unknown;

    // ---- 24/7 ---------------------------------------------------------
    QTest::newRow("24/7 monday noon")        << "24/7"        << at(7, 12, 0)  << O;
    QTest::newRow("24/7 sunday 03:00")       << "24/7"        << at(13, 3, 0)  << O;
    QTest::newRow("24/7 spaced")             << " 24/7 "      << at(7, 0, 0)   << O;
    QTest::newRow("24/7 comment")            << "24/7 \"key at desk\"" << at(7, 5, 0) << O;

    // ---- simple weekday ranges ----------------------------------------
    QTest::newRow("Mo-Fr in")     << "Mo-Fr 08:00-18:00" << at(7, 9, 0)   << O;
    QTest::newRow("Mo-Fr edge lo")<< "Mo-Fr 08:00-18:00" << at(7, 8, 0)   << O;
    QTest::newRow("Mo-Fr edge hi")<< "Mo-Fr 08:00-18:00" << at(7, 18, 0)  << C;
    QTest::newRow("Mo-Fr before") << "Mo-Fr 08:00-18:00" << at(7, 7, 59)  << C;
    QTest::newRow("Mo-Fr sat")    << "Mo-Fr 08:00-18:00" << at(12, 9, 0)  << C;
    QTest::newRow("Mo-Fr sun")    << "Mo-Fr 08:00-18:00" << at(13, 9, 0)  << C;
    QTest::newRow("Fr in range")  << "Mo-Fr 08:00-18:00" << at(11, 17, 59)<< O;

    // ---- lists --------------------------------------------------------
    QTest::newRow("Sa,Su sat")    << "Sa,Su 10:00-16:00" << at(12, 11, 0) << O;
    QTest::newRow("Sa,Su sun")    << "Sa,Su 10:00-16:00" << at(13, 11, 0) << O;
    QTest::newRow("Sa,Su mon")    << "Sa,Su 10:00-16:00" << at(7, 11, 0)  << C;
    QTest::newRow("Mo-Fr,Su mon") << "Mo-Fr,Su 09:00-12:00" << at(7, 10, 0)  << O;
    QTest::newRow("Mo-Fr,Su sun") << "Mo-Fr,Su 09:00-12:00" << at(13, 10, 0) << O;
    QTest::newRow("Mo-Fr,Su sat") << "Mo-Fr,Su 09:00-12:00" << at(12, 10, 0) << C;
    QTest::newRow("single day")   << "We 08:00-09:00"    << at(9, 8, 30)  << O;
    QTest::newRow("single day no")<< "We 08:00-09:00"    << at(10, 8, 30) << C;
    QTest::newRow("wrap Fr-Mo")   << "Fr-Mo 08:00-09:00" << at(13, 8, 30) << O;
    QTest::newRow("wrap Fr-Mo we")<< "Fr-Mo 08:00-09:00" << at(9, 8, 30)  << C;

    // ---- no weekday selector -> every day -------------------------------
    QTest::newRow("bare range mo") << "08:00-18:00" << at(7, 12, 0)  << O;
    QTest::newRow("bare range su") << "08:00-18:00" << at(13, 12, 0) << O;
    QTest::newRow("bare range out")<< "08:00-18:00" << at(13, 19, 0) << C;

    // ---- multiple ranges ------------------------------------------------
    QTest::newRow("split am")   << "Mo-Fr 08:00-12:00,13:00-18:00" << at(7, 9, 0)  << O;
    QTest::newRow("split gap")  << "Mo-Fr 08:00-12:00,13:00-18:00" << at(7, 12, 30)<< C;
    QTest::newRow("split pm")   << "Mo-Fr 08:00-12:00,13:00-18:00" << at(7, 14, 0) << O;
    QTest::newRow("three parts")<< "Mo 06:00-08:00,10:00-12:00,20:00-22:00" << at(7, 21, 0) << O;
    QTest::newRow("three gaps") << "Mo 06:00-08:00,10:00-12:00,20:00-22:00" << at(7, 9, 0)  << C;

    // ---- 24:00 ---------------------------------------------------------
    QTest::newRow("to midnight")     << "Mo 08:00-24:00" << at(7, 23, 59) << O;
    QTest::newRow("full day form")   << "Mo-Su 00:00-24:00" << at(10, 4, 0) << O;
    QTest::newRow("00:00-24:00 tue") << "Tu 00:00-24:00" << at(8, 0, 0)  << O;

    // ---- overnight ------------------------------------------------------
    QTest::newRow("overnight late")   << "Mo 22:00-02:00" << at(7, 23, 0)  << O;
    QTest::newRow("overnight spill")  << "Mo 22:00-02:00" << at(8, 1, 0)   << O;
    QTest::newRow("overnight after")  << "Mo 22:00-02:00" << at(8, 2, 0)   << C;
    QTest::newRow("overnight day")    << "Mo 22:00-02:00" << at(7, 12, 0)  << C;
    QTest::newRow("overnight range")  << "Mo-Fr 22:00-06:00" << at(9, 3, 0)<< O;
    QTest::newRow("overnight sat am") << "Mo-Fr 22:00-06:00" << at(12, 3, 0) << O;
    QTest::newRow("overnight sun am") << "Mo-Fr 22:00-06:00" << at(13, 3, 0) << C;

    // ---- off / closed ---------------------------------------------------
    QTest::newRow("su off")        << "Mo-Sa 08:00-18:00; Su off"    << at(13, 12, 0) << C;
    QTest::newRow("su off sat ok") << "Mo-Sa 08:00-18:00; Su off"    << at(12, 12, 0) << O;
    QTest::newRow("su closed")     << "Mo-Sa 08:00-18:00; Su closed" << at(13, 12, 0) << C;
    QTest::newRow("bare off")      << "off"                          << at(7, 12, 0)  << C;
    QTest::newRow("CLOSED caps")   << "Mo-Sa 08:00-18:00; SU CLOSED" << at(13, 12, 0) << C;

    // ---- PH -------------------------------------------------------------
    QTest::newRow("PH off parses")   << "Mo-Fr 08:00-18:00; PH off" << at(7, 12, 0)  << O;
    QTest::newRow("PH off not a day")<< "Mo-Fr 08:00-18:00; PH off" << at(12, 12, 0) << C;
    QTest::newRow("PH in list")      << "Sa,Su,PH 10:00-14:00"      << at(12, 11, 0) << O;
    QTest::newRow("PH first")        << "PH,Mo 10:00-14:00"         << at(7, 11, 0)  << O;

    // ---- case / whitespace ----------------------------------------------
    QTest::newRow("lowercase days") << "mo-fr 08:00-18:00" << at(7, 9, 0) << O;
    QTest::newRow("UPPER days")     << "MO-FR 08:00-18:00" << at(7, 9, 0) << O;
    QTest::newRow("loose spaces")   << "  Mo - Fr   08:00 - 18:00  " << at(7, 9, 0) << O;
    QTest::newRow("trailing semi")  << "Mo-Fr 08:00-18:00;" << at(7, 9, 0) << O;

    // ---- comments --------------------------------------------------------
    QTest::newRow("comment ignored") << "Mo-Fr 08:00-18:00 \"ring the bell\"" << at(7, 9, 0) << O;
    QTest::newRow("comment per rule")<< "Mo 08:00-09:00 \"a\"; Tu 08:00-09:00 \"b\"" << at(8, 8, 30) << O;

    // ---- unsupported -> Unknown ------------------------------------------
    QTest::newRow("sunrise")     << "sunrise-sunset"            << at(7, 12, 0) << U;
    QTest::newRow("month")       << "Apr-Oct 08:00-20:00"       << at(7, 12, 0) << U;
    QTest::newRow("week")        << "week 1-52 08:00-20:00"     << at(7, 12, 0) << U;
    QTest::newRow("year")        << "2026 Mo-Fr 08:00-18:00"    << at(7, 12, 0) << U;
    QTest::newRow("date")        << "Dec 25 off"                << at(7, 12, 0) << U;
    QTest::newRow("fallback")    << "Mo-Fr 08:00-18:00 || 24/7" << at(7, 12, 0) << U;
    QTest::newRow("open mod")    << "Mo-Fr 08:00-18:00 open"    << at(7, 12, 0) << U;
    QTest::newRow("unknown mod") << "Mo-Fr 08:00-18:00 unknown" << at(7, 12, 0) << U;
    QTest::newRow("SH")          << "SH off"                    << at(7, 12, 0) << U;
    QTest::newRow("easter")      << "easter off"                << at(7, 12, 0) << U;
    QTest::newRow("open ended")  << "Mo-Fr 08:00+"              << at(7, 12, 0) << U;
    QTest::newRow("25:00")       << "Mo 20:00-25:00"            << at(7, 21, 0) << U;
    QTest::newRow("24:30")       << "Mo 08:00-24:30"            << at(7, 12, 0) << U;
    QTest::newRow("bad hour")    << "Mo 99:00-18:00"            << at(7, 12, 0) << U;
    QTest::newRow("bad minute")  << "Mo 08:99-18:00"            << at(7, 12, 0) << U;
    QTest::newRow("bare selector")<< "Mo-Fr"                    << at(7, 12, 0) << U;
    QTest::newRow("empty")       << ""                          << at(7, 12, 0) << U;
    QTest::newRow("whitespace")  << "   "                       << at(7, 12, 0) << U;
    QTest::newRow("garbage")     << "yes"                       << at(7, 12, 0) << U;
    QTest::newRow("unmatched q") << "Mo 08:00-09:00 \"oops"     << at(7, 8, 30) << U;
    QTest::newRow("lead semi")   << "; Mo 08:00-09:00"          << at(7, 8, 30) << U;
    QTest::newRow("double semi") << "Mo 08:00-09:00;; Tu off"   << at(7, 8, 30) << U;
    QTest::newRow("equal times") << "Mo 08:00-08:00"            << at(7, 8, 30) << U;
    QTest::newRow("dangling comma")<< "Mo, 08:00-09:00"         << at(7, 8, 30) << U;
    QTest::newRow("hhmm no colon")<< "Mo 0800-0900"             << at(7, 8, 30) << U;
    QTest::newRow("24/70")       << "24/70"                     << at(7, 8, 30) << U;
    QTest::newRow("24/8")        << "24/8"                      << at(7, 8, 30) << U;
    QTest::newRow("pipe")        << "|"                         << at(7, 8, 30) << U;
    QTest::newRow("nonascii")    << QString::fromUtf8("Mo 08:00\u2013""09:00") << at(7, 8, 30) << U;
}

void tst_openinghours::table()
{
    QFETCH(QString, value);
    QFETCH(QDateTime, when);
    QFETCH(int, expected);

    const OH::RuleSet rs = OH::parse(value);
    QCOMPARE(int(OH::evaluate(rs, when)), expected);
}

void tst_openinghours::confidenceRule()
{
    // One bad rule poisons the whole string: never claim Open from a partial
    // parse.
    const OH::RuleSet rs = OH::parse(QStringLiteral("Mo-Fr 08:00-18:00; Apr-Oct 10:00-20:00"));
    QVERIFY(!rs.parsed);
    QCOMPARE(int(OH::evaluate(rs, at(7, 12, 0))), int(OH::Unknown));

    // ... including when the good rule alone would have said Open.
    const OH::RuleSet rs2 = OH::parse(QStringLiteral("24/7; sunrise-sunset"));
    QVERIFY(!rs2.parsed);
    QCOMPARE(int(OH::evaluate(rs2, at(7, 12, 0))), int(OH::Unknown));
}

void tst_openinghours::laterRuleOverrides()
{
    const QString v = QStringLiteral("Mo-Su 08:00-18:00; We 10:00-12:00; Su off");
    QCOMPARE(int(OH::evaluate(OH::parse(v), at(7, 9, 0))),  int(OH::Open));    // Mo
    QCOMPARE(int(OH::evaluate(OH::parse(v), at(9, 9, 0))),  int(OH::Closed));  // We overridden
    QCOMPARE(int(OH::evaluate(OH::parse(v), at(9, 11, 0))), int(OH::Open));    // We new range
    QCOMPARE(int(OH::evaluate(OH::parse(v), at(13, 9, 0))), int(OH::Closed));  // Su off
}

void tst_openinghours::overnightSpill()
{
    // "Su 23:00-01:00" keeps Monday 00:30 open, and a later Monday rule
    // must not delete the spill from Sunday's rule.
    const QString v = QStringLiteral("Su 23:00-01:00; Mo 09:00-17:00");
    QCOMPARE(int(OH::evaluate(OH::parse(v), at(7, 0, 30))), int(OH::Open));
    QCOMPARE(int(OH::evaluate(OH::parse(v), at(7, 1, 30))), int(OH::Closed));
}

void tst_openinghours::lengthCap()
{
    QString justUnder = QStringLiteral("Mo-Fr 08:00-18:00 \"");
    justUnder += QString(OH::kMaxInputChars - justUnder.size() - 1, QLatin1Char('x'));
    justUnder += QLatin1Char('"');
    QCOMPARE(justUnder.size(), OH::kMaxInputChars);
    QVERIFY(OH::parse(justUnder).parsed);

    const QString tooLong = justUnder + QLatin1Char('x');
    QVERIFY(tooLong.size() > OH::kMaxInputChars);
    QVERIFY(!OH::parse(tooLong).parsed);
}

void tst_openinghours::ruleCap()
{
    // 32 rules is the cap; 33 must be rejected. Uses the shortest legal rule,
    // "off", so both strings stay under the length cap.
    QStringList atCap;
    for (int i = 0; i < OH::kMaxRules; ++i) {
        atCap << QStringLiteral("off");
    }
    QVERIFY(atCap.join(QStringLiteral(";")).size() <= OH::kMaxInputChars);
    QVERIFY(OH::parse(atCap.join(QStringLiteral(";"))).parsed);

    QStringList overCap = atCap;
    overCap << QStringLiteral("off");
    QVERIFY(!OH::parse(overCap.join(QStringLiteral(";"))).parsed);
}

void tst_openinghours::rangeCap()
{
    QStringList ranges;
    for (int i = 0; i < OH::kMaxRangesPerRule + 1; ++i) {
        ranges << QStringLiteral("0%1:00-0%1:30").arg(i % 10);
    }
    const QString v = QStringLiteral("Mo ") + ranges.join(QStringLiteral(","));
    // Over the per-rule range cap -> not parsed (whatever else is wrong
    // with it, it must not be accepted).
    QVERIFY(!OH::parse(v).parsed);
}

void tst_openinghours::fuzz_data()
{
    QTest::addColumn<QString>("value");

    QTest::newRow("255 semicolons")  << QString(255, QLatin1Char(';'));
    QTest::newRow("255 commas")      << QString(255, QLatin1Char(','));
    QTest::newRow("255 dashes")      << QString(255, QLatin1Char('-'));
    QTest::newRow("255 quotes")      << QString(255, QLatin1Char('"'));
    QTest::newRow("255 colons")      << QString(255, QLatin1Char(':'));
    QTest::newRow("255 zeroes")      << QString(255, QLatin1Char('0'));
    QTest::newRow("repeated Mo-")    << QStringLiteral("Mo-").repeated(85);
    QTest::newRow("repeated Mo,")    << QStringLiteral("Mo,").repeated(85);
    QTest::newRow("nested quotes")   << QStringLiteral("Mo \"a\"b\"c\"d\"e").repeated(10).left(255);
    QTest::newRow("unmatched quote") << (QStringLiteral("Mo 08:00-09:00 \"") + QString(200, QLatin1Char('z')));
    QTest::newRow("alternating")     << QStringLiteral("Mo-Fr 08:00-18:00;").repeated(15).left(255);
    QTest::newRow("deep commas")     << (QStringLiteral("Mo ") + QStringLiteral("08:00-09:00,").repeated(20)).left(255);

    // Deterministic pseudo-random input: a fixed LCG (no QRandomGenerator on
    // Qt 5.6) keeps the corpus reproducible.
    quint32 seed = 0x5A17701;
    for (int c = 0; c < 24; ++c) {
        QString s;
        const int len = 1 + int(seed % 300);
        for (int i = 0; i < len; ++i) {
            seed = seed * 1103515245u + 12345u;
            s.append(QChar(ushort(32 + (seed >> 16) % 95)));
        }
        QTest::newRow(qPrintable(QStringLiteral("random%1").arg(c))) << s;
    }
}

void tst_openinghours::fuzz()
{
    QFETCH(QString, value);

    // No input may take measurable time or produce a confident answer. 5 ms is
    // ~1000x the real cost of a 255-char parse.
    QElapsedTimer timer;
    timer.start();
    const OH::RuleSet rs = OH::parse(value);
    const OH::Status st = OH::evaluate(rs, at(7, 12, 0));
    const qint64 elapsed = timer.elapsed();

    QVERIFY2(elapsed < 5, qPrintable(QStringLiteral("parse+evaluate took %1 ms").arg(elapsed)));
    if (!rs.parsed) {
        QCOMPARE(int(st), int(OH::Unknown));
    }
}

void tst_openinghours::alwaysFlag_data()
{
    QTest::addColumn<QString>("value");
    QTest::addColumn<bool>("always");

    // One all-days, non-closed rule 00:00-24:00, however it is spelled.
    QTest::newRow("24/7")                  << "24/7"                     << true;
    QTest::newRow("Mo-Su 00:00-24:00")     << "Mo-Su 00:00-24:00"        << true;
    // Not every day, not every instant, overridden, unparsable, absent.
    QTest::newRow("Tu 00:00-24:00")        << "Tu 00:00-24:00"           << false;
    QTest::newRow("Mo-Su 08:00-20:00")     << "Mo-Su 08:00-20:00"        << false;
    QTest::newRow("Mo-Su 00:00-24:00; Su off") << "Mo-Su 00:00-24:00; Su off" << false;
    QTest::newRow("sunrise-sunset")        << "sunrise-sunset"           << false;
    QTest::newRow("empty")                 << ""                         << false;
}

void tst_openinghours::alwaysFlag()
{
    QFETCH(QString, value);
    QFETCH(bool, always);

    const OH::RuleSet rs = OH::parse(value);
    QCOMPARE(rs.always, always);
    if (always) {
        QVERIFY(rs.parsed);           // never "always" without a parse
    }
    // The two-rule row asserts the flag only: whether "Su off" after an
    // all-days rule parses is the evaluator's business, not this test's.
}

void tst_openinghours::alwaysNeverReadsTheClock_data()
{
    QTest::addColumn<QString>("value");
    QTest::newRow("24/7")              << "24/7";
    QTest::newRow("Mo-Su 00:00-24:00") << "Mo-Su 00:00-24:00";
}

void tst_openinghours::alwaysNeverReadsTheClock()
{
    QFETCH(QString, value);
    const OH::RuleSet rs = OH::parse(value);
    QVERIFY(rs.parsed);
    QVERIFY(rs.always);

    // Two valid instants...
    QCOMPARE(int(OH::evaluate(rs, at(7, 12, 0))),  int(OH::Open));
    QCOMPARE(int(OH::evaluate(rs, at(13, 3, 0))),  int(OH::Open));
    // ...and an invalid one: the `always` early-return precedes the
    // localNow validity check, so the cover may render it with no clock.
    QVERIFY(!QDateTime().isValid());
    QCOMPARE(int(OH::evaluate(rs, QDateTime())), int(OH::Open));
}

QTEST_APPLESS_MAIN(tst_openinghours)
#include "tst_openinghours.moc"
