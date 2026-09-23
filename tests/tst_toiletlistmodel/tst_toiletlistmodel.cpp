// ToiletListModel: tri-state mapping, labels, sorting, filters, get()/rowFor()
// argument checks, and reset consistency.
//
// The invariant this suite protects: absence is unknown, never no. A filter
// keeps a row only when the fact is positively confirmed, and "limited"
// wheelchair access is not confirmed.

#include <QtTest>
#include <QSet>
#include <QSignalSpy>

#include "data/ToiletRecord.h"
#include "search/OpeningHours.h"
#include "search/ToiletListModel.h"
#include "qmlsurface/QmlSurfaceAllowlist.h"
#include "support/TestWiring.h"

typedef ToiletListModel TM;

namespace {

const double kLat = 52.5200;
const double kLon = 13.4050;

ToiletRecord rec(qint64 id, double lat, double lon)
{
    ToiletRecord r;
    r.osmType = QStringLiteral("node");
    r.osmId = id;
    r.lat = lat;
    r.lon = lon;
    r.fetchedAtUtc = 1788000000LL;
    return r;
}

double latPlus(double metres)
{
    return kLat + metres / 111320.0;
}

QVector<OpeningHours::RuleSet> hoursFor(const QVector<ToiletRecord> &records)
{
    QVector<OpeningHours::RuleSet> h;
    for (int i = 0; i < records.size(); ++i) {
        h.append(OpeningHours::parse(records.at(i).openingHours));
    }
    return h;
}

int roleInt(const TM &m, int row, int role)
{
    return m.data(m.index(row, 0), role).toInt();
}

// One observation of the model made entirely from outside: what a reader
// looking at this instant would see, row by row.
struct Snapshot {
    int rowCount;
    int count;                  // the `count` property QML binds to
    int candidateCount;
    QVector<qint64> ids;        // OsmIdRole, in row order
    QVector<double> distances;  // DistanceMRole, in row order
    bool allValid;              // get(row).valid for every row the model claims
};

Snapshot snap(const TM &m)
{
    Snapshot s;
    s.rowCount = m.rowCount();
    s.count = m.count();
    s.candidateCount = m.candidateCount();
    s.allValid = true;
    for (int i = 0; i < s.rowCount; ++i) {
        const QVariantMap g = m.get(i);
        if (!g.value(QStringLiteral("valid")).toBool()) {
            s.allValid = false;
        }
        s.ids.append(m.data(m.index(i, 0), TM::OsmIdRole).toLongLong());
        s.distances.append(m.data(m.index(i, 0), TM::DistanceMRole).toDouble());
    }
    return s;
}

bool sameSnapshot(const Snapshot &a, const Snapshot &b)
{
    return a.rowCount == b.rowCount && a.count == b.count
        && a.candidateCount == b.candidateCount && a.ids == b.ids
        && a.distances == b.distances;
}

QString idsOf(const Snapshot &s)
{
    QStringList out;
    for (int i = 0; i < s.ids.size(); ++i) {
        out << QString::number(s.ids.at(i));
    }
    return QStringLiteral("[") + out.join(QStringLiteral(",")) + QStringLiteral("]");
}

bool distanceSorted(const Snapshot &s)
{
    for (int i = 1; i < s.distances.size(); ++i) {
        if (s.distances.at(i) < s.distances.at(i - 1)) {
            return false;
        }
    }
    return true;
}

// Every visible index addresses a live candidate. `live` holds the id sets
// the model could legitimately be showing; a sound observation is drawn
// entirely from one of them, never a mix of old and new, and never from an
// index past the end (QVector::at() is unchecked in release builds).
//
// Sortedness is not asserted here: updateReference(resort=false) changes
// distances without reordering on purpose, so rows never jump under a finger.
QString whyUnsound(const Snapshot &s, const QVector<QSet<qint64> > &live)
{
    if (s.rowCount != s.ids.size() || s.count != s.rowCount) {
        return QStringLiteral("rowCount/count/rows disagree: ") + idsOf(s);
    }
    if (!s.allValid) {
        return QStringLiteral("get(row) said valid=false for a row the model "
                              "claims to have: ") + idsOf(s);
    }
    if (s.rowCount > s.candidateCount) {
        return QStringLiteral("more visible rows than candidates: ") + idsOf(s);
    }
    QSet<qint64> seen;
    for (int i = 0; i < s.ids.size(); ++i) {
        if (seen.contains(s.ids.at(i))) {
            return QStringLiteral("the same candidate appears twice: ") + idsOf(s);
        }
        seen.insert(s.ids.at(i));
    }
    for (int k = 0; k < live.size(); ++k) {
        if (live.at(k).contains(seen)) {
            return QString();
        }
    }
    return QStringLiteral("a row does not address a live candidate: ") + idsOf(s);
}

// What the model's own signals saw, and when.
struct Watcher {
    Watcher() : inReset(false), aboutTo(0), reset(0), counts(0), rebuilt(0) {}
    bool inReset;
    int aboutTo;
    int reset;
    int counts;
    int rebuilt;
    QStringList escapees;         // signals that arrived inside the reset window
    QVector<Snapshot> obs;        // one per signal, read from the handler
    QStringList where;            // the signal each observation came from

    // Index of the n-th (0-based) observation taken from `label`, or -1.
    int nth(const QString &label, int n) const
    {
        int seen = 0;
        for (int i = 0; i < where.size(); ++i) {
            if (where.at(i) == label && seen++ == n) {
                return i;
            }
        }
        return -1;
    }
};
} // namespace

