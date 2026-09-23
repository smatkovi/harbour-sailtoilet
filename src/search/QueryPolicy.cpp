#include "QueryPolicy.h"

#include <QString>
#include <cmath>

namespace {

// {60, 120, 300, 300, ...} seconds. The first rung equals kAutoQueryFloorMs:
// a refused channel must not be re-approached sooner than a healthy one.
// Capped at kLadderCapSeconds.
const int kBackoffSchedule[] = { 60, 120, 300 };
const int kBackoffScheduleSize = int(sizeof(kBackoffSchedule) / sizeof(kBackoffSchedule[0]));

} // namespace

// Out-of-line definitions for the in-class initialised static constants.
// Without these, any use that binds a reference (qBound, qMax, QCOMPARE)
// is an ODR-use with no definition and fails to link. Keep the list
// complete: a new constant in QueryPolicy.h gets a line here.
const qint64 QueryPolicy::kFreshnessSeconds;
const qint64 QueryPolicy::kRetentionSeconds;
const int    QueryPolicy::kLabelMinMetres;
const qint64 QueryPolicy::kLabelMinIntervalMs;
const int    QueryPolicy::kResortMinMetres;
const int    QueryPolicy::kRequeryRadiusDivisor;
const qint64 QueryPolicy::kAutoQueryFloorMs;
const qint64 QueryPolicy::kManualQueryFloorMs;
const int    QueryPolicy::kLadderCapSeconds;
const int    QueryPolicy::kServedPauseCapSeconds;
const int    QueryPolicy::kLadderDecaySeconds;
const qint64 QueryPolicy::kSameKeyRepeatMs;
const int    QueryPolicy::kLocalFaultHoldSec;
const int    QueryPolicy::kMaxRadiusMetres;
const int    QueryPolicy::kMaxCandidates;

QueryPolicy::QueryPolicy()
{
}

double QueryPolicy::effectiveAccuracy(const PositionSample &s)
{
    // An unknown accuracy arrives as NaN. It is used only inside max(), so
    // it degrades to "no extra slack" rather than making every comparison
    // false.
    return std::isfinite(s.accuracyM) && s.accuracyM > 0.0 ? s.accuracyM : 0.0;
}

// ---- grid --------------------------------------------------------------

GeoMath::Snapped QueryPolicy::snapCentre(double lat, double lon)
{
    return GeoMath::snapCentre(lat, lon);
}

BBox QueryPolicy::queryBox(const GeoMath::Snapped &s, int radiusM)
{
    return GeoMath::queryBox(s, radiusM);
}

QueryKey QueryPolicy::keyFor(const GeoMath::Snapped &s, int radiusM)
{
    // Integers only: a float in the key would leak sub-cell precision into
    // the cache table, which the snap exists to prevent. Always bound as a
    // SQL parameter, never concatenated into a statement.
    return QString::fromLatin1("g:%1:%2:r%3")
            .arg(s.latIdx)
            .arg(s.lonIdx)
            .arg(radiusM);
}

// ---- freshness ---------------------------------------------------------

bool QueryPolicy::isFresh(qint64 fetchedAtUtc, qint64 nowUtc)
{
    if (fetchedAtUtc <= 0) {
        return false;
    }
    const qint64 age = nowUtc - fetchedAtUtc;
    // A negative age means the row was written in the "future" — a clock
    // step or a hand-edited DB. Treat it as not fresh rather than as
    // infinitely fresh, so a bad clock can never wedge the app offline.
    return age >= 0 && age < kFreshnessSeconds;
}

bool QueryPolicy::circleCovered(double lat, double lon, int radiusM,
                                const QVector<FetchedArea> &freshAreas, qint64 nowUtc)
{
    if (!std::isfinite(lat) || !std::isfinite(lon) || radiusM <= 0) {
        return false;
    }
    // The circle's own bounding box; containment of this box implies
    // containment of the circle (conservative, never claims coverage it
    // does not have).
    const BBox need = GeoMath::boxForRadius(lat, lon, radiusM);
    if (!need.isValid()) {
        return false;
    }
    for (int i = 0; i < freshAreas.size(); ++i) {
        const FetchedArea &a = freshAreas.at(i);
        if (!isFresh(a.fetchedAtUtc, nowUtc) || !a.box.isValid()) {
            continue;
        }
        if (a.box.south <= need.south && a.box.north >= need.north
            && a.box.west <= need.west && a.box.east >= need.east) {
            return true;
        }
    }
    return false;
}

// ---- movement ----------------------------------------------------------

