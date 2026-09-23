// QueryPolicy on a simulated timeline. No real clock is read: every Context
// carries an explicit monotonic millisecond value and wall-clock second, so
// the tests can prove the floors use the monotonic clock only.

#include <QtTest>

#include "geo/GeoMath.h"
#include "search/QueryPolicy.h"
#include "support/TestWiring.h"

typedef QueryPolicy QP;

namespace {

const qint64 kNowUtc = 1788000000LL;   // fixed wall clock for the whole suite
const double kLat = 52.5200;
const double kLon = 13.4050;

PositionSample sampleAt(double lat, double lon, double acc = 5.0)
{
    PositionSample s;
    s.lat = lat;
    s.lon = lon;
    s.accuracyM = acc;
    s.utc = kNowUtc;
    s.valid = true;
    return s;
}

// Moves `metres` due north of (lat, lon).
double latPlusMetres(double lat, double metres)
{
    return lat + metres / 111320.0;
}

QP::Context baseContext(qint64 monotonicMs, int radiusM = 1000)
{
    QP::Context c;
    c.nowMonotonicMs = monotonicMs;
    c.nowUtc = kNowUtc;
    c.radiusM = radiusM;
    c.hasSortReference = true;
    c.sortLat = kLat;
    c.sortLon = kLon;
    c.hasQueryReference = true;
    c.queryLat = kLat;
    c.queryLon = kLon;
    c.hasLabelReference = true;
    c.labelLat = kLat;
    c.labelLon = kLon;
    c.lastAutoQueryMonotonicMs = 0;
    c.lastManualQueryMonotonicMs = 0;
    c.lastLabelMonotonicMs = 0;
    return c;
}

FetchedArea areaCovering(double lat, double lon, int radiusM, qint64 fetchedAt)
{
    FetchedArea a;
    a.areaKey = QStringLiteral("g:0:0:r") + QString::number(radiusM);
    a.box = GeoMath::queryBox(GeoMath::snapCentre(lat, lon), radiusM);
    a.radiusM = radiusM;
    a.fetchedAtUtc = fetchedAt;
    a.elementCount = 3;
    return a;
}

} // namespace

class tst_querypolicy : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { TST_INSTALL_WIRING_MESSAGE_HANDLER(); }
    void keyFormat();
    void labelThreshold();
    void labelTimeFloor();
    void resortThreshold();
    void resortAccuracyMax();
    void requeryThreshold_data();
    void requeryThreshold();
    void requeryAccuracyMax();
    void requeryAutoFloor();
    void requerySuppressedByCoverage();
    void resumeWithFreshCoverageIsNone();
    void staleCoverageDoesNotSuppress();
    void backoffBlocksAuto();
    void manualFloor();
    void manualHonoursBackoff();
    void manualIgnoresCoverage();
    void backoffSchedule_data();
    void backoffSchedule();
    // backoff ladder and served-pause caps
    void theLadderIsSixtyOneTwentyThreeHundredAndCapsAtThreeHundred();
    void aServedPauseIsHonouredUpToItsOwnCap_data();
    void aServedPauseIsHonouredUpToItsOwnCap();
    void theTwoCapsAreDistinctAndTheServedOneMatchesTheTileChannel();
    void backoffClasses_data();
    void backoffClasses();
    void badResponseThreeTimes();
    void monotonicNotWallClock();
};

void tst_querypolicy::keyFormat()
{
    const GeoMath::Snapped s = QP::snapCentre(kLat, kLon);
    const QueryKey key = QP::keyFor(s, 1000);
    // Integers only: no '.' anywhere in the key.
    QVERIFY(!key.contains(QLatin1Char('.')));
    QCOMPARE(key, QStringLiteral("g:%1:%2:r1000").arg(s.latIdx).arg(s.lonIdx));

    // Negative coordinates must still produce an integer key.
    const GeoMath::Snapped south = QP::snapCentre(-33.8688, -151.2093);
    QVERIFY(!QP::keyFor(south, 500).contains(QLatin1Char('.')));

    // The same cell + radius always yields the same key (cache reuse).
    QCOMPARE(QP::keyFor(QP::snapCentre(kLat + 0.001, kLon + 0.001), 1000), key);
}