class tst_toiletlistmodel : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { TST_INSTALL_WIRING_MESSAGE_HANDLER(); }
    void qmlSurfaceIsExactlyTheAllowlist();

    void triStateMapping_data();
    void triStateMapping();
    void feeState_data();
    void feeState();
    void wheelchairState_data();
    void wheelchairState();
    void labelFallback();
    void sortByDistance();
    void updateReferenceLabelsVsOrder();
    void filterWheelchairExcludesLimitedAndUnknown();
    void filterChangingTable();
    void filterFree();
    void filterOpenNow();
    void filtersAnd();
    void clearFiltersRestores();
    void activeFilterCountAndNames();
    void truncationAt2000();
    void getKeySet();
    void alwaysOpenIsAParseTimeFact();
    void getOutOfRangeIsSafe();
    void rowForValidatesArguments();
    void coarseDistanceFlag();
    void deviceDistanceIsSecondReferenceOnly();

    // Resets never expose a stale index or a half-applied order.
    void interleavedUpdateReferenceAndSetCandidatesKeepsEveryIndexLive();
    void interleavedUpdateReferenceAndSetCandidatesNeverShowsMidUpdateOrder();
};

void tst_toiletlistmodel::triStateMapping_data()
{
    QTest::addColumn<QString>("value");
    QTest::addColumn<int>("expected");
    QTest::newRow("absent")     << QString()                    << int(TM::TriUnknown);
    QTest::newRow("empty")      << QStringLiteral("")           << int(TM::TriUnknown);
    QTest::newRow("yes")        << QStringLiteral("yes")        << int(TM::TriYes);
    QTest::newRow("YES")        << QStringLiteral("YES")        << int(TM::TriYes);
    QTest::newRow("  yes  ")    << QStringLiteral("  yes  ")    << int(TM::TriYes);
    QTest::newRow("no")         << QStringLiteral("no")         << int(TM::TriNo);
    QTest::newRow("limited")    << QStringLiteral("limited")    << int(TM::TriUnknown);
    QTest::newRow("designated") << QStringLiteral("designated") << int(TM::TriUnknown);
    QTest::newRow("garbage")    << QStringLiteral("maybe?")     << int(TM::TriUnknown);
}

void tst_toiletlistmodel::triStateMapping()
{
    QFETCH(QString, value);
    QFETCH(int, expected);

    TM m;
    QVector<ToiletRecord> v;
    ToiletRecord r = rec(1, kLat, kLon);
    r.changingTable = value;
    r.unisex = value;
    v << r;
    m.setCandidates(v, hoursFor(v));
    m.updateReference(kLat, kLon, true);
    QCOMPARE(roleInt(m, 0, TM::ChangingTableStateRole), expected);
    QCOMPARE(roleInt(m, 0, TM::UnisexStateRole), expected);
}

void tst_toiletlistmodel::feeState_data()
{
    QTest::addColumn<QString>("fee");
    QTest::addColumn<QString>("charge");
    QTest::addColumn<int>("expected");
    QTest::newRow("absent")      << QString()             << QString()                     << int(TM::FeeUnknown);
    QTest::newRow("no")          << QStringLiteral("no")  << QString()                     << int(TM::FeeFree);
    QTest::newRow("free")        << QStringLiteral("free")<< QString()                     << int(TM::FeeFree);
    QTest::newRow("yes")         << QStringLiteral("yes") << QString()                     << int(TM::FeeCharged);
    QTest::newRow("charge only") << QString()             << QStringLiteral("0.50 EUR")    << int(TM::FeeCharged);
    QTest::newRow("donation")    << QStringLiteral("donation") << QString()                << int(TM::FeeUnknown);
}

void tst_toiletlistmodel::feeState()
{
    QFETCH(QString, fee);
    QFETCH(QString, charge);
    QFETCH(int, expected);

    TM m;
    QVector<ToiletRecord> v;
    ToiletRecord r = rec(1, kLat, kLon);
    r.fee = fee;
    r.charge = charge;
    v << r;
    m.setCandidates(v, hoursFor(v));
    QCOMPARE(roleInt(m, 0, TM::FeeStateRole), expected);
}

void tst_toiletlistmodel::wheelchairState_data()
{
    QTest::addColumn<QString>("value");
    QTest::addColumn<int>("expected");
    QTest::newRow("absent")  << QString()                 << int(TM::WheelchairUnknown);
    QTest::newRow("yes")     << QStringLiteral("yes")     << int(TM::WheelchairYes);
    QTest::newRow("limited") << QStringLiteral("limited") << int(TM::WheelchairLimited);
    QTest::newRow("no")      << QStringLiteral("no")      << int(TM::WheelchairNo);
    QTest::newRow("other")   << QStringLiteral("partial") << int(TM::WheelchairUnknown);
}

void tst_toiletlistmodel::wheelchairState()
{
    QFETCH(QString, value);
    QFETCH(int, expected);

    TM m;
    QVector<ToiletRecord> v;
    ToiletRecord r = rec(1, kLat, kLon);
    r.wheelchair = value;
    v << r;
    m.setCandidates(v, hoursFor(v));
    QCOMPARE(roleInt(m, 0, TM::WheelchairStateRole), expected);
}

