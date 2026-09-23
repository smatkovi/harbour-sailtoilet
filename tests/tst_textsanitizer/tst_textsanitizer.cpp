#include <QtTest>
#include <QString>

#include "TextSanitizer.h"
#include "support/TestWiring.h"

// Every character class TextSanitizer removes, the two attacks it exists for
// (the RLO "fee: on" reversal and an ANSI escape sequence), and safe
// truncation.
class TstTextSanitizer : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { TST_INSTALL_WIRING_MESSAGE_HANDLER(); }
    void c0ControlsAreRemovedExceptWhitespaceWhichBecomesSpace();
    void ansiEscapeSequenceIsDefanged();
    void delAndC1ControlsAreRemoved();
    void lineAndParagraphSeparatorsAreRemoved();
    void bidiControlsAreRemoved_data();
    void bidiControlsAreRemoved();
    void rloFeeReversalExample();
    void zeroWidthPaddingIsRemoved();
    void zwnjAndZwjArePreserved();
    void zwjEmojiSequenceSurvives();
    void whitespaceIsCollapsedAndTrimmed();
    void truncationNeverSplitsASurrogatePair();
    void truncationNeverSplitsACombiningSequence();
    void tenThousandCharacterInputIsCapped();
    void emptyResultsAreNull();
};

void TstTextSanitizer::c0ControlsAreRemovedExceptWhitespaceWhichBecomesSpace()
{
    QString in;
    in += QLatin1String("a");
    in += QChar(0x0000);
    in += QChar(0x0001);
    in += QChar(0x001F);
    in += QLatin1String("b");
    QCOMPARE(TextSanitizer::clean(in, 64), QStringLiteral("ab"));

    // \n, \t and \r each become ONE space, and adjacent ones collapse.
    QCOMPARE(TextSanitizer::clean(QStringLiteral("a\nb"), 64), QStringLiteral("a b"));
    QCOMPARE(TextSanitizer::clean(QStringLiteral("a\tb"), 64), QStringLiteral("a b"));
    QCOMPARE(TextSanitizer::clean(QStringLiteral("a\r\n\t b"), 64), QStringLiteral("a b"));
}

void TstTextSanitizer::ansiEscapeSequenceIsDefanged()
{
    // ESC [ 3 1 m  -> the ESC is a C0 control and is deleted; the residue is
    // inert printable text.
    QString in;
    in += QChar(0x001B);
    in += QLatin1String("[31mRED");
    in += QChar(0x001B);
    in += QLatin1String("[0m");
    const QString out = TextSanitizer::clean(in, 64);
    QVERIFY(!out.contains(QChar(0x001B)));
    QCOMPARE(out, QStringLiteral("[31mRED[0m"));

    // The one-code-point C1 form (CSI, U+009B) goes too.
    QString csi;
    csi += QChar(0x009B);
    csi += QLatin1String("31m");
    QCOMPARE(TextSanitizer::clean(csi, 64), QStringLiteral("31m"));
}

void TstTextSanitizer::delAndC1ControlsAreRemoved()
{
    QString in = QStringLiteral("a");
    in += QChar(0x007F);
    in += QChar(0x0080);
    in += QChar(0x0090);
    in += QChar(0x009F);
    in += QStringLiteral("b");
    QCOMPARE(TextSanitizer::clean(in, 64), QStringLiteral("ab"));
}

void TstTextSanitizer::lineAndParagraphSeparatorsAreRemoved()
{
    QString in = QStringLiteral("a");
    in += QChar(0x2028);
    in += QStringLiteral("b");
    in += QChar(0x2029);
    in += QStringLiteral("c");
    QCOMPARE(TextSanitizer::clean(in, 64), QStringLiteral("abc"));
}

void TstTextSanitizer::bidiControlsAreRemoved_data()
{
    QTest::addColumn<ushort>("code");
    QTest::newRow("U+061C ALM") << ushort(0x061C);
    QTest::newRow("U+200E LRM") << ushort(0x200E);
    QTest::newRow("U+200F RLM") << ushort(0x200F);
    QTest::newRow("U+202A LRE") << ushort(0x202A);
    QTest::newRow("U+202B RLE") << ushort(0x202B);
    QTest::newRow("U+202C PDF") << ushort(0x202C);
    QTest::newRow("U+202D LRO") << ushort(0x202D);
    QTest::newRow("U+202E RLO") << ushort(0x202E);
    QTest::newRow("U+2066 LRI") << ushort(0x2066);
    QTest::newRow("U+2067 RLI") << ushort(0x2067);
    QTest::newRow("U+2068 FSI") << ushort(0x2068);
    QTest::newRow("U+2069 PDI") << ushort(0x2069);
}

void TstTextSanitizer::bidiControlsAreRemoved()
{
    QFETCH(ushort, code);
    QString in = QStringLiteral("x");
    in += QChar(code);
    in += QStringLiteral("y");
    const QString out = TextSanitizer::clean(in, 64);
    QCOMPARE(out, QStringLiteral("xy"));
    QVERIFY(!out.contains(QChar(code)));
}

void TstTextSanitizer::rloFeeReversalExample()
{
    // The attack: a `fee` value of "no <RLO>on :eef" renders, in a
    // bidi-aware widget, as something that reads like "fee: on" — i.e. a
    // paid toilet can be made to look free. After cleaning, no reordering
    // character survives, so what is displayed is what is stored.
    QString in = QStringLiteral("no ");
    in += QChar(0x202E);            // RIGHT-TO-LEFT OVERRIDE
    in += QStringLiteral("on :eef");
    const QString out = TextSanitizer::clean(in, 64);
    QCOMPARE(out, QStringLiteral("no on :eef"));
    QVERIFY(!out.contains(QChar(0x202E)));
}

