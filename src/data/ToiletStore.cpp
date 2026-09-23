#include "ToiletStore.h"

#include "../app/AppPaths.h"
#include "../app/Logging.h"
#include "../geo/GeoMath.h"
#include "../overpass/OverpassParser.h"
#include "../search/QueryPolicy.h"
#include "Database.h"

#include <QDir>
#include <QFile>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include <algorithm>
#include <cmath>

namespace {

// An absent tag is SQL NULL, never the empty string. The model turns NULL
// into Unknown; an empty string would read as "present but blank".
void bindNullableText(QSqlQuery &q, const QString &value)
{
    if (value.isEmpty()) {
        q.addBindValue(QVariant(QVariant::String));
    } else {
        q.addBindValue(value);
    }
}

QString textOrNull(const QVariant &v)
{
    return v.isNull() ? QString() : v.toString();
}

struct Scored {
    int index;
    double distance;
};

bool scoredLess(const Scored &a, const Scored &b)
{
    if (a.distance != b.distance) {
        return a.distance < b.distance;
    }
    // Deterministic tie-break so an identical cache always yields an
    // identical order.
    return a.index < b.index;
}

} // namespace

const qint64 ToiletStore::kTimestampGranularitySec;
const int    ToiletStore::kMaxRecords;
const int    ToiletStore::kEvictToRecords;
const qint64 ToiletStore::kMaxDbBytes;
const qint64 ToiletStore::kEvictToDbBytes;
const int    ToiletStore::kMaxCandidates;

ToiletStore::ToiletStore(Database *database, DatabaseReopener &reopener)
    : m_db(database)
    , m_reopener(reopener)
{
}

void ToiletStore::setTileCacheCleaner(const std::function<void()> &cleaner)
{
    m_tileCacheCleaner = cleaner;
}

bool ToiletStore::ready() const
{
    return m_db != nullptr && m_db->isOpen();
}

qint64 ToiletStore::coarsenTimestamp(qint64 utc)
{
    // 1-hour granularity. Used for `toilet.fetched_at` and
    // `fetched_area.fetched_at`.
    if (utc <= 0) {
        return 0;
    }
    return (utc / kTimestampGranularitySec) * kTimestampGranularitySec;
}

// ---------------------------------------------------------------------------
// loadCandidates
// ---------------------------------------------------------------------------