void tst_toiletlistmodel::labelFallback()
{
    TM m;
    QVector<ToiletRecord> v;
    ToiletRecord named = rec(1, kLat, kLon);
    named.name = QStringLiteral("Bahnhof WC");
    named.operatorName = QStringLiteral("DB");
    ToiletRecord opOnly = rec(2, latPlus(10), kLon);
    opOnly.operatorName = QStringLiteral("Stadt Berlin");
    ToiletRecord bare = rec(3, latPlus(20), kLon);
    ToiletRecord blank = rec(4, latPlus(30), kLon);
    blank.name = QStringLiteral("   ");
    blank.operatorName = QStringLiteral("  ");
    v << named << opOnly << bare << blank;
    m.setCandidates(v, hoursFor(v));
    m.updateReference(kLat, kLon, true);

    QCOMPARE(m.data(m.index(0, 0), TM::LabelRole).toString(), QStringLiteral("Bahnhof WC"));
    QCOMPARE(m.data(m.index(1, 0), TM::LabelRole).toString(), QStringLiteral("Stadt Berlin"));
    const QString generic = m.data(m.index(2, 0), TM::LabelRole).toString();
    QVERIFY(!generic.isEmpty());
    QCOMPARE(m.data(m.index(3, 0), TM::LabelRole).toString(), generic);
}

void tst_toiletlistmodel::sortByDistance()
{
    TM m;
    QVector<ToiletRecord> v;
    v << rec(1, latPlus(500), kLon) << rec(2, latPlus(100), kLon) << rec(3, latPlus(300), kLon);
    m.setCandidates(v, hoursFor(v));
    m.updateReference(kLat, kLon, true);

    QCOMPARE(m.count(), 3);
    QCOMPARE(m.data(m.index(0, 0), TM::OsmIdRole).toLongLong(), qint64(2));
    QCOMPARE(m.data(m.index(1, 0), TM::OsmIdRole).toLongLong(), qint64(3));
    QCOMPARE(m.data(m.index(2, 0), TM::OsmIdRole).toLongLong(), qint64(1));
    QVERIFY(m.data(m.index(0, 0), TM::DistanceMRole).toDouble() > 90.0);
    QVERIFY(m.data(m.index(0, 0), TM::DistanceMRole).toDouble() < 110.0);
    // North-referenced bearing to a point due north is ~0 deg.
    const double bearing = m.data(m.index(0, 0), TM::BearingDegRole).toDouble();
    QVERIFY(bearing < 1.0 || bearing > 359.0);
}

void tst_toiletlistmodel::updateReferenceLabelsVsOrder()
{
    TM m;
    QVector<ToiletRecord> v;
    v << rec(1, latPlus(100), kLon) << rec(2, latPlus(300), kLon);
    m.setCandidates(v, hoursFor(v));
    m.updateReference(kLat, kLon, true);
    QCOMPARE(m.data(m.index(0, 0), TM::OsmIdRole).toLongLong(), qint64(1));

    QSignalSpy resetSpy(&m, SIGNAL(modelReset()));
    TST_VERIFY_SPY(resetSpy);
    QSignalSpy dataSpy(&m, SIGNAL(dataChanged(QModelIndex,QModelIndex,QVector<int>)));
    TST_VERIFY_SPY(dataSpy);

    // Move well past both without resorting: labels change, order does not
    // (the flick-safe path).
    m.updateReference(latPlus(600), kLon, false);
    QCOMPARE(m.data(m.index(0, 0), TM::OsmIdRole).toLongLong(), qint64(1));
    QCOMPARE(resetSpy.count(), 0);
    QVERIFY(dataSpy.count() > 0);
    // Distances did update.
    QVERIFY(m.data(m.index(0, 0), TM::DistanceMRole).toDouble() > 400.0);

    // Now allow the resort: the order flips.
    m.updateReference(latPlus(600), kLon, true);
    QCOMPARE(m.data(m.index(0, 0), TM::OsmIdRole).toLongLong(), qint64(2));

    // A resort that changes nothing must not reset the model (no scroll loss).
    resetSpy.clear();
    m.updateReference(latPlus(601), kLon, true);
    QCOMPARE(resetSpy.count(), 0);
}

void tst_toiletlistmodel::filterWheelchairExcludesLimitedAndUnknown()
{
    TM m;
    QVector<ToiletRecord> v;
    ToiletRecord yes = rec(1, latPlus(10), kLon);      yes.wheelchair = QStringLiteral("yes");
    ToiletRecord lim = rec(2, latPlus(20), kLon);      lim.wheelchair = QStringLiteral("limited");
    ToiletRecord no  = rec(3, latPlus(30), kLon);      no.wheelchair  = QStringLiteral("no");
    ToiletRecord unk = rec(4, latPlus(40), kLon);
    v << yes << lim << no << unk;
    m.setCandidates(v, hoursFor(v));
    m.updateReference(kLat, kLon, true);
    QCOMPARE(m.count(), 4);

    m.setFilterWheelchair(true);
    QCOMPARE(m.count(), 1);
    QCOMPARE(m.data(m.index(0, 0), TM::OsmIdRole).toLongLong(), qint64(1));
    QCOMPARE(m.candidateCount(), 4);      // input for the empty state
}

void tst_toiletlistmodel::filterChangingTable()
{
    TM m;
    QVector<ToiletRecord> v;
    ToiletRecord yes = rec(1, latPlus(10), kLon); yes.changingTable = QStringLiteral("yes");
    ToiletRecord lim = rec(2, latPlus(20), kLon); lim.changingTable = QStringLiteral("limited");
    ToiletRecord unk = rec(3, latPlus(30), kLon);
    v << yes << lim << unk;
    m.setCandidates(v, hoursFor(v));
    m.updateReference(kLat, kLon, true);
    m.setFilterChangingTable(true);
    QCOMPARE(m.count(), 1);
    QCOMPARE(m.data(m.index(0, 0), TM::OsmIdRole).toLongLong(), qint64(1));
}

