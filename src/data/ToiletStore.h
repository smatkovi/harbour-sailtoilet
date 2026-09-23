#ifndef SAILTOILET_TOILETSTORE_H
#define SAILTOILET_TOILETSTORE_H

// ToiletStore: every SQLite operation the app performs. Runs on
// StorageWorker's thread in the app and synchronously against a ":memory:"
// (or temp-dir file) Database in tests.
//
// It holds no SQL text: every statement comes from the Sql:: namespace in
// Database.h and is prepare()d + bindValue()d here.
//
// Retention is 7 days (QueryPolicy::kRetentionSeconds). Every fetched_at
// written to the database is coarsened to the hour by coarsenTimestamp(),
// the one place that rounding happens.
//
// clearCache()/clearAll() are synchronous and complete: when they return,
// no location-bearing byte remains in the database file, its WAL sidecars
// or the tile cache directory. The HTTP tile cache is cleared through an
// injected callback because QNetworkDiskCache lives on the GUI thread and
// is not thread-safe. The re-open after deleting the sidecars goes through
// DatabaseReopener, because it can quarantine and the notice must be
// emitted by the owner.
//
// enforceBounds() runs inside every ingest transaction and is
// deterministic: areas are evicted in (fetched_at ASC, area_key ASC) order.

#include "../geo/GeoTypes.h"
#include "../search/OpeningHours.h"
#include "ToiletRecord.h"

#include <QByteArray>
#include <QString>
#include <QVector>

#include <functional>

class Database;

class ToiletStore
{
public:
    struct LoadResult {
        QVector<ToiletRecord> records;
        QVector<OpeningHours::RuleSet> hours;   // 1:1 with records
        CacheMeta meta;
    };

    struct Stats {
        int recordCount = 0;
        qint64 dbBytes = 0;
        qint64 newestFetchUtc = 0;
    };

    // Reason codes carried by StorageWorker::ingestFailed. An enum, never a
    // message, so parser/driver text stays out of the UI and the log.
    enum IngestError {
        IngestOk = 0,
        StorageUnavailable = 1,
        ResponseRejected = 2,     // OverpassParser refused the whole body
        TransactionFailed = 3,
        InvalidRequest = 4,       // bad box / radius / key from the caller
        // The parser accepted the body but every element was dropped.
        // Nothing is written, so a hollow answer never produces `Empty`.
        AllElementsRejected = 5
    };

    // clearCache() must close the database to delete the -wal and -shm
    // sidecars and re-open it straight afterwards. That re-open can
    // quarantine an unusable file and raise the "saved results were reset"
    // flag, which this class cannot announce (it is not a QObject). So the
    // re-open is delegated to the owner (StorageWorker), which emits the
    // notice.
    //
    // A mandatory constructor argument held by reference, unlike the
    // optional setTileCacheCleaner(): a missing reopener would leave the
    // database closed for the rest of the session.
    class DatabaseReopener
    {
    public:
        virtual ~DatabaseReopener() {}
        // Re-open the Database this store was given, and announce the reset
        // if and only if that re-open quarantined an unusable file.
        // Returns whether the database is open again.
        virtual bool reopenAndNotifyReset() = 0;
    };

    ToiletStore(Database *database, DatabaseReopener &reopener);

    void setTileCacheCleaner(const std::function<void()> &cleaner);

    // Bbox prefilter (GeoMath::boxForRadius) in SQL, exact haversine <= r
    // in C++, sorted nearest-first, truncated to kMaxCandidates.
    LoadResult loadCandidates(double lat, double lon, int radiusM);

    // One transaction: parse -> replace-in-box -> insert -> record the area
    // -> evict -> commit. Any failure rolls the whole thing back and leaves
    // the previous cache exactly as it was.
    // The fetched_area coverage row is written only if the parse succeeded
    // and (stored > 0 or dropped == 0). A genuine `"elements": []` records
    // coverage; a body whose every element was rejected is
    // AllElementsRejected and nothing is written.
    // `radiusM` is passed explicitly rather than re-parsed out of `key`.
    bool ingest(const QueryKey &key, const BBox &box, int radiusM, const QByteArray &body,
                qint64 fetchedAtUtc, int *storedCount, int *dropped, IngestError *error);

    // Areas fresh enough (< 24 h) to suppress an automatic query.
    QVector<FetchedArea> freshAreas(qint64 nowUtc);

    // clearAll() is identical on this thread; the settings reset that
    // distinguishes it happens on the GUI thread in SearchController.
    bool clearCache();
    bool clearAll();

    Stats stats();

    // floor(utc / 3600) * 3600, for non-negative utc. The one place
    // timestamp coarsening happens.
    static qint64 coarsenTimestamp(qint64 utc);
    static const qint64 kTimestampGranularitySec = 3600;

    // Cache bounds.
    static const int kMaxRecords = 20000;
    static const int kEvictToRecords = 16000;
    static const qint64 kMaxDbBytes = 24LL * 1024 * 1024;
    static const qint64 kEvictToDbBytes = 20LL * 1024 * 1024;
    static const int kMaxCandidates = 2000;

private:
    bool ready() const;
    // Inside the caller's transaction. Order: age -> count -> size.
    bool enforceBounds(qint64 nowUtc);
    bool evictOldestArea(bool *evicted);
    qint64 databaseBytes(bool subtractFreelist);
    int toiletCount();
    bool wipeTables();
    void wipeTileCacheDirectory();
    bool fillPresentTable(const QVector<ToiletRecord> &records);

    Database *m_db;                 // not owned
    // A reference: bound once at construction and never absent.
    DatabaseReopener &m_reopener;   // not owned; outlives this store
    std::function<void()> m_tileCacheCleaner;
};

#endif // SAILTOILET_TOILETSTORE_H