ToiletStore::LoadResult ToiletStore::loadCandidates(double lat, double lon, int radiusM)
{
    LoadResult result;
    if (!ready() || radiusM <= 0 || !std::isfinite(lat) || !std::isfinite(lon)) {
        return result;
    }

    const BBox box = GeoMath::boxForRadius(lat, lon, radiusM);
    if (!box.isValid()) {
        return result;
    }

    QSqlQuery q(m_db->db());
    if (!q.prepare(QLatin1String(Sql::kSelectCandidatesInBox))) {
        return result;
    }
    q.addBindValue(box.south);
    q.addBindValue(box.north);
    q.addBindValue(box.west);
    q.addBindValue(box.east);
    if (!q.exec()) {
        qCWarning(lcData, "ToiletStore: candidate query failed");
        return result;
    }

    QVector<ToiletRecord> all;
    QVector<double> distances;
    while (q.next()) {
        ToiletRecord r;
        r.osmType       = q.value(0).toString();
        r.osmId         = q.value(1).toLongLong();
        r.lat           = q.value(2).toDouble();
        r.lon           = q.value(3).toDouble();
        // Defence in depth against a hand-edited or partially corrupted
        // row: never let a non-finite coordinate reach GeoMath or the model.
        if (!std::isfinite(r.lat) || !std::isfinite(r.lon)
            || r.lat < -90.0 || r.lat > 90.0 || r.lon < -180.0 || r.lon > 180.0) {
            continue;
        }
        const double d = GeoMath::haversineMetres(lat, lon, r.lat, r.lon);
        if (!std::isfinite(d) || d > double(radiusM)) {
            continue;                       // exact circle, not the bbox
        }
        r.name          = textOrNull(q.value(4));
        r.fee           = textOrNull(q.value(5));
        r.charge        = textOrNull(q.value(6));
        r.openingHours  = textOrNull(q.value(7));
        r.access        = textOrNull(q.value(8));
        r.wheelchair    = textOrNull(q.value(9));
        r.changingTable = textOrNull(q.value(10));
        r.unisex        = textOrNull(q.value(11));
        r.male          = textOrNull(q.value(12));
        r.female        = textOrNull(q.value(13));
        r.disposal      = textOrNull(q.value(14));
        r.operatorName  = textOrNull(q.value(15));
        r.description   = textOrNull(q.value(16));
        r.level         = textOrNull(q.value(17));
        r.checkDate     = textOrNull(q.value(18));
        r.fetchedAtUtc  = q.value(19).toLongLong();
        all.append(r);
        distances.append(d);
    }

    QVector<Scored> order;
    order.reserve(all.size());
    for (int i = 0; i < all.size(); ++i) {
        Scored s;
        s.index = i;
        s.distance = distances.at(i);
        order.append(s);
    }
    std::sort(order.begin(), order.end(), scoredLess);

    const int keep = qMin(order.size(), kMaxCandidates);
    result.meta.truncated = order.size() > keep;
    result.meta.candidateCount = keep;
    result.records.reserve(keep);
    result.hours.reserve(keep);
    for (int i = 0; i < keep; ++i) {
        const ToiletRecord &r = all.at(order.at(i).index);
        result.records.append(r);
        // OpeningHours::parse runs here, on the storage thread, never on
        // the GUI thread.
        result.hours.append(OpeningHours::parse(r.openingHours));
        if (r.fetchedAtUtc > 0) {
            if (result.meta.newestFetchUtc == 0 || r.fetchedAtUtc > result.meta.newestFetchUtc) {
                result.meta.newestFetchUtc = r.fetchedAtUtc;
            }
            if (result.meta.oldestFetchUtc == 0 || r.fetchedAtUtc < result.meta.oldestFetchUtc) {
                result.meta.oldestFetchUtc = r.fetchedAtUtc;
            }
        }
    }
    return result;
}

// ---------------------------------------------------------------------------
// ingest
// ---------------------------------------------------------------------------

bool ToiletStore::fillPresentTable(const QVector<ToiletRecord> &records)
{
    QSqlDatabase &d = m_db->db();
    QSqlQuery clear(d);
    if (!clear.exec(QLatin1String(Sql::kClearTempPresent))) {
        return false;
    }
    // Bounded multi-row inserts with bound values, never an IN-list
    // assembled from record data.
    int i = 0;
    while (i < records.size()) {
        const int batch = qMin(Database::kPresentBatchRows, records.size() - i);
        QSqlQuery ins(d);
        if (!ins.prepare(Sql::presentInsertSql(batch))) {
            return false;
        }
        for (int j = 0; j < batch; ++j) {
            const ToiletRecord &r = records.at(i + j);
            ins.addBindValue(r.osmType);
            ins.addBindValue(r.osmId);
        }
        if (!ins.exec()) {
            return false;
        }
        i += batch;
    }
    return true;
}