void tst_querypolicy::labelThreshold()
{
    QP::Context c = baseContext(10000);
    // 9 m: below the 10 m label threshold.
    QVERIFY(!QP::labelsNeedUpdate(sampleAt(latPlusMetres(kLat, 9.0), kLon), c));
    // 11 m: above it.
    QVERIFY(QP::labelsNeedUpdate(sampleAt(latPlusMetres(kLat, 11.0), kLon), c));
    // No reference at all: always update.
    c.hasLabelReference = false;
    QVERIFY(QP::labelsNeedUpdate(sampleAt(kLat, kLon), c));
}

void tst_querypolicy::labelTimeFloor()
{
    QP::Context c = baseContext(1000);
    c.lastLabelMonotonicMs = 0;
    // 1 s since the last label update, 1 km of movement: still too soon.
    QVERIFY(!QP::labelsNeedUpdate(sampleAt(latPlusMetres(kLat, 1000.0), kLon), c));
    c.nowMonotonicMs = 2000;
    QVERIFY(QP::labelsNeedUpdate(sampleAt(latPlusMetres(kLat, 1000.0), kLon), c));
}

void tst_querypolicy::resortThreshold()
{
    QP::Context c = baseContext(120000);
    c.freshAreas.append(areaCovering(kLat, kLon, 1000, kNowUtc - 60));   // suppress requery

    QCOMPARE(int(QP::decideAuto(sampleAt(latPlusMetres(kLat, 49.0), kLon), c)), int(QP::None));
    QCOMPARE(int(QP::decideAuto(sampleAt(latPlusMetres(kLat, 51.0), kLon), c)), int(QP::Resort));

    // No sort reference yet: always re-sort.
    c.hasSortReference = false;
    QCOMPARE(int(QP::decideAuto(sampleAt(kLat, kLon), c)), int(QP::Resort));
}

void tst_querypolicy::resortAccuracyMax()
{
    QP::Context c = baseContext(120000);
    c.freshAreas.append(areaCovering(kLat, kLon, 1000, kNowUtc - 60));

    // A 1 km-accuracy (cell-based) fix must not re-sort on 60 m of jitter:
    // the threshold is max(50 m, accuracy) = 1000 m.
    QCOMPARE(int(QP::decideAuto(sampleAt(latPlusMetres(kLat, 60.0), kLon, 1000.0), c)), int(QP::None));
    QCOMPARE(int(QP::decideAuto(sampleAt(latPlusMetres(kLat, 1100.0), kLon, 1000.0), c)), int(QP::Resort));

    // An unknown accuracy (NaN) must read as 0, not poison the comparison.
    QCOMPARE(int(QP::decideAuto(sampleAt(latPlusMetres(kLat, 60.0), kLon, qQNaN()), c)), int(QP::Resort));
}

void tst_querypolicy::requeryThreshold_data()
{
    QTest::addColumn<int>("radius");
    QTest::addColumn<double>("moved");
    QTest::addColumn<int>("expected");

    // d_query >= r/3
    QTest::newRow("500 under")  << 500  << 160.0  << int(QP::Resort);
    QTest::newRow("500 over")   << 500  << 175.0  << int(QP::Requery);
    QTest::newRow("1000 under") << 1000 << 330.0  << int(QP::Resort);
    QTest::newRow("1000 over")  << 1000 << 340.0  << int(QP::Requery);
    QTest::newRow("2000 under") << 2000 << 660.0  << int(QP::Resort);
    QTest::newRow("2000 over")  << 2000 << 675.0  << int(QP::Requery);
    QTest::newRow("5000 under") << 5000 << 1660.0 << int(QP::Resort);
    QTest::newRow("5000 over")  << 5000 << 1680.0 << int(QP::Requery);
}

void tst_querypolicy::requeryThreshold()
{
    QFETCH(int, radius);
    QFETCH(double, moved);
    QFETCH(int, expected);

    QP::Context c = baseContext(120000, radius);
    // No fresh coverage anywhere, so only the distance rule decides.
    QCOMPARE(int(QP::decideAuto(sampleAt(latPlusMetres(kLat, moved), kLon), c)), expected);
}

