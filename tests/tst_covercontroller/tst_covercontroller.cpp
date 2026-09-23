// CoverController: the cover shows the nearest toilet, cycles within the
// nearest five, resets on new results, and has no route to positioning or
// the network. CoverController is Silica-free, so everything about the cover
// except rendering is tested headlessly here. The QML half of the "no
// positioning from the cover" rule is checked by tools/check-qml-baseline.sh.

#include <QtTest>
#include <QMetaMethod>
#include <QMetaObject>
#include <QMetaProperty>
#include <QSignalSpy>
#include <QStringList>

#include "cover/CoverController.h"
#include "data/ToiletRecord.h"
#include "search/OpeningHours.h"
#include "search/ToiletListModel.h"
#include "qmlsurface/QmlSurfaceAllowlist.h"
#include "support/TestWiring.h"

namespace {

const double kLat = 52.5200;
const double kLon = 13.4050;

ToiletRecord rec(qint64 id, double metresNorth)
{
    ToiletRecord r;
    r.osmType = QStringLiteral("node");
    r.osmId = id;
    r.lat = kLat + metresNorth / 111320.0;
    r.lon = kLon;
    r.fetchedAtUtc = 1788000000LL;
    return r;
}

QVector<OpeningHours::RuleSet> hoursFor(const QVector<ToiletRecord> &records)
{
    QVector<OpeningHours::RuleSet> h;
    for (int i = 0; i < records.size(); ++i) {
        h.append(OpeningHours::parse(records.at(i).openingHours));
    }
    return h;
}

// Fills the model with `n` toilets at increasing distance from the
// reference, so row 0 is the nearest, the row the cover shows.
void fill(ToiletListModel *m, int n)
{
    QVector<ToiletRecord> v;
    for (int i = 0; i < n; ++i) {
        v.append(rec(1000 + i, 50.0 * (i + 1)));
    }
    m->setCandidates(v, hoursFor(v));
    m->updateReference(kLat, kLon, true);
}

} // namespace

class tst_covercontroller : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { TST_INSTALL_WIRING_MESSAGE_HANDLER(); }
    void qmlSurfaceIsExactlyTheAllowlist();

    void startsOnTheNearestRow();
    void cycleCountIsBoundedByFive_data();
    void cycleCountIsBoundedByFive();
    void nextWrapsWithinTheNearestFive();
    void nextOnAnEmptyListStaysAtZeroAndDoesNotSpam();
    void resetReturnsToTheNearest();
    void rebuildResetsToTheNearest();
    void shrinkingListClampsTheRow();
    void everyCycleStepNotifies();
    void noNullModelCrash();

    void exposesNoPositioningOrNetworkSurface();
};

// The cover shows the nearest toilet until the user cycles.
void tst_covercontroller::startsOnTheNearestRow()
{
    ToiletListModel model;
    CoverController cover(&model);
    QCOMPARE(cover.coverRow(), 0);
    QCOMPARE(cover.cycleCount(), 0);

    fill(&model, 9);
    QCOMPARE(cover.coverRow(), 0);
}

void tst_covercontroller::cycleCountIsBoundedByFive_data()
{
    QTest::addColumn<int>("rows");
    QTest::addColumn<int>("expected");
    QTest::newRow("empty") << 0 << 0;
    QTest::newRow("one")   << 1 << 1;
    QTest::newRow("four")  << 4 << 4;
    QTest::newRow("five")  << 5 << 5;
    QTest::newRow("six")   << 6 << 5;
    QTest::newRow("fifty") << 50 << 5;
}

void tst_covercontroller::cycleCountIsBoundedByFive()
{
    QFETCH(int, rows);
    QFETCH(int, expected);

    ToiletListModel model;
    CoverController cover(&model);
    fill(&model, rows);

    QCOMPARE(cover.cycleCount(), expected);
    QCOMPARE(CoverController::kCycleRows, 5);
}

// Cycling wraps inside the nearest five and never runs off the end.
void tst_covercontroller::nextWrapsWithinTheNearestFive()
{
    ToiletListModel model;
    CoverController cover(&model);
    fill(&model, 9);

    // Two full laps plus a bit, checking the row every single step.
    const int expected[13] = { 1, 2, 3, 4, 0, 1, 2, 3, 4, 0, 1, 2, 3 };
    for (int i = 0; i < 13; ++i) {
        cover.next();
        QVERIFY2(cover.coverRow() >= 0 && cover.coverRow() < 5,
                 qPrintable(QString::fromLatin1("step %1: row %2 escaped the nearest five")
                            .arg(i).arg(cover.coverRow())));
        QVERIFY2(cover.coverRow() < model.count(),
                 "the cover row must always address an existing model row");
        QCOMPARE(cover.coverRow(), expected[i]);
    }
}

// With nothing to show, cycling is inert: the row stays put and no change
// is emitted per tap.
void tst_covercontroller::nextOnAnEmptyListStaysAtZeroAndDoesNotSpam()
{
    ToiletListModel model;
    CoverController cover(&model);
    QSignalSpy spy(&cover, SIGNAL(coverRowChanged()));
    TST_VERIFY_SPY(spy);

    for (int i = 0; i < 10; ++i) {
        cover.next();
        QCOMPARE(cover.coverRow(), 0);
    }
    QCOMPARE(spy.count(), 0);
}