bool ToiletStore::ingest(const QueryKey &key, const BBox &box, int radiusM,
                         const QByteArray &body, qint64 fetchedAtUtc,
                         int *storedCount, int *dropped, IngestError *error)
{
    if (storedCount) *storedCount = 0;
    if (dropped) *dropped = 0;
    if (error) *error = IngestOk;

    if (!ready()) {
        if (error) *error = StorageUnavailable;
        return false;
    }
    if (key.isEmpty() || !box.isValid()
        || (radiusM != 500 && radiusM != 1000 && radiusM != 2000 && radiusM != 5000)) {
        // radius_m carries a CHECK constraint; rejecting here keeps the
        // failure a clean enum instead of a constraint violation mid-txn.
        if (error) *error = InvalidRequest;
        return false;
    }

    const qint64 stamp = coarsenTimestamp(fetchedAtUtc);

    // Parsing happens BEFORE any BEGIN so a rejected body never opens a
    // transaction, and so the previous cache is untouched in that case.
    const OverpassParser::ParseResult parsed = OverpassParser::parse(body, stamp, box);
    if (!parsed.ok) {
        if (dropped) *dropped = parsed.dropped;
        if (error) *error = ResponseRejected;
        // The parser's error text never reaches the log or the UI.
        qCWarning(lcData, "ToiletStore: response rejected by parser");
        return false;
    }

    QSqlDatabase &d = m_db->db();

    QSqlQuery temp(d);
    if (!temp.exec(QLatin1String(Sql::kCreateTempPresent))) {
        if (error) *error = TransactionFailed;
        return false;
    }

    if (!d.transaction()) {
        if (error) *error = TransactionFailed;
        return false;
    }

    if (!fillPresentTable(parsed.records)) {
        d.rollback();
        if (error) *error = TransactionFailed;
        return false;
    }

    // Replace-in-box: anything inside the requested box that the response
    // did NOT list has been deleted from OSM (or retagged away from
    // amenity=toilets) and must disappear from the cache too.
    {
        QSqlQuery del(d);
        if (!del.prepare(QLatin1String(Sql::kDeleteVanishedInBox))) {
            d.rollback();
            if (error) *error = TransactionFailed;
            return false;
        }
        del.addBindValue(box.south);
        del.addBindValue(box.north);
        del.addBindValue(box.west);
        del.addBindValue(box.east);
        if (!del.exec()) {
            d.rollback();
            if (error) *error = TransactionFailed;
            return false;
        }
    }

    int stored = 0;
    int guardDropped = 0;   // geometry-guard drops below, counted locally too
    {
        QSqlQuery ins(d);
        if (!ins.prepare(QLatin1String(Sql::kInsertToilet))) {
            d.rollback();
            if (error) *error = TransactionFailed;
            return false;
        }
        for (int i = 0; i < parsed.records.size(); ++i) {
            const ToiletRecord &r = parsed.records.at(i);
            // The parser already validates geometry; this is the last
            // line before the CHECK constraints would abort the
            // transaction, so bad geometry is dropped rather than fatal.
            if (r.osmId <= 0
                || (r.osmType != QLatin1String("node")
                    && r.osmType != QLatin1String("way")
                    && r.osmType != QLatin1String("relation"))
                || !std::isfinite(r.lat) || !std::isfinite(r.lon)
                || r.lat < -90.0 || r.lat > 90.0 || r.lon < -180.0 || r.lon > 180.0) {
                ++guardDropped;
                if (dropped) ++(*dropped);
                continue;
            }
            ins.addBindValue(r.osmType);
            ins.addBindValue(r.osmId);
            ins.addBindValue(r.lat);
            ins.addBindValue(r.lon);
            bindNullableText(ins, r.name);
            bindNullableText(ins, r.fee);
            bindNullableText(ins, r.charge);
            bindNullableText(ins, r.openingHours);
            bindNullableText(ins, r.access);
            bindNullableText(ins, r.wheelchair);
            bindNullableText(ins, r.changingTable);
            bindNullableText(ins, r.unisex);
            bindNullableText(ins, r.male);
            bindNullableText(ins, r.female);
            bindNullableText(ins, r.disposal);
            bindNullableText(ins, r.operatorName);
            bindNullableText(ins, r.description);
            bindNullableText(ins, r.level);
            bindNullableText(ins, r.checkDate);
            ins.addBindValue(stamp);              // coarsened
            if (!ins.exec()) {
                d.rollback();
                if (error) *error = TransactionFailed;
                return false;
            }
            ++stored;
        }
    }

    // Coverage is recorded only for a materially valid answer. If every
    // element was dropped, recording the area would look like "nothing
    // here" to the UI, so roll back (including the replace-in-box delete)
    // and report it. `elements: []` (stored == 0, dropped == 0) still
    // records coverage.
    {
        const int totalDropped = parsed.dropped + guardDropped;
        if (stored == 0 && totalDropped > 0) {
            d.rollback();
            if (dropped) *dropped = totalDropped;
            if (error) *error = AllElementsRejected;
            qCWarning(lcData, "ToiletStore: every element rejected (%d dropped), no coverage recorded",
                      totalDropped);
            return false;
        }
    }

    {
        QSqlQuery area(d);
        if (!area.prepare(QLatin1String(Sql::kInsertFetchedArea))) {
            d.rollback();
            if (error) *error = TransactionFailed;
            return false;
        }
        area.addBindValue(key);
        area.addBindValue(box.south);
        area.addBindValue(box.west);
        area.addBindValue(box.north);
        area.addBindValue(box.east);
        area.addBindValue(radiusM);
        area.addBindValue(stamp);                 // coarsened
        area.addBindValue(stored);
        if (!area.exec()) {
            d.rollback();
            if (error) *error = TransactionFailed;
            return false;
        }
    }

    if (!enforceBounds(fetchedAtUtc)) {
        d.rollback();
        if (error) *error = TransactionFailed;
        return false;
    }

    if (!d.commit()) {
        // A failed commit leaves the transaction open; without this
        // rollback every later write would ride on a transaction that can
        // never be committed.
        d.rollback();
        if (error) *error = TransactionFailed;
        return false;
    }

    if (storedCount) *storedCount = stored;
    if (dropped) *dropped += parsed.dropped;
    // Counts only: no key, no box, no coordinate.
    qCDebug(lcData, "ToiletStore: ingested %d record(s), %d dropped",
            stored, dropped ? *dropped : 0);
    return true;
}