void tst_querypolicy::requeryAccuracyMax()
{
    // threshold = max(r/3, accuracy). With r = 500 (r/3 = 167 m) and a
    // 400 m accuracy, 300 m of movement must NOT spend a request.
    QP::Context c = baseContext(120000, 500);
    // 300 m is also under the re-sort threshold max(50 m, 400 m), so the
    // whole decision is None -- a coarse fix does no work at all here.
    QCOMPARE(int(QP::decideAuto(sampleAt(latPlusMetres(kLat, 300.0), kLon, 400.0), c)), int(QP::None));
    QCOMPARE(int(QP::decideAuto(sampleAt(latPlusMetres(kLat, 450.0), kLon, 400.0), c)), int(QP::Requery));
}

void tst_querypolicy::requeryAutoFloor()
{
    // 60 s floor between automatic queries, on the monotonic clock.
    QP::Context c = baseContext(0, 1000);
    c.lastAutoQueryMonotonicMs = 0;

    c.nowMonotonicMs = 59999;
    QCOMPARE(int(QP::decideAuto(sampleAt(latPlusMetres(kLat, 5000.0), kLon), c)), int(QP::Resort));

    c.nowMonotonicMs = 60000;
    QCOMPARE(int(QP::decideAuto(sampleAt(latPlusMetres(kLat, 5000.0), kLon), c)), int(QP::Requery));

    // Never queried before: the floor does not apply.
    c.nowMonotonicMs = 100;
    c.lastAutoQueryMonotonicMs = -1;
    QCOMPARE(int(QP::decideAuto(sampleAt(latPlusMetres(kLat, 5000.0), kLon), c)), int(QP::Requery));
}

void tst_querypolicy::requerySuppressedByCoverage()
{
    QP::Context c = baseContext(120000, 1000);
    const double lat = latPlusMetres(kLat, 5000.0);
    // Without coverage: Requery.
    QCOMPARE(int(QP::decideAuto(sampleAt(lat, kLon), c)), int(QP::Requery));
    // With a fresh box covering the new circle: Resort only.
    c.freshAreas.append(areaCovering(lat, kLon, 1000, kNowUtc - 3600));
    QCOMPARE(int(QP::decideAuto(sampleAt(lat, kLon), c)), int(QP::Resort));
    QVERIFY(QP::circleCovered(lat, kLon, 1000, c.freshAreas, kNowUtc));
    // A larger circle is not covered by that box.
    QVERIFY(!QP::circleCovered(lat, kLon, 5000, c.freshAreas, kNowUtc));
}

void tst_querypolicy::resumeWithFreshCoverageIsNone()
{
    // App resumed; the device has not moved and coverage is 3 h old.
    QP::Context c = baseContext(9999999, 1000);
    c.freshAreas.append(areaCovering(kLat, kLon, 1000, kNowUtc - 3 * 3600));
    QCOMPARE(int(QP::decideAuto(sampleAt(kLat, kLon), c)), int(QP::None));
}

void tst_querypolicy::staleCoverageDoesNotSuppress()
{
    QP::Context c = baseContext(120000, 1000);
    const double lat = latPlusMetres(kLat, 5000.0);
    // 24 h + 1 s old: still shown, but not fresh enough to suppress a query.
    c.freshAreas.append(areaCovering(lat, kLon, 1000, kNowUtc - QP::kFreshnessSeconds - 1));
    QVERIFY(!QP::circleCovered(lat, kLon, 1000, c.freshAreas, kNowUtc));
    QCOMPARE(int(QP::decideAuto(sampleAt(lat, kLon), c)), int(QP::Requery));

    // A future-dated row (clock step / hand-edited DB) is not "infinitely
    // fresh" -- it must not wedge the app offline.
    c.freshAreas.clear();
    c.freshAreas.append(areaCovering(lat, kLon, 1000, kNowUtc + 100000));
    QVERIFY(!QP::circleCovered(lat, kLon, 1000, c.freshAreas, kNowUtc));
}