bool QueryPolicy::labelsNeedUpdate(const PositionSample &now, const Context &ctx)
{
    if (!now.valid) {
        return false;
    }
    if (!ctx.hasLabelReference || ctx.lastLabelMonotonicMs < 0) {
        return true;                                  // first fix: draw them
    }
    if (ctx.nowMonotonicMs - ctx.lastLabelMonotonicMs < kLabelMinIntervalMs) {
        return false;                                 // >= 2 s
    }
    const double moved = GeoMath::haversineMetres(ctx.labelLat, ctx.labelLon, now.lat, now.lon);
    return moved >= double(kLabelMinMetres);          // >= 10 m
}

QueryPolicy::Decision QueryPolicy::decideAuto(const PositionSample &now, const Context &ctx)
{
    if (!now.valid || !std::isfinite(now.lat) || !std::isfinite(now.lon)) {
        return None;
    }
    if (ctx.radiusM <= 0) {
        return None;
    }

    const double acc = effectiveAccuracy(now);

    // ---- re-query -------------------------------------------------------
    // All four conditions must hold, checked cheap-to-expensive;
    // circleCovered() is last because it walks the fetched_area vector.
    bool requery = false;
    if (!ctx.busy && !inBackoff(ctx)) {
        const bool floorOk = ctx.lastAutoQueryMonotonicMs < 0
                || (ctx.nowMonotonicMs - ctx.lastAutoQueryMonotonicMs) >= kAutoQueryFloorMs;
        if (floorOk) {
            const double threshold = qMax(double(ctx.radiusM) / double(kRequeryRadiusDivisor), acc);
            const bool movedEnough = !ctx.hasQueryReference
                    || GeoMath::haversineMetres(ctx.queryLat, ctx.queryLon, now.lat, now.lon) >= threshold;
            if (movedEnough
                && !circleCovered(now.lat, now.lon, ctx.radiusM, ctx.freshAreas, ctx.nowUtc)) {
                requery = true;
            }
        }
    }
    if (requery) {
        return Requery;
    }

    // ---- re-sort --------------------------------------------------------
    if (!ctx.hasSortReference) {
        return Resort;
    }
    const double dSort = GeoMath::haversineMetres(ctx.sortLat, ctx.sortLon, now.lat, now.lon);
    if (dSort >= qMax(double(kResortMinMetres), acc)) {
        return Resort;
    }

    return None;
}

QueryPolicy::Decision QueryPolicy::decideManual(const Context &ctx)
{
    if (ctx.busy || inBackoff(ctx)) {
        return None;
    }
    if (ctx.lastManualQueryMonotonicMs >= 0
        && (ctx.nowMonotonicMs - ctx.lastManualQueryMonotonicMs) < kManualQueryFloorMs) {
        return None;                                  // 10 s floor, monotonic
    }
    return Requery;
}

// ---- backoff -----------------------------------------------------------

bool QueryPolicy::backsOff(int errorClass)
{
    // BadResponse backs off too: a server that keeps returning garbage must
    // not be hammered either.
    switch (errorClass) {
    case Timeout:
    case RateLimited:
    case GatewayTimeout:
    case ServerError:
    case BadResponse:
        return true;
    default:
        // NoRoute / Dns / Tls: no backoff (the next attempt is user- or
        // movement-driven anyway). Cancelled is not a failure at all.
        return false;
    }
}

bool QueryPolicy::autoRetries(int errorClass)
{
    // NoRoute/Dns/Tls never auto-retry; neither does a cancellation.
    switch (errorClass) {
    case NoRoute:
    case Dns:
    case Tls:
    case Cancelled:
        return false;
    default:
        return true;
    }
}

int QueryPolicy::backoffSeconds(int consecutiveFailures, int retryAfterSec)
{
    const int n = qMax(1, consecutiveFailures);
    const int idx = qMin(n, kBackoffScheduleSize) - 1;
    const int scheduled = qMin(kLadderCapSeconds, kBackoffSchedule[idx]);
    // retryAfterSec is 0 (never -1) when the header is absent, unparseable,
    // negative or in HTTP-date form (OverpassClient::retryAfterSeconds), so
    // <= 0 means "no served pause".
    const int served = retryAfterSec > 0 ? qMin(retryAfterSec, kServedPauseCapSeconds) : 0;
    // For every served R up to the cap, the result is >= R.

    return qMax(0, qMax(scheduled, served));
}

bool QueryPolicy::inBackoff(const Context &ctx)
{
    return ctx.retryAvailableAtUtc > 0 && ctx.nowUtc < ctx.retryAvailableAtUtc;
}