// ---------------------------------------------------------------------------
// bounds / eviction
// ---------------------------------------------------------------------------

int ToiletStore::toiletCount()
{
    QSqlQuery q(m_db->db());
    if (!q.exec(QLatin1String(Sql::kCountToilets)) || !q.next()) {
        return -1;
    }
    return q.value(0).toInt();
}

qint64 ToiletStore::databaseBytes(bool subtractFreelist)
{
    QSqlQuery q(m_db->db());
    if (!q.exec(QLatin1String(Sql::kPragmaPageCount)) || !q.next()) {
        return -1;
    }
    const qint64 pages = q.value(0).toLongLong();
    QSqlQuery s(m_db->db());
    if (!s.exec(QLatin1String(Sql::kPragmaPageSize)) || !s.next()) {
        return -1;
    }
    const qint64 pageSize = s.value(0).toLongLong();
    qint64 free = 0;
    if (subtractFreelist) {
        QSqlQuery f(m_db->db());
        if (f.exec(QLatin1String(Sql::kPragmaFreelistCount)) && f.next()) {
            free = f.value(0).toLongLong();
        }
    }
    return qMax(qint64(0), pages - free) * pageSize;
}

bool ToiletStore::evictOldestArea(bool *evicted)
{
    *evicted = false;
    QSqlDatabase &d = m_db->db();

    QSqlQuery sel(d);
    if (!sel.exec(QLatin1String(Sql::kSelectOldestArea))) {
        return false;
    }
    if (!sel.next()) {
        return true;                       // nothing left to evict
    }
    const QString areaKey = sel.value(0).toString();
    const double south = sel.value(1).toDouble();
    const double west  = sel.value(2).toDouble();
    const double north = sel.value(3).toDouble();
    const double east  = sel.value(4).toDouble();

    QSqlQuery delRows(d);
    if (!delRows.prepare(QLatin1String(Sql::kDeleteToiletsInBox))) {
        return false;
    }
    delRows.addBindValue(south);
    delRows.addBindValue(north);
    delRows.addBindValue(west);
    delRows.addBindValue(east);
    delRows.addBindValue(areaKey);     // keep rows another area still covers
    if (!delRows.exec()) {
        return false;
    }

    QSqlQuery delArea(d);
    if (!delArea.prepare(QLatin1String(Sql::kDeleteAreaByKey))) {
        return false;
    }
    delArea.addBindValue(areaKey);
    if (!delArea.exec()) {
        return false;
    }

    *evicted = true;
    return true;
}