void tst_querypolicy::backoffBlocksAuto()
{
    QP::Context c = baseContext(120000, 1000);
    c.retryAvailableAtUtc = kNowUtc + 120;
    QVERIFY(QP::inBackoff(c));
    // Movement that would otherwise requery yields Resort while in backoff.
    QCOMPARE(int(QP::decideAuto(sampleAt(latPlusMetres(kLat, 5000.0), kLon), c)), int(QP::Resort));
    c.retryAvailableAtUtc = kNowUtc;         // deadline reached
    QVERIFY(!QP::inBackoff(c));
    QCOMPARE(int(QP::decideAuto(sampleAt(latPlusMetres(kLat, 5000.0), kLon), c)), int(QP::Requery));
}

void tst_querypolicy::manualFloor()
{
    QP::Context c = baseContext(0);
    c.lastManualQueryMonotonicMs = 0;

    c.nowMonotonicMs = 9999;
    QCOMPARE(int(QP::decideManual(c)), int(QP::None));
    c.nowMonotonicMs = 10000;
    QCOMPARE(int(QP::decideManual(c)), int(QP::Requery));

    // First ever manual refresh: no floor.
    c.lastManualQueryMonotonicMs = -1;
    c.nowMonotonicMs = 1;
    QCOMPARE(int(QP::decideManual(c)), int(QP::Requery));

    // A request already in flight: the pulley shows Cancel, not Refresh.
    c.busy = true;
    QCOMPARE(int(QP::decideManual(c)), int(QP::None));
}

void tst_querypolicy::manualHonoursBackoff()
{
    QP::Context c = baseContext(100000);
    c.lastManualQueryMonotonicMs = 0;
    c.retryAvailableAtUtc = kNowUtc + 30;
    QCOMPARE(int(QP::decideManual(c)), int(QP::None));
}

void tst_querypolicy::manualIgnoresCoverage()
{
    // A manual refresh bypasses freshness entirely.
    QP::Context c = baseContext(100000);
    c.lastManualQueryMonotonicMs = 0;
    c.freshAreas.append(areaCovering(kLat, kLon, 1000, kNowUtc - 60));
    QCOMPARE(int(QP::decideManual(c)), int(QP::Requery));
}

void tst_querypolicy::backoffSchedule_data()
{
    QTest::addColumn<int>("failures");
    QTest::addColumn<int>("retryAfter");
    QTest::addColumn<int>("expected");

    // The ladder is {60, 120, 300, 300, ...}. Rung 1 equals the 60 s floor
    // between automatic queries; a shorter rung would be incoherent.
    QTest::newRow("n1")  << 1 << 0 << 60;
    QTest::newRow("n2")  << 2 << 0 << 120;
    QTest::newRow("n3")  << 3 << 0 << 300;
    QTest::newRow("n4")  << 4 << 0 << 300;
    QTest::newRow("n5")  << 5 << 0 << 300;
    QTest::newRow("n20") << 20 << 0 << 300;

    // A served pause wins when larger and has its own cap
    // (kServedPauseCapSeconds = 3600), not the ladder's.
    QTest::newRow("retry 90 at n1")     << 1 << 90    << 90;
    QTest::newRow("retry 10 at n1")     << 1 << 10    << 60;   // schedule wins
    QTest::newRow("retry 1200")         << 1 << 1200  << 1200; // NOT clamped to 300
    QTest::newRow("retry 3600")         << 1 << 3600  << 3600; // honoured in full
    QTest::newRow("retry 99999")        << 1 << 99999 << 3600; // served cap
    QTest::newRow("retry 300")          << 1 << 300   << 300;
    // "No served pause" arrives as 0: OverpassClient::retryAfterSeconds()
    // returns 0, never -1, for an absent, unparseable, negative or HTTP-date
    // header. -1 is tested too: the predicate is `> 0`, so a garbled value
    // must fall back to the schedule rather than shorten it.
    QTest::newRow("date form -> 0")     << 2 << 0     << 120;
    QTest::newRow("absent -> 0")        << 2 << 0     << 120;
    QTest::newRow("negative -1")        << 2 << -1    << 120;
    QTest::newRow("negative -5")        << 2 << -5    << 120;
}

