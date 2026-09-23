#ifndef SAILTOILET_QUERYPOLICY_H
#define SAILTOILET_QUERYPOLICY_H

// QueryPolicy: when to re-sort, re-label or re-query, and the backoff
// schedule. Pure: no I/O, no QObject state, no clock of its own. Every
// tunable number in the query path lives here; SearchController reads them.
//
// The grid/bbox maths lives in GeoMath; snapCentre()/queryBox() are thin
// delegations so that call sites read as policy, not geometry.
//
// The manual (10 s) and automatic (60 s) floors are measured on a monotonic
// millisecond clock supplied by the caller, never on wall time, so a system
// clock step in either direction cannot unlock a burst of requests. The only
// wall-clock value in Context is `nowUtc`, used for cache freshness and the
// backoff deadline, which are compared against wall-clock timestamps.

#include "../geo/GeoTypes.h"
#include "../geo/GeoMath.h"

#include <QVector>

class QueryPolicy
{
public:
    // Mirrors OverpassClient::ErrorClass value for value, so that
    // SearchController can pass the client's enum straight in without this
    // pure class including a QtNetwork header. SearchController.cpp
    // static_asserts the correspondence.
    enum ErrorClass {
        NoRoute = 0,
        Dns = 1,
        Tls = 2,
        Timeout = 3,
        RateLimited = 4,
        GatewayTimeout = 5,
        ServerError = 6,
        BadResponse = 7,
        Cancelled = 8
    };

    enum Decision {
        None = 0,       // do nothing
        Resort = 1,     // re-sort the visible list against the new position
        Requery = 2     // spend an Overpass request
    };

    struct Context {
        // ---- monotonic clock, milliseconds ------------------------------
        qint64 nowMonotonicMs = 0;
        qint64 lastAutoQueryMonotonicMs = -1;    // < 0 == never
        qint64 lastManualQueryMonotonicMs = -1;  // < 0 == never
        qint64 lastLabelMonotonicMs = -1;        // < 0 == never

        // ---- wall clock, unix seconds UTC ------------------------------
        qint64 nowUtc = 0;
        qint64 retryAvailableAtUtc = 0;          // 0 == not in backoff

        // ---- search state ---------------------------------------------
        int radiusM = 1000;
        bool busy = false;                       // a request is already in flight

        bool hasSortReference = false;           // position the list was sorted against
        double sortLat = 0.0;
        double sortLon = 0.0;

        bool hasQueryReference = false;          // TRUE centre of the last query
        double queryLat = 0.0;
        double queryLon = 0.0;

        bool hasLabelReference = false;          // position the labels were drawn for
        double labelLat = 0.0;
        double labelLon = 0.0;

        QVector<FetchedArea> freshAreas;         // rows from ToiletStore::freshAreas()
    };

    // ---- grid -----------------------------------------------------------
    static GeoMath::Snapped snapCentre(double lat, double lon);
    static BBox queryBox(const GeoMath::Snapped &s, int radiusM);
    // "g:<latIdx>:<lonIdx>:r<radiusM>" — integers only, never a float.
    static QueryKey keyFor(const GeoMath::Snapped &s, int radiusM);

    // ---- freshness ------------------------------------------------------
    static bool isFresh(qint64 fetchedAtUtc, qint64 nowUtc);
    // True iff some fresh stored box fully contains the radius circle
    // around (lat, lon). Suppresses an automatic query.
    static bool circleCovered(double lat, double lon, int radiusM,
                              const QVector<FetchedArea> &freshAreas, qint64 nowUtc);

    // ---- movement -------------------------------------------------------
    // Distance/bearing labels only: moved >= 10 m AND >= 2 s since the last
    // label update. Cheap, does not touch the sort order.
    static bool labelsNeedUpdate(const PositionSample &now, const Context &ctx);
    static Decision decideAuto(const PositionSample &now, const Context &ctx);
    // Manual refresh: ignores freshness and movement entirely, but never
    // bypasses backoff or the 10 s floor.
    static Decision decideManual(const Context &ctx);

    // ---- backoff --------------------------------------------------------
    static bool backsOff(int errorClass);
    static bool autoRetries(int errorClass);
    // consecutiveFailures is 1-based (the first failure is 1).
    // retryAfterSec comes from OverpassClient::retryAfterSeconds(), which
    // returns 0 (never -1) when the header is absent, unparseable, negative
    // or in HTTP-date form, so retryAfterSec <= 0 means "no served pause".
    static int backoffSeconds(int consecutiveFailures, int retryAfterSec);
    static bool inBackoff(const Context &ctx);

    // ---- the numbers ---------------------------------------------------
    static const qint64 kFreshnessSeconds = 24 * 3600;
    // The "stale but usable" window and the eviction age.
    static const qint64 kRetentionSeconds = 7 * 24 * 3600;

    static const int kLabelMinMetres = 10;
    static const qint64 kLabelMinIntervalMs = 2000;
    static const int kResortMinMetres = 50;
    static const int kRequeryRadiusDivisor = 3;               // d_query >= r/3
    static const qint64 kAutoQueryFloorMs = 60 * 1000;
    static const qint64 kManualQueryFloorMs = 10 * 1000;

    // Two caps: kLadderCapSeconds bounds the backoff we choose;
    // kServedPauseCapSeconds bounds a pause the host demanded (Retry-After)
    // and equals TileLoader::kRetryAfterMaxSeconds, the 3600 s rolling
    // accounting window.
    static const int kLadderCapSeconds      = 300;
    static const int kServedPauseCapSeconds = 3600;
    // The ladder decays only after a quiet period measured from the end of
    // the previous pause (same rule as TileLoader::kOutageDecaySeconds). A
    // success is not evidence the host has stopped refusing; quiet is.
    // Compared on the monotonic clock so a wall-clock step cannot decay it.
    static const int kLadderDecaySeconds    = 900;
    // A manual centre change does not re-ask an identical, already-answered
    // QueryKey inside this window. refresh() is not subject to it.
    static const qint64 kSameKeyRepeatMs    = 60 * 1000;
    // Automatic-only hold after a local ingest fault (storage unavailable,
    // transaction failed, invalid request). Fixed, never escalating: a local
    // fault is not a signal from the server. Without it a persistent local
    // fault would re-query every kAutoQueryFloorMs. Manual refresh is not
    // held; the 10 s manual floor still applies.
    static const int kLocalFaultHoldSec = 300;
    static const int kMaxRadiusMetres = 5000;
    static const int kMaxCandidates = 2000;

private:
    QueryPolicy();
    // Accuracy contributes only through max(); an unknown (NaN) accuracy
    // must never poison a comparison, so it reads as 0.
    static double effectiveAccuracy(const PositionSample &s);
};

#endif // SAILTOILET_QUERYPOLICY_H