void tst_toiletlistmodel::filterFree()
{
    TM m;
    QVector<ToiletRecord> v;
    ToiletRecord free = rec(1, latPlus(10), kLon); free.fee = QStringLiteral("no");
    ToiletRecord paid = rec(2, latPlus(20), kLon); paid.fee = QStringLiteral("yes");
    ToiletRecord unk  = rec(3, latPlus(30), kLon);
    v << free << paid << unk;
    m.setCandidates(v, hoursFor(v));
    m.updateReference(kLat, kLon, true);
    m.setFilterFree(true);
    QCOMPARE(m.count(), 1);
    QCOMPARE(m.data(m.index(0, 0), TM::OsmIdRole).toLongLong(), qint64(1));
}

void tst_toiletlistmodel::filterOpenNow()
{
    // Monday 2026-09-07 12:00 local.
    const qint64 nowUtc = QDateTime(QDate(2026, 9, 7), QTime(12, 0)).toMSecsSinceEpoch() / 1000;

    TM m;
    QVector<ToiletRecord> v;
    ToiletRecord open   = rec(1, latPlus(10), kLon); open.openingHours   = QStringLiteral("24/7");
    ToiletRecord closed = rec(2, latPlus(20), kLon); closed.openingHours = QStringLiteral("Su 10:00-12:00");
    ToiletRecord unk    = rec(3, latPlus(30), kLon); unk.openingHours    = QStringLiteral("sunrise-sunset");
    ToiletRecord none   = rec(4, latPlus(40), kLon);
    v << open << closed << unk << none;
    m.setCandidates(v, hoursFor(v));
    m.updateReference(kLat, kLon, true);
    m.setNow(nowUtc);

    QCOMPARE(roleInt(m, 0, TM::OpenStateRole), int(TM::OpenNow));
    QCOMPARE(roleInt(m, 1, TM::OpenStateRole), int(TM::ClosedNow));
    QCOMPARE(roleInt(m, 2, TM::OpenStateRole), int(TM::OpenUnknown));
    QCOMPARE(roleInt(m, 3, TM::OpenStateRole), int(TM::OpenUnknown));
    QCOMPARE(m.data(m.index(0, 0), TM::HasOpeningHoursRole).toBool(), true);
    QCOMPARE(m.data(m.index(3, 0), TM::HasOpeningHoursRole).toBool(), false);

    m.setFilterOpenNow(true);
    QCOMPARE(m.count(), 1);
    QCOMPARE(m.data(m.index(0, 0), TM::OsmIdRole).toLongLong(), qint64(1));
}

void tst_toiletlistmodel::filtersAnd()
{
    TM m;
    QVector<ToiletRecord> v;
    ToiletRecord both = rec(1, latPlus(10), kLon);
    both.wheelchair = QStringLiteral("yes");
    both.fee = QStringLiteral("no");
    ToiletRecord wcOnly = rec(2, latPlus(20), kLon);
    wcOnly.wheelchair = QStringLiteral("yes");
    ToiletRecord freeOnly = rec(3, latPlus(30), kLon);
    freeOnly.fee = QStringLiteral("no");
    v << both << wcOnly << freeOnly;
    m.setCandidates(v, hoursFor(v));
    m.updateReference(kLat, kLon, true);

    m.setFilterWheelchair(true);
    QCOMPARE(m.count(), 2);
    m.setFilterFree(true);
    QCOMPARE(m.count(), 1);
    QCOMPARE(m.data(m.index(0, 0), TM::OsmIdRole).toLongLong(), qint64(1));
}

void tst_toiletlistmodel::clearFiltersRestores()
{
    TM m;
    QVector<ToiletRecord> v;
    v << rec(1, latPlus(10), kLon) << rec(2, latPlus(20), kLon);
    m.setCandidates(v, hoursFor(v));
    m.updateReference(kLat, kLon, true);
    m.setFilterWheelchair(true);
    m.setFilterFree(true);
    QCOMPARE(m.count(), 0);
    QCOMPARE(m.activeFilterCount(), 2);
    m.clearFilters();
    QCOMPARE(m.count(), 2);
    QCOMPARE(m.activeFilterCount(), 0);
}

void tst_toiletlistmodel::activeFilterCountAndNames()
{
    TM m;
    QCOMPARE(m.activeFilterCount(), 0);
    QVERIFY(m.activeFilterNames().isEmpty());
    m.setFilterWheelchair(true);
    m.setFilterOpenNow(true);
    QCOMPARE(m.activeFilterCount(), 2);
    QCOMPARE(m.activeFilterNames().size(), 2);
    for (int i = 0; i < m.activeFilterNames().size(); ++i) {
        QVERIFY(!m.activeFilterNames().at(i).isEmpty());
    }
}

void tst_toiletlistmodel::truncationAt2000()
{
    TM m;
    QVector<ToiletRecord> v;
    for (int i = 0; i < 2500; ++i) {
        v << rec(i + 1, latPlus(i), kLon);
    }
    m.setCandidates(v, hoursFor(v));
    m.updateReference(kLat, kLon, true);
    QCOMPARE(m.candidateCount(), TM::kMaxCandidates);
    QCOMPARE(m.count(), TM::kMaxCandidates);
    QVERIFY(m.truncated());
}