void TstTextSanitizer::zeroWidthPaddingIsRemoved()
{
    QString in = QStringLiteral("a");
    in += QChar(0x200B);   // ZWSP
    in += QChar(0x2060);   // word joiner
    in += QChar(0xFEFF);   // BOM / ZWNBSP
    in += QStringLiteral("b");
    QCOMPARE(TextSanitizer::clean(in, 64), QStringLiteral("ab"));
}

void TstTextSanitizer::zwnjAndZwjArePreserved()
{
    // ZWNJ/ZWJ are letters in practice (Persian, Arabic, Indic scripts) and
    // must survive; removing them would corrupt real names.
    QString in = QStringLiteral("a");
    in += QChar(0x200C);
    in += QStringLiteral("b");
    in += QChar(0x200D);
    in += QStringLiteral("c");
    const QString out = TextSanitizer::clean(in, 64);
    QCOMPARE(out.size(), 5);
    QVERIFY(out.contains(QChar(0x200C)));
    QVERIFY(out.contains(QChar(0x200D)));
}

void TstTextSanitizer::zwjEmojiSequenceSurvives()
{
    // Family emoji: man + ZWJ + woman + ZWJ + girl. Each person is a
    // surrogate pair; the ZWJs are what make it render as one glyph. All of
    // it must survive verbatim.
    const uint man = 0x1F468, woman = 0x1F469, girl = 0x1F467;
    QString emoji = QString::fromUcs4(&man, 1);
    emoji += QChar(0x200D);
    emoji += QString::fromUcs4(&woman, 1);
    emoji += QChar(0x200D);
    emoji += QString::fromUcs4(&girl, 1);
    QCOMPARE(emoji.size(), 8);

    const QString out = TextSanitizer::clean(emoji, 64);
    QCOMPARE(out, emoji);

    // ... and truncation treats the whole ZWJ sequence as one grapheme, so
    // a cap that cannot fit it drops it entirely rather than leaving a
    // dangling joiner or half a person.
    const QString prefixed = QStringLiteral("ab ") + emoji;
    const QString cut = TextSanitizer::clean(prefixed, 6);
    QVERIFY(!cut.endsWith(QChar(0x200D)));
    QVERIFY(!cut.at(cut.size() - 1).isSurrogate());
}

void TstTextSanitizer::whitespaceIsCollapsedAndTrimmed()
{
    QCOMPARE(TextSanitizer::clean(QStringLiteral("   a     b   "), 64),
             QStringLiteral("a b"));
    // Non-breaking space is whitespace too and collapses like the rest.
    QString nbsp = QStringLiteral("a");
    nbsp += QChar(0x00A0);
    nbsp += QChar(0x00A0);
    nbsp += QStringLiteral("b");
    QCOMPARE(TextSanitizer::clean(nbsp, 64), QStringLiteral("a b"));
}

void TstTextSanitizer::truncationNeverSplitsASurrogatePair()
{
    // U+1F6BD (toilet) is two UTF-16 code units. Cleaning "aa" + emoji with
    // maxLen 3 must drop the whole emoji rather than keep a lone surrogate.
    const uint cp = 0x1F6BD;
    const QString emoji = QString::fromUcs4(&cp, 1);
    QCOMPARE(emoji.size(), 2);

    const QString in = QStringLiteral("aa") + emoji;
    const QString out = TextSanitizer::clean(in, 3);
    QCOMPARE(out, QStringLiteral("aa"));
    for (int i = 0; i < out.size(); ++i) {
        QVERIFY(!out.at(i).isSurrogate());
    }

    // With room for the pair, it is kept intact.
    const QString out4 = TextSanitizer::clean(in, 4);
    QCOMPARE(out4, in);
}

void TstTextSanitizer::truncationNeverSplitsACombiningSequence()
{
    // "e" + COMBINING ACUTE (U+0301) is one grapheme of two code units.
    QString in = QStringLiteral("ab");
    in += QChar(0x0065);
    in += QChar(0x0301);
    QCOMPARE(in.size(), 4);

    const QString out = TextSanitizer::clean(in, 3);
    QCOMPARE(out, QStringLiteral("ab"));
    QVERIFY(!out.endsWith(QChar(0x0065)));   // the base was not kept alone

    QCOMPARE(TextSanitizer::clean(in, 4), in);
}

void TstTextSanitizer::tenThousandCharacterInputIsCapped()
{
    const QString in(10000, QLatin1Char('x'));
    QCOMPARE(in.size(), 10000);
    QCOMPARE(TextSanitizer::clean(in, 200).size(), 200);
    QCOMPARE(TextSanitizer::clean(in, 1000).size(), 1000);
    QCOMPARE(TextSanitizer::clean(in, 64).size(), 64);
}

void TstTextSanitizer::emptyResultsAreNull()
{
    // The store writes NULL ("tag absent") rather than an empty string.
    QVERIFY(TextSanitizer::clean(QString(), 64).isNull());
    QVERIFY(TextSanitizer::clean(QStringLiteral("     "), 64).isNull());
    QString onlyControls;
    onlyControls += QChar(0x202E);
    onlyControls += QChar(0x200B);
    onlyControls += QChar(0x0001);
    QVERIFY(TextSanitizer::clean(onlyControls, 64).isNull());
    QVERIFY(TextSanitizer::clean(QStringLiteral("abc"), 0).isNull());
    QVERIFY(TextSanitizer::clean(QStringLiteral("abc"), -1).isNull());
}

QTEST_APPLESS_MAIN(TstTextSanitizer)
#include "tst_textsanitizer.moc"