void tst_querypolicy::backoffSchedule()
{
    QFETCH(int, failures);
    QFETCH(int, retryAfter);
    QFETCH(int, expected);
    QCOMPARE(QP::backoffSeconds(failures, retryAfter), expected);
}

void tst_querypolicy::backoffClasses_data()
{
    QTest::addColumn<int>("cls");
    QTest::addColumn<bool>("backs");
    QTest::addColumn<bool>("autoRetry");

    QTest::newRow("NoRoute")        << int(QP::NoRoute)        << false << false;
    QTest::newRow("Dns")            << int(QP::Dns)            << false << false;
    QTest::newRow("Tls")            << int(QP::Tls)            << false << false;
    QTest::newRow("Timeout")        << int(QP::Timeout)        << true  << true;
    QTest::newRow("RateLimited")    << int(QP::RateLimited)    << true  << true;
    QTest::newRow("GatewayTimeout") << int(QP::GatewayTimeout) << true  << true;
    QTest::newRow("ServerError")    << int(QP::ServerError)    << true  << true;
    QTest::newRow("BadResponse")    << int(QP::BadResponse)    << true  << true;
    QTest::newRow("Cancelled")      << int(QP::Cancelled)      << false << false;
}

void tst_querypolicy::backoffClasses()
{
    QFETCH(int, cls);
    QFETCH(bool, backs);
    QFETCH(bool, autoRetry);
    QCOMPARE(QP::backsOff(cls), backs);
    QCOMPARE(QP::autoRetries(cls), autoRetry);
}

void tst_querypolicy::badResponseThreeTimes()
{
    // Three consecutive BadResponse -> 300 s.
    QVERIFY(QP::backsOff(int(QP::BadResponse)));
    QCOMPARE(QP::backoffSeconds(1, 0), 60);
    QCOMPARE(QP::backoffSeconds(2, 0), 120);
    QCOMPARE(QP::backoffSeconds(3, 0), 300);
}

// ---- the two caps -----------------------------------------------------

// The ladder caps at 300 s: the 4th and the 10th consecutive failure both
// charge 300.
void tst_querypolicy::theLadderIsSixtyOneTwentyThreeHundredAndCapsAtThreeHundred()
{
    const int expected[10] = { 60, 120, 300, 300, 300, 300, 300, 300, 300, 300 };
    for (int n = 1; n <= 10; ++n) {
        QVERIFY2(QP::backoffSeconds(n, 0) == expected[n - 1],
                 qPrintable(QStringLiteral("failure %1 charged %2 s, expected %3 s")
                                .arg(n).arg(QP::backoffSeconds(n, 0)).arg(expected[n - 1])));
    }
    QCOMPARE(QP::backoffSeconds(4, 0), 300);
    QCOMPARE(QP::backoffSeconds(10, 0), 300);
    QCOMPARE(QP::kLadderCapSeconds, 300);

    // Non-decreasing, and rung 1 is never shorter than the floor the app
    // imposes on itself when nothing is wrong (kAutoQueryFloorMs = 60 s).
    for (int n = 2; n <= 20; ++n) {
        QVERIFY(QP::backoffSeconds(n, 0) >= QP::backoffSeconds(n - 1, 0));
    }
    QCOMPARE(qint64(QP::backoffSeconds(1, 0)) * 1000, QP::kAutoQueryFloorMs);

    // A 0 or negative consecutiveFailures is clamped up to rung 1, never
    // to "no pause at all".
    QCOMPARE(QP::backoffSeconds(0, 0), 60);
    QCOMPARE(QP::backoffSeconds(-7, 0), 60);
}