void tst_toiletlistmodel::getKeySet()
{
    // The DetailPage binds these keys by name; the set is a contract.
    static const char *const kKeys[] = {
        "valid", "osmType", "osmId", "lat", "lon", "label", "name",
        "operatorName", "description", "fee", "charge", "feeState",
        "openingHours", "openState", "hasOpeningHours", "alwaysOpen", "access",
        "wheelchair", "wheelchairState", "changingTable",
        "changingTableState", "unisex", "unisexState", "male", "female",
        "disposal", "level", "checkDate", "fetchedAtUtc", "distanceM",
        "bearingDeg", "isCoarseDistance", "hasDeviceDistance",
        "deviceDistanceM", "deviceBearingDeg", "isCoarseDeviceDistance"
    };
    const int keyCount = int(sizeof(kKeys) / sizeof(kKeys[0]));

    TM m;
    QVector<ToiletRecord> v;
    ToiletRecord r = rec(42, latPlus(100), kLon);
    r.name = QStringLiteral("Test WC");
    r.openingHours = QStringLiteral("24/7");
    r.male = QStringLiteral("yes");
    r.female = QStringLiteral("yes");
    r.disposal = QStringLiteral("flush");
    r.level = QStringLiteral("0");
    r.checkDate = QStringLiteral("2026-01-01");
    r.access = QStringLiteral("yes");
    r.description = QStringLiteral("Near platform 3");
    v << r;
    m.setCandidates(v, hoursFor(v));
    m.updateReference(kLat, kLon, true);

    const QVariantMap map = m.get(0);
    QCOMPARE(map.size(), keyCount);
    for (int i = 0; i < keyCount; ++i) {
        QVERIFY2(map.contains(QLatin1String(kKeys[i])), kKeys[i]);
    }
    QCOMPARE(map.value(QStringLiteral("valid")).toBool(), true);
    QCOMPARE(map.value(QStringLiteral("osmId")).toLongLong(), qint64(42));
    QCOMPARE(map.value(QStringLiteral("osmType")).toString(), QStringLiteral("node"));
    QCOMPARE(map.value(QStringLiteral("openingHours")).toString(), QStringLiteral("24/7"));
    QCOMPARE(map.value(QStringLiteral("alwaysOpen")).toBool(), true);
    QCOMPARE(map.value(QStringLiteral("fetchedAtUtc")).toLongLong(), qint64(1788000000LL));
}

// get().alwaysOpen is decided at parse time and never moves with the clock;
// openState does. The cover renders the former with no timer.
void tst_toiletlistmodel::alwaysOpenIsAParseTimeFact()
{
    // Monday 2026-09-07, 12:00 (inside 08:00-20:00) and 22:00 (outside), local.
    const qint64 noon    = QDateTime(QDate(2026, 9, 7), QTime(12, 0)).toMSecsSinceEpoch() / 1000;
    const qint64 evening = QDateTime(QDate(2026, 9, 7), QTime(22, 0)).toMSecsSinceEpoch() / 1000;

    TM m;
    QVector<ToiletRecord> v;
    ToiletRecord a = rec(1, latPlus(10), kLon); a.openingHours = QStringLiteral("24/7");
    ToiletRecord b = rec(2, latPlus(20), kLon); b.openingHours = QStringLiteral("Mo-Su 00:00-24:00");
    ToiletRecord c = rec(3, latPlus(30), kLon); c.openingHours = QStringLiteral("Mo-Su 08:00-20:00");
    ToiletRecord d = rec(4, latPlus(40), kLon); d.openingHours = QStringLiteral("sunrise-sunset");
    ToiletRecord e = rec(5, latPlus(50), kLon);
    v << a << b << c << d << e;
    m.setCandidates(v, hoursFor(v));
    m.updateReference(kLat, kLon, true);
    QCOMPARE(m.count(), 5);

    const bool expected[5] = { true, true, false, false, false };

    m.setNow(noon);
    for (int i = 0; i < 5; ++i) {
        QCOMPARE(m.get(i).value(QStringLiteral("alwaysOpen")).toBool(), expected[i]);
    }
    QCOMPARE(roleInt(m, 0, TM::OpenStateRole), int(TM::OpenNow));
    QCOMPARE(roleInt(m, 1, TM::OpenStateRole), int(TM::OpenNow));
    QCOMPARE(roleInt(m, 2, TM::OpenStateRole), int(TM::OpenNow));      // bounded: inside
    QCOMPARE(roleInt(m, 3, TM::OpenStateRole), int(TM::OpenUnknown));
    QCOMPARE(roleInt(m, 4, TM::OpenStateRole), int(TM::OpenUnknown));

    m.setNow(evening);
    for (int i = 0; i < 5; ++i) {
        QCOMPARE(m.get(i).value(QStringLiteral("alwaysOpen")).toBool(), expected[i]);   // unchanged
    }
    QCOMPARE(roleInt(m, 0, TM::OpenStateRole), int(TM::OpenNow));
    QCOMPARE(roleInt(m, 1, TM::OpenStateRole), int(TM::OpenNow));
    QCOMPARE(roleInt(m, 2, TM::OpenStateRole), int(TM::ClosedNow));    // bounded: flipped
    QCOMPARE(roleInt(m, 3, TM::OpenStateRole), int(TM::OpenUnknown));
    QCOMPARE(roleInt(m, 4, TM::OpenStateRole), int(TM::OpenUnknown));
}

void tst_toiletlistmodel::getOutOfRangeIsSafe()
{
    // QML can call this with anything.
    TM m;
    QVector<ToiletRecord> v;
    v << rec(1, latPlus(10), kLon);
    m.setCandidates(v, hoursFor(v));

    const int bad[] = { -1, -1000000, 1, 2, 1000000000 };
    for (int i = 0; i < 5; ++i) {
        const QVariantMap map = m.get(bad[i]);
        QCOMPARE(map.size(), 1);
        QCOMPARE(map.value(QStringLiteral("valid")).toBool(), false);
    }
    // An empty model: row 0 is out of range too.
    TM empty;
    QCOMPARE(empty.get(0).value(QStringLiteral("valid")).toBool(), false);
}

