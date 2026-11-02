#include <QtTest>
#include <QLocale>
#include <QUrl>

#include "OverpassQuery.h"
#include "support/TestWiring.h"

// The Overpass query is the one string this app puts on the wire, so it is
// pinned byte for byte, including the argument order (south, west, north,
// east; a swap silently queries the wrong box) and the decimal separator.
class TstOverpassQuery : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { TST_INSTALL_WIRING_MESSAGE_HANDLER(); }
    void exactBytesForAKnownBox();
    void argumentOrderIsSouthWestNorthEast();
    void cLocaleIsUsedUnderDeDE();
    void invalidBoxesProduceNothing_data();
    void invalidBoxesProduceNothing();
    void formBodyIsUrlEncodedAndRoundTrips();
    void boxStraddlingThePolarLimitIsClampedNotRejected();
    void clientCeilingsArePinned();

private:
    static BBox berlinBox() { return BBox(52.51500, 13.39500, 52.52500, 13.41500); }
};

void TstOverpassQuery::exactBytesForAKnownBox()
{
    const QString expected = QStringLiteral(
        "[out:json][timeout:25][maxsize:16777216];\n"
        "nwr[\"amenity\"=\"toilets\"](52.51500,13.39500,52.52500,13.41500);\n"
        "out center qt;\n");
    QCOMPARE(OverpassQuery::build(berlinBox()), expected);
}

void TstOverpassQuery::argumentOrderIsSouthWestNorthEast()
{
    // Four distinct magnitudes so a transposition cannot go unnoticed.
    const BBox box(-1.00000, -2.00000, 3.00000, 4.00000);
    const QString q = OverpassQuery::build(box);
    QVERIFY(q.contains(QStringLiteral("(-1.00000,-2.00000,3.00000,4.00000)")));
    // Southern/western hemispheres keep their sign.
    QVERIFY(q.contains(QStringLiteral("-1.00000")));
}

void TstOverpassQuery::cLocaleIsUsedUnderDeDE()
{
    const QLocale saved = QLocale();
    QLocale::setDefault(QLocale(QStringLiteral("de_DE")));
    // Sanity: this locale really does use a comma, so the assertion below
    // has teeth.
    QCOMPARE(QLocale().toString(1.5), QStringLiteral("1,5"));

    const QString q = OverpassQuery::build(berlinBox());
    QVERIFY(q.contains(QStringLiteral("52.51500")));
    QVERIFY(!q.contains(QStringLiteral("52,51500")));
    QCOMPARE(q.count(QLatin1Char(',')), 3);   // exactly the three separators

    QLocale::setDefault(saved);
}

void TstOverpassQuery::invalidBoxesProduceNothing_data()
{
    QTest::addColumn<BBox>("box");
    const double nan = qQNaN();
    const double inf = qInf();
    QTest::newRow("default/empty")  << BBox();
    QTest::newRow("nan south")      << BBox(nan, 13.0, 52.6, 13.1);
    QTest::newRow("nan east")       << BBox(52.5, 13.0, 52.6, nan);
    QTest::newRow("+inf north")     << BBox(52.5, 13.0, inf, 13.1);
    QTest::newRow("-inf west")      << BBox(52.5, -inf, 52.6, 13.1);
    QTest::newRow("south >= north") << BBox(52.6, 13.0, 52.5, 13.1);
    QTest::newRow("west >= east")   << BBox(52.5, 13.2, 52.6, 13.1);
    QTest::newRow("lat above 85")   << BBox(85.5, 13.0, 86.0, 13.1);
    QTest::newRow("lat below -85")  << BBox(-86.0, 13.0, -85.5, 13.1);
    QTest::newRow("lon over 180")   << BBox(52.5, 13.0, 52.6, 180.5);
    QTest::newRow("lon under -180") << BBox(52.5, -180.5, 52.6, 13.1);
}

void TstOverpassQuery::invalidBoxesProduceNothing()
{
    QFETCH(BBox, box);
    // No query means OverpassClient sends no request at all, never one with
    // "nan" or "inf" in it.
    QVERIFY(OverpassQuery::build(box).isEmpty());
    QVERIFY(OverpassQuery::formBody(box).isEmpty());
}

void TstOverpassQuery::formBodyIsUrlEncodedAndRoundTrips()
{
    const QByteArray body = OverpassQuery::formBody(berlinBox());
    QVERIFY(body.startsWith("data="));
    // Nothing that could break out of the form field survives raw.
    const QByteArray encoded = body.mid(5);
    QVERIFY(!encoded.contains('\n'));
    QVERIFY(!encoded.contains('"'));
    QVERIFY(!encoded.contains('&'));
    QVERIFY(!encoded.contains('['));
    QVERIFY(!encoded.contains(' '));

    QCOMPARE(QUrl::fromPercentEncoding(encoded), OverpassQuery::build(berlinBox()));
}

void TstOverpassQuery::boxStraddlingThePolarLimitIsClampedNotRejected()
{
    // A search circle near 85 N pokes its box past the Mercator limit; the
    // part inside the limit must still be searched, not rejected.
    const QString q = OverpassQuery::build(BBox(84.95000, 13.0, 85.05000, 13.1));
    QVERIFY(!q.isEmpty());
    QVERIFY(q.contains(QStringLiteral("(84.95000,13.00000,85.00000,13.10000)")));

    const QString s = OverpassQuery::build(BBox(-85.05000, 13.0, -84.95000, 13.1));
    QVERIFY(s.contains(QStringLiteral("(-85.00000,13.00000,-84.95000,13.10000)")));
}

void TstOverpassQuery::clientCeilingsArePinned()
{
    // MIT-NET-06 / MIT-NET-05. The deadline is 60 s because a busy server
    // queues before it answers (ADR-065); raising either number weakens a
    // mitigation and needs a decision, not a silent edit.
    QCOMPARE(OverpassQuery::timeoutMs(), 60000);
    QCOMPARE(OverpassQuery::maxResponseBytes(), qint64(2 * 1024 * 1024));
}

QTEST_APPLESS_MAIN(TstOverpassQuery)
#include "tst_overpassquery.moc"