bool ToiletStore::enforceBounds(qint64 nowUtc)
{
    QSqlDatabase &d = m_db->db();

    // (1) Age: 7 days.
    const qint64 cutoff = coarsenTimestamp(nowUtc) - QueryPolicy::kRetentionSeconds;
    {
        QSqlQuery q(d);
        if (!q.prepare(QLatin1String(Sql::kDeleteToiletsOlderThan))) {
            return false;
        }
        q.addBindValue(cutoff);
        if (!q.exec()) {
            return false;
        }
    }
    {
        QSqlQuery q(d);
        if (!q.prepare(QLatin1String(Sql::kDeleteAreasOlderThan))) {
            return false;
        }
        q.addBindValue(cutoff);
        if (!q.exec()) {
            return false;
        }
    }

    // (2) Record count: 20 000 hard, evict whole areas oldest-first down to
    //     16 000. The loop is bounded by the number of areas, and
    //     evictOldestArea() reports when there is nothing left to take.
    int count = toiletCount();
    if (count < 0) {
        return false;
    }
    if (count > kMaxRecords) {
        while (count > kEvictToRecords) {
            bool evicted = false;
            if (!evictOldestArea(&evicted)) {
                return false;
            }
            if (!evicted) {
                break;
            }
            count = toiletCount();
            if (count < 0) {
                return false;
            }
        }
    }

    // (3) Size: 24 MiB soft -> keep evicting oldest areas until <= 20 MiB.
    //     Measured as (page_count - freelist_count) * page_size: raw
    //     page_count does not shrink until the vacuum runs, and comparing
    //     against it would evict the entire cache on the first overflow.
    qint64 bytes = databaseBytes(true);
    if (bytes > kMaxDbBytes) {
        while (bytes > kEvictToDbBytes) {
            bool evicted = false;
            if (!evictOldestArea(&evicted)) {
                return false;
            }
            if (!evicted) {
                break;
            }
            bytes = databaseBytes(true);
            if (bytes < 0) {
                return false;
            }
        }
        QSqlQuery vac(d);
        // Best effort: auto_vacuum = INCREMENTAL makes this cheap, but a
        // failure here is a missed shrink, not a broken transaction.
        vac.exec(QLatin1String(Sql::kPragmaIncrementalVacuum));
    }

    return true;
}

// ---------------------------------------------------------------------------
// freshAreas / stats
// ---------------------------------------------------------------------------

QVector<FetchedArea> ToiletStore::freshAreas(qint64 nowUtc)
{
    QVector<FetchedArea> out;
    if (!ready()) {
        return out;
    }
    QSqlQuery q(m_db->db());
    if (!q.prepare(QLatin1String(Sql::kSelectAreasSince))) {
        return out;
    }
    q.addBindValue(nowUtc - QueryPolicy::kFreshnessSeconds);
    if (!q.exec()) {
        return out;
    }
    while (q.next()) {
        FetchedArea a;
        a.areaKey = q.value(0).toString();
        a.box = BBox(q.value(1).toDouble(), q.value(2).toDouble(),
                     q.value(3).toDouble(), q.value(4).toDouble());
        a.radiusM = q.value(5).toInt();
        a.fetchedAtUtc = q.value(6).toLongLong();
        a.elementCount = q.value(7).toInt();
        if (!a.box.isValid()) {
            continue;                        // corrupted row: never trust it
        }
        out.append(a);
    }
    return out;
}

ToiletStore::Stats ToiletStore::stats()
{
    Stats s;
    if (!ready()) {
        return s;
    }
    QSqlQuery q(m_db->db());
    if (q.exec(QLatin1String(Sql::kSelectStats)) && q.next()) {
        s.recordCount = q.value(0).toInt();
        s.newestFetchUtc = q.value(1).toLongLong();
    }
    if (m_db->isMemory()) {
        s.dbBytes = qMax(qint64(0), databaseBytes(false));
    } else {
        // What the user's storage actually holds, sidecars included.
        const QString p = m_db->path();
        s.dbBytes = QFile(p).size()
                + QFile(p + QStringLiteral("-wal")).size()
                + QFile(p + QStringLiteral("-shm")).size();
    }
    return s;
}