void tst_toiletlistmodel::rowForValidatesArguments()
{
    TM m;
    QVector<ToiletRecord> v;
    v << rec(7, latPlus(10), kLon) << rec(8, latPlus(20), kLon);
    m.setCandidates(v, hoursFor(v));
    m.updateReference(kLat, kLon, true);

    QCOMPARE(m.rowFor(QStringLiteral("node"), 7), 0);
    QCOMPARE(m.rowFor(QStringLiteral("node"), 8), 1);
    QCOMPARE(m.rowFor(QStringLiteral("way"), 7), -1);
    QCOMPARE(m.rowFor(QString(), 7), -1);
    QCOMPARE(m.rowFor(QStringLiteral("node"), 0), -1);
    QCOMPARE(m.rowFor(QStringLiteral("node"), -5), -1);
    QCOMPARE(m.rowFor(QStringLiteral("node"), 99999), -1);
}

void tst_toiletlistmodel::coarseDistanceFlag()
{
    TM m;
    QVector<ToiletRecord> v;
    v << rec(1, latPlus(100), kLon);
    m.setCandidates(v, hoursFor(v));
    m.updateReference(kLat, kLon, true);

    // Unknown accuracy is NOT coarse.
    m.setReferenceAccuracy(qQNaN());
    QCOMPARE(m.data(m.index(0, 0), TM::IsCoarseDistanceRole).toBool(), false);
    m.setReferenceAccuracy(15.0);
    QCOMPARE(m.data(m.index(0, 0), TM::IsCoarseDistanceRole).toBool(), false);
    m.setReferenceAccuracy(1000.0);
    QCOMPARE(m.data(m.index(0, 0), TM::IsCoarseDistanceRole).toBool(), true);
    QCOMPARE(m.get(0).value(QStringLiteral("isCoarseDistance")).toBool(), true);
}

void tst_toiletlistmodel::deviceDistanceIsSecondReferenceOnly()
{
    // Map-centre search: the list is sorted by, and its roles measure from,
    // the map centre. The device's fix only adds get()'s device* keys.
    TM m;
    QVector<ToiletRecord> v;
    v << rec(1, latPlus(100), kLon) << rec(2, latPlus(300), kLon);
    m.setCandidates(v, hoursFor(v));
    m.updateReference(kLat, kLon, true);            // the map centre

    QCOMPARE(m.get(0).value(QStringLiteral("hasDeviceDistance")).toBool(), false);
    QCOMPARE(m.get(0).value(QStringLiteral("deviceDistanceM")).toDouble(), -1.0);

    QSignalSpy changed(&m, SIGNAL(dataChanged(QModelIndex,QModelIndex,QVector<int>)));
    QVERIFY(changed.isValid());
    m.setDeviceReference(latPlus(1000), kLon, 15.0); // 1 km north of the centre
    QCOMPARE(changed.count(), 1);

    const QVariantMap first = m.get(0);             // 100 m north of the centre
    QCOMPARE(first.value(QStringLiteral("hasDeviceDistance")).toBool(), true);
    QVERIFY(qAbs(first.value(QStringLiteral("distanceM")).toDouble() - 100.0) < 1.0);
    QVERIFY(qAbs(first.value(QStringLiteral("deviceDistanceM")).toDouble() - 900.0) < 2.0);
    // The toilet is south of the device, north of the centre.
    QVERIFY(qAbs(first.value(QStringLiteral("deviceBearingDeg")).toDouble() - 180.0) < 1.0);
    QVERIFY(first.value(QStringLiteral("bearingDeg")).toDouble() < 1.0
            || first.value(QStringLiteral("bearingDeg")).toDouble() > 359.0);
    QCOMPARE(first.value(QStringLiteral("isCoarseDeviceDistance")).toBool(), false);
    // The sort and the list's roles did not move.
    QCOMPARE(m.get(0).value(QStringLiteral("osmId")).toLongLong(), qint64(1));
    QVERIFY(qAbs(m.data(m.index(0, 0), TM::DistanceMRole).toDouble() - 100.0) < 1.0);

    // Under kDeviceRenotifyM of movement: no re-notification.
    m.setDeviceReference(latPlus(1003), kLon, 15.0);
    QCOMPARE(changed.count(), 1);
    // Far enough, or a coarse flip: re-notified.
    m.setDeviceReference(latPlus(1020), kLon, 15.0);
    QCOMPARE(changed.count(), 2);
    m.setDeviceReference(latPlus(1020), kLon, 500.0);
    QCOMPARE(changed.count(), 3);
    QCOMPARE(m.get(0).value(QStringLiteral("isCoarseDeviceDistance")).toBool(), true);

    // A walk in 3 m steps re-notifies once it is 10 m from the last notified
    // point, even though each step alone is under 10 m.
    const int before = changed.count();
    for (int i = 1; i <= 4; ++i) {
        m.setDeviceReference(latPlus(1020 + 3 * i), kLon, 500.0);
    }
    QCOMPARE(changed.count(), before + 1);        // at +12 m
    QVERIFY(qAbs(m.get(0).value(QStringLiteral("deviceDistanceM")).toDouble()
                 - (1020.0 + 12.0 - 100.0)) < 2.0);
    const int afterWalk = changed.count();

    // Invalid input is ignored.
    m.setDeviceReference(qQNaN(), kLon, 15.0);
    QCOMPARE(changed.count(), afterWalk);

    m.clearDeviceReference();
    QCOMPARE(changed.count(), afterWalk + 1);
    QCOMPARE(m.get(0).value(QStringLiteral("hasDeviceDistance")).toBool(), false);
    m.clearDeviceReference();                       // idempotent, silent
    QCOMPARE(changed.count(), afterWalk + 1);
}

// ToiletListModel resets fully in setCandidates(), clear() and rebuild().
// These tests check the two invariants that gives:
//
//   (1) every visible index addresses a live candidate: no index is out of
//       range and no row reads a stale entry;
//   (2) the filtered/sorted ordering is never observable mid-update: nothing
//       between beginResetModel() and endResetModel() is visible.
//
// Both are read through the real public API from inside the model's real
// signals, so an interleaving is actually observed. 13 rows are replaced by
// 8, so a surviving stale index would be out of range.