void tst_covercontroller::resetReturnsToTheNearest()
{
    ToiletListModel model;
    CoverController cover(&model);
    fill(&model, 5);

    cover.next();
    cover.next();
    QCOMPARE(cover.coverRow(), 2);

    QSignalSpy spy(&cover, SIGNAL(coverRowChanged()));
    TST_VERIFY_SPY(spy);
    cover.reset();
    QCOMPARE(cover.coverRow(), 0);
    QCOMPARE(spy.count(), 1);

    // Idempotent: resetting twice notifies once.
    cover.reset();
    QCOMPARE(spy.count(), 1);
}

// A new result set must not leave the cover pointing at a toilet from the
// previous one.
void tst_covercontroller::rebuildResetsToTheNearest()
{
    ToiletListModel model;
    CoverController cover(&model);
    fill(&model, 5);

    cover.next();
    cover.next();
    cover.next();
    QCOMPARE(cover.coverRow(), 3);

    fill(&model, 5);   // a fresh Overpass result set lands
    QCOMPARE(cover.coverRow(), 0);
}

// A filter toggle shrinks the visible list under the cover. The row must be
// clamped, not left dangling past the end.
void tst_covercontroller::shrinkingListClampsTheRow()
{
    ToiletListModel model;
    CoverController cover(&model);

    QVector<ToiletRecord> v;
    for (int i = 0; i < 5; ++i) {
        ToiletRecord r = rec(2000 + i, 50.0 * (i + 1));
        // Only the nearest is confirmed wheelchair-accessible, so turning
        // the filter on collapses the list from five rows to one.
        r.wheelchair = (i == 0) ? QStringLiteral("yes") : QString();
        v.append(r);
    }
    model.setCandidates(v, hoursFor(v));
    model.updateReference(kLat, kLon, true);

    cover.next();
    cover.next();
    cover.next();
    QCOMPARE(cover.coverRow(), 3);

    model.setFilterWheelchair(true);
    QCOMPARE(model.count(), 1);
    QCOMPARE(cover.coverRow(), 0);
    QVERIFY(cover.coverRow() < model.count());

    model.setFilterWheelchair(false);
    QCOMPARE(model.count(), 5);
    QCOMPARE(cover.coverRow(), 0);
}

// The cover binds to coverRow through this signal; a missed emission would
// make the cover ignore its own action.
void tst_covercontroller::everyCycleStepNotifies()
{
    ToiletListModel model;
    CoverController cover(&model);
    fill(&model, 5);

    QSignalSpy spy(&cover, SIGNAL(coverRowChanged()));
    TST_VERIFY_SPY(spy);
    for (int i = 0; i < 5; ++i) {
        cover.next();
    }
    QCOMPARE(spy.count(), 5);
}

void tst_covercontroller::noNullModelCrash()
{
    CoverController cover(nullptr);
    QCOMPARE(cover.cycleCount(), 0);
    cover.next();
    cover.reset();
    QCOMPARE(cover.coverRow(), 0);
}

// The cover must have no way to start positioning or a network request.
// CoverController is the only non-formatter object the cover QML reaches, so
// its QML-visible surface must name nothing positioning- or network-shaped.
void tst_covercontroller::exposesNoPositioningOrNetworkSurface()
{
    ToiletListModel model;
    CoverController cover(&model);
    const QMetaObject *mo = cover.metaObject();

    QStringList forbidden;
    forbidden << QStringLiteral("position") << QStringLiteral("geo")
              << QStringLiteral("gps") << QStringLiteral("fix")
              << QStringLiteral("acquire") << QStringLiteral("latitude")
              << QStringLiteral("longitude") << QStringLiteral("network")
              << QStringLiteral("request") << QStringLiteral("fetch")
              << QStringLiteral("refresh") << QStringLiteral("query")
              << QStringLiteral("download") << QStringLiteral("reply");

    QStringList surface;
    for (int i = 0; i < mo->propertyCount(); ++i) {
        surface << QString::fromLatin1(mo->property(i).name());
    }
    for (int i = 0; i < mo->methodCount(); ++i) {
        surface << QString::fromLatin1(mo->method(i).name());
    }

    for (int i = 0; i < surface.size(); ++i) {
        const QString lower = surface.at(i).toLower();
        for (int j = 0; j < forbidden.size(); ++j) {
            QVERIFY2(!lower.contains(forbidden.at(j)),
                     qPrintable(QString::fromLatin1(
                         "MIT-POS-01/AC-7.4: CoverController exposes '%1' to QML, which names "
                         "the positioning or network surface the cover must not be able to reach")
                         .arg(surface.at(i))));
        }
    }

    // This suite's .pro links CoverController against the model, OpeningHours
    // and GeoMath only, so a new positioning/network dependency breaks the link.
    QVERIFY(true);
}

// The QML-visible surface of CoverController is exactly the allowlisted one
// (tests/qmlsurface/QmlSurfaceAllowlist.h).
void tst_covercontroller::qmlSurfaceIsExactlyTheAllowlist()
{
    {
        QString why;
        QVERIFY2(assertQmlSurface(CoverController::staticMetaObject, &why), qPrintable(why));
    }
}

QTEST_MAIN(tst_covercontroller)
#include "tst_covercontroller.moc"