void tst_querypolicy::aServedPauseIsHonouredUpToItsOwnCap_data()
{
    QTest::addColumn<int>("retryAfter");
    QTest::addColumn<int>("expected");

    // For every served R up to kServedPauseCapSeconds, the result is >= R.
    QTest::newRow("R=1")    << 1     << 60;      // ladder is larger
    QTest::newRow("R=60")   << 60    << 60;
    QTest::newRow("R=61")   << 61    << 61;
    QTest::newRow("R=300")  << 300   << 300;
    QTest::newRow("R=301")  << 301   << 301;     // not clamped to 300
    QTest::newRow("R=600")  << 600   << 600;
    QTest::newRow("R=1200") << 1200  << 1200;
    QTest::newRow("R=3599") << 3599  << 3599;
    QTest::newRow("R=3600") << 3600  << 3600;    // honoured in full
    QTest::newRow("R=3601") << 3601  << 3600;    // served cap
    QTest::newRow("R=99999") << 99999 << 3600;   // served cap
    QTest::newRow("R=0 absent")   << 0  << 60;   // the schedule
    QTest::newRow("R=-1 garbled") << -1 << 60;   // the schedule
    QTest::newRow("R=-5 negative") << -5 << 60;  // the schedule
}

void tst_querypolicy::aServedPauseIsHonouredUpToItsOwnCap()
{
    QFETCH(int, retryAfter);
    QFETCH(int, expected);
    QCOMPARE(QP::backoffSeconds(1, retryAfter), expected);
    // The >= R property, stated directly, for every served value at or
    // below the cap -- at every rung, not only the first.
    if (retryAfter > 0 && retryAfter <= QP::kServedPauseCapSeconds) {
        for (int n = 1; n <= 6; ++n) {
            QVERIFY2(QP::backoffSeconds(n, retryAfter) >= retryAfter,
                     qPrintable(QStringLiteral("n=%1 R=%2 charged %3")
                                    .arg(n).arg(retryAfter).arg(QP::backoffSeconds(n, retryAfter))));
        }
    }
    // Nothing ever exceeds the served cap, whatever the host said.
    QVERIFY(QP::backoffSeconds(20, retryAfter) <= QP::kServedPauseCapSeconds);
    QVERIFY(QP::backoffSeconds(1, retryAfter) >= 0);
}

// The served cap is the same number as the tile channel's. This suite cannot
// include TileLoader.h (it would pull in QtGui/QtNetwork), so parity is
// checked against the literal 3600 here and against
// QueryPolicy::kServedPauseCapSeconds in tst_tileloader.
void tst_querypolicy::theTwoCapsAreDistinctAndTheServedOneMatchesTheTileChannel()
{
    QCOMPARE(QP::kLadderCapSeconds, 300);
    QCOMPARE(QP::kServedPauseCapSeconds, 3600);   // == TileLoader::kRetryAfterMaxSeconds
    QVERIFY2(QP::kServedPauseCapSeconds > QP::kLadderCapSeconds,
             "one constant doing two jobs was the BUG-13 defect");
    // 3600 is the rolling request-accounting window: a longer pause could not
    // be told apart from having stopped asking.
    QCOMPARE(QP::kServedPauseCapSeconds, 60 * 60);
    // The quiet-period decay, shared by both channels.
    QCOMPARE(QP::kLadderDecaySeconds, 900);       // == TileLoader::kOutageDecaySeconds
    // The same-key repeat window is kAutoQueryFloorMs by derivation.
    QCOMPARE(QP::kSameKeyRepeatMs, QP::kAutoQueryFloorMs);
    QCOMPARE(QP::kSameKeyRepeatMs, qint64(60 * 1000));
}

void tst_querypolicy::monotonicNotWallClock()
{
    // The floors read nowMonotonicMs only. Stepping the wall clock (nowUtc)
    // by an hour must not unlock a refusal, and stepping it back must not
    // create one.
    QP::Context c = baseContext(0);
    c.lastManualQueryMonotonicMs = 0;
    c.nowMonotonicMs = 5000;

    c.nowUtc = kNowUtc + 3600;
    QCOMPARE(int(QP::decideManual(c)), int(QP::None));
    c.nowUtc = kNowUtc - 3600;
    QCOMPARE(int(QP::decideManual(c)), int(QP::None));

    c.nowMonotonicMs = 11000;
    c.nowUtc = kNowUtc;
    QCOMPARE(int(QP::decideManual(c)), int(QP::Requery));
}

QTEST_APPLESS_MAIN(tst_querypolicy)
#include "tst_querypolicy.moc"