void tst_toiletlistmodel::interleavedUpdateReferenceAndSetCandidatesKeepsEveryIndexLive()
{
    TM m;

    // 13 candidates, ascending distance, ids 101..113.
    QVector<ToiletRecord> first;
    QSet<qint64> firstIds;
    for (int i = 0; i < 13; ++i) {
        ToiletRecord r = rec(101 + i, latPlus(50.0 * (i + 1)), kLon);
        // Only the far half is free, so m_visible is a strict subset holding
        // high indices into m_candidates -- exactly the ones a smaller
        // replacement invalidates.
        r.fee = (i >= 6) ? QStringLiteral("no") : QStringLiteral("yes");
        first << r;
        firstIds.insert(r.osmId);
    }
    m.setCandidates(first, hoursFor(first));
    m.updateReference(kLat, kLon, true);
    m.setFilterFree(true);
    QCOMPARE(m.rowCount(), 7);
    QCOMPARE(m.candidateCount(), 13);
    QCOMPARE(m.data(m.index(0, 0), TM::OsmIdRole).toLongLong(), qint64(107));

    // 8 candidates, different ids, and deliberately in the opposite
    // geographic order, so a surviving index would be both out of range and
    // wrongly ordered rather than accidentally plausible.
    QVector<ToiletRecord> second;
    QSet<qint64> secondIds;
    for (int i = 0; i < 8; ++i) {
        ToiletRecord r = rec(901 - i, latPlus(50.0 * (8 - i)), kLon);
        r.fee = QStringLiteral("no");
        second << r;
        secondIds.insert(r.osmId);
    }
    QVector<QSet<qint64> > live;
    live << firstIds << secondIds;

    Watcher w;
    bool interleaved = false;

    QObject::connect(&m, &TM::modelAboutToBeReset, [&]() {
        w.inReset = true;
        ++w.aboutTo;
        w.obs.append(snap(m));
        w.where << QStringLiteral("modelAboutToBeReset");
    });
    QObject::connect(&m, &TM::modelReset, [&]() {
        w.inReset = false;
        ++w.reset;
        w.obs.append(snap(m));
        w.where << QStringLiteral("modelReset");
        // The interleave: a reader reacting to the reset pushes a new
        // reference position back into the model before setCandidates() has
        // returned. The new position reverses the distance order, so this
        // drives a nested rebuild(). Once only.
        if (!interleaved) {
            interleaved = true;
            m.updateReference(latPlus(5000.0), kLon, true);
            w.obs.append(snap(m));
            w.where << QStringLiteral("after re-entrant updateReference");
        }
    });
    QObject::connect(&m, &TM::countChanged, [&]() {
        ++w.counts;
        if (w.inReset) w.escapees << QStringLiteral("countChanged");
        w.obs.append(snap(m));
        w.where << QStringLiteral("countChanged");
    });
    QObject::connect(&m, &TM::candidateCountChanged, [&]() {
        if (w.inReset) w.escapees << QStringLiteral("candidateCountChanged");
        w.obs.append(snap(m));
        w.where << QStringLiteral("candidateCountChanged");
    });
    QObject::connect(&m, &TM::listRebuilt, [&]() {
        ++w.rebuilt;
        if (w.inReset) w.escapees << QStringLiteral("listRebuilt");
        w.obs.append(snap(m));
        w.where << QStringLiteral("listRebuilt");
    });
    QObject::connect(&m, &TM::dataChanged, [&]() {
        if (w.inReset) w.escapees << QStringLiteral("dataChanged");
        w.obs.append(snap(m));
        w.where << QStringLiteral("dataChanged");
    });

    m.setCandidates(second, hoursFor(second));

    // The case may not pass vacuously: the handlers must have run, the
    // interleave must have happened, and it must have caused its own reset.
    QVERIFY2(w.aboutTo >= 2 && w.reset >= 2 && w.counts >= 1 && w.rebuilt >= 1,
             "the re-entrant updateReference() should have nested its own reset "
             "inside the replacement -- without that there is no interleaving");
    QVERIFY(interleaved);
    QVERIFY2(w.obs.size() >= 8, qPrintable(QStringLiteral("only %1 observations")
                                           .arg(w.obs.size())));

    // (1) Every observation -- including the ones taken from inside the nested
    //     reset -- addresses live candidates only.
    for (int i = 0; i < w.obs.size(); ++i) {
        const QString bad = whyUnsound(w.obs.at(i), live);
        QVERIFY2(bad.isEmpty(),
                 qPrintable(QStringLiteral("observation %1 at %2: %3")
                            .arg(i).arg(w.where.at(i)).arg(bad)));
    }

    // (2) No reader was ever invited to look while a reset was open.
    QVERIFY2(w.escapees.isEmpty(),
             qPrintable(QStringLiteral("signal(s) emitted inside the reset window: ")
                        + w.escapees.join(QStringLiteral(", "))));

    // The model really did change underneath all of that, and settled sorted.
    QCOMPARE(m.rowCount(), 8);
    QCOMPARE(m.candidateCount(), 8);
    const Snapshot after = snap(m);
    QVERIFY(whyUnsound(after, live).isEmpty());
    QVERIFY(distanceSorted(after));
    QVERIFY(secondIds.contains(after.ids.at(0)));
}