// ---------------------------------------------------------------------------
// clearCache / clearAll
// ---------------------------------------------------------------------------

bool ToiletStore::wipeTables()
{
    QSqlDatabase &d = m_db->db();
    if (!d.transaction()) {
        return false;
    }
    QSqlQuery t(d);
    if (!t.exec(QLatin1String(Sql::kDeleteAllToilets))) {
        d.rollback();
        return false;
    }
    QSqlQuery a(d);
    if (!a.exec(QLatin1String(Sql::kDeleteAllAreas))) {
        d.rollback();
        return false;
    }
    // The TEMP present table still holds the OSM ids of the last ingest.
    // It lives in memory (PRAGMA temp_store = MEMORY) and dies with the
    // connection, but "on return every location-bearing byte is gone"
    // means gone now, not at process exit.
    QSqlQuery p(d);
    p.exec(QLatin1String(Sql::kDropTempPresent));
    if (!d.commit()) {
        d.rollback();
        return false;
    }
    return true;
}

void ToiletStore::wipeTileCacheDirectory()
{
    // The in-process QNetworkDiskCache first (through the injected
    // GUI-thread hop), then the directory itself, because Qt's cache keeps
    // an index it would otherwise rewrite over our removal.
    if (m_tileCacheCleaner) {
        m_tileCacheCleaner();
    }
    const QString dirPath = AppPaths::tileCacheDir();
    if (dirPath.isEmpty()) {
        return;
    }
    QDir dir(dirPath);
    if (dir.exists()) {
        dir.removeRecursively();
    }
    // Recreate it (0700) so the next tile write does not have to, and so
    // the app does not observe a missing cache dir mid-session.
    AppPaths::tileCacheDir();
}

bool ToiletStore::clearCache()
{
    if (!ready()) {
        // Storage never opened (or not any more). There may still be a
        // quarantined copy and a tile cache, and the user asked for
        // everything to go.
        if (m_db) {
            m_db->purgeQuarantine();
        }
        wipeTileCacheDirectory();
        return false;
    }

    // (a) both tables, in one transaction
    if (!wipeTables()) {
        // The tables could not be emptied; what CAN still go, goes.
        m_db->purgeQuarantine();
        wipeTileCacheDirectory();
        return false;
    }

    // (b) checkpoint, then VACUUM (which cannot run inside a transaction)
    m_db->checkpointTruncate();
    {
        QSqlQuery v(m_db->db());
        v.exec(QLatin1String(Sql::kVacuum));
    }
    m_db->checkpointTruncate();

    // (c) remove -wal and -shm outright. Truncating them in place while the
    //     connection is open is not safe, so the database is closed for the
    //     removal and re-opened immediately; nothing is deferred.
    if (!m_db->isMemory()) {
        const QString p = m_db->path();
        m_db->close();
        QFile::remove(p + QStringLiteral("-wal"));
        QFile::remove(p + QStringLiteral("-shm"));
        // A quarantine leaves `<db>*.corrupt-<unix>` behind, a complete
        // copy of the location history. Remove it explicitly rather than
        // rely on the re-open below, which may fail.
        m_db->purgeQuarantine();
        // The re-open goes through the owner, which reads
        // Database::wasReset() straight afterwards and emits the notice.
        if (!m_reopener.reopenAndNotifyReset()) {
            qCWarning(lcData, "ToiletStore: storage could not be reopened after clear");
        }
    }

    // (d) tile cache
    wipeTileCacheDirectory();
    return true;
}

bool ToiletStore::clearAll()
{
    // Identical here; the settings reset is a GUI-thread concern and is
    // done by SearchController::clearAllData().
    return clearCache();
}