void tst_toiletlistmodel::interleavedUpdateReferenceAndSetCandidatesNeverShowsMidUpdateOrder()
{
    TM m;

    QVector<ToiletRecord> first;
    QSet<qint64> firstIds;
    for (int i = 0; i < 13; ++i) {
        first << rec(101 + i, latPlus(50.0 * (i + 1)), kLon);
        firstIds.insert(first.last().osmId);
    }
    m.setCandidates(first, hoursFor(first));
    m.updateReference(kLat, kLon, true);
    QCOMPARE(m.rowCount(), 13);

    QVector<ToiletRecord> second;
    QSet<qint64> secondIds;
    for (int i = 0; i < 8; ++i) {
        second << rec(901 - i, latPlus(50.0 * (8 - i)), kLon);
        secondIds.insert(second.last().osmId);
    }
    QVector<QSet<qint64> > live;
    live << firstIds << secondIds;

    Watcher w;
    QObject::connect(&m, &TM::modelAboutToBeReset, [&]() {
        w.inReset = true;
        ++w.aboutTo;
        w.obs.append(snap(m));
        w.where << QStringLiteral("modelAboutToBeReset");
    });
    QObject::connect(&m, &TM::modelReset, [&]() {
        w.inReset = false;
        ++w.reset;
        w.obs.append(snap(m));
        w.where << QStringLiteral("modelReset");
    });
    QObject::connect(&m, &TM::countChanged, [&]() {
        ++w.counts;
        if (w.inReset) w.escapees << QStringLiteral("countChanged");
        w.obs.append(snap(m));
        w.where << QStringLiteral("countChanged");
    });
    QObject::connect(&m, &TM::candidateCountChanged, [&]() {
        if (w.inReset) w.escapees << QStringLiteral("candidateCountChanged");
        w.obs.append(snap(m));
        w.where << QStringLiteral("candidateCountChanged");
    });
    QObject::connect(&m, &TM::listRebuilt, [&]() {
        ++w.rebuilt;
        if (w.inReset) w.escapees << QStringLiteral("listRebuilt");
        w.obs.append(snap(m));
        w.where << QStringLiteral("listRebuilt");
    });
    QObject::connect(&m, &TM::dataChanged, [&]() {
        if (w.inReset) w.escapees << QStringLiteral("dataChanged");
        w.obs.append(snap(m));
        w.where << QStringLiteral("dataChanged");
    });

    const Snapshot before = snap(m);

    // A result-set replacement followed immediately by a re-sort: two
    // resets back to back through the real API.
    m.setCandidates(second, hoursFor(second));
    const Snapshot afterReplace = snap(m);
    m.updateReference(latPlus(5000.0), kLon, true);      // reverses the order
    const Snapshot afterResort = snap(m);

    QVERIFY2(w.aboutTo >= 2 && w.reset >= 2,
             "both the replacement and the re-sort should have reset the model");
    QCOMPARE(w.aboutTo, w.reset);

    // (2) Nothing is observable mid-update: no other signal is emitted
    //     between modelAboutToBeReset and modelReset.
    QVERIFY2(w.escapees.isEmpty(),
             qPrintable(QStringLiteral("signal(s) emitted inside the reset window: ")
                        + w.escapees.join(QStringLiteral(", "))));

    // The only two observable moments of the replacement are its two
    // consistent endpoints, exactly.
    const int a0 = w.nth(QStringLiteral("modelAboutToBeReset"), 0);
    const int r0 = w.nth(QStringLiteral("modelReset"), 0);
    QVERIFY(a0 >= 0 && r0 >= 0);
    QVERIFY2(sameSnapshot(w.obs.at(a0), before),
             qPrintable(QStringLiteral("at modelAboutToBeReset the model was already "
                                       "part-way through: ") + idsOf(w.obs.at(a0))));
    QVERIFY2(sameSnapshot(w.obs.at(r0), afterReplace),
             qPrintable(QStringLiteral("at modelReset the model was not yet settled: ")
                        + idsOf(w.obs.at(r0))));

    // Same for the re-sort, as an ordering property (updateReference()
    // recomputes distances before re-sorting): the order when the window
    // opens is the previous settled order, and when it closes the new one.
    const int a1 = w.nth(QStringLiteral("modelAboutToBeReset"), 1);
    const int r1 = w.nth(QStringLiteral("modelReset"), 1);
    QVERIFY(a1 >= 0 && r1 >= 0);
    QCOMPARE(w.obs.at(a1).ids, afterReplace.ids);
    QCOMPARE(w.obs.at(r1).ids, afterResort.ids);

    // (1) holds at every observation, from every signal.
    for (int i = 0; i < w.obs.size(); ++i) {
        const QString bad = whyUnsound(w.obs.at(i), live);
        QVERIFY2(bad.isEmpty(),
                 qPrintable(QStringLiteral("observation %1 at %2: %3")
                            .arg(i).arg(w.where.at(i)).arg(bad)));
    }

    // Every settled state is sorted, and the re-sort really did re-sort.
    QVERIFY(distanceSorted(before));
    QVERIFY(distanceSorted(afterReplace));
    QVERIFY(distanceSorted(afterResort));
    QCOMPARE(afterResort.rowCount, 8);
    QCOMPARE(afterResort.candidateCount, 8);
    QVERIFY(afterResort.ids != afterReplace.ids);
}

// The QML-visible surface of ToiletListModel is exactly the allowlisted one
// (tests/qmlsurface/QmlSurfaceAllowlist.h).
void tst_toiletlistmodel::qmlSurfaceIsExactlyTheAllowlist()
{
    {
        QString why;
        QVERIFY2(assertQmlSurface(ToiletListModel::staticMetaObject, &why), qPrintable(why));
    }
}

QTEST_APPLESS_MAIN(tst_toiletlistmodel)
#include "tst_toiletlistmodel.moc"
