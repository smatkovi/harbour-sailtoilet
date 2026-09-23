#include "StorageWorker.h"

#include "../app/AppPaths.h"
#include "../app/Logging.h"

#include <QDateTime>
#include <QMetaType>

StorageWorker::StorageWorker(QObject *parent)
    : QObject(parent)
    , m_reopener(this)
    , m_store(&m_database, m_reopener)
    , m_open(false)
{
    // The store's reopener is bound in the constructor, not a setter, so the
    // store never exists without a reader of the reset flag behind it.
}

StorageWorker::~StorageWorker()
{
    m_database.close();
}

void StorageWorker::registerMetaTypes()
{
    qRegisterMetaType<BBox>("BBox");
    qRegisterMetaType<QueryKey>("QueryKey");
    qRegisterMetaType<FetchedArea>("FetchedArea");
    qRegisterMetaType<QVector<FetchedArea> >("QVector<FetchedArea>");
    qRegisterMetaType<CacheMeta>("CacheMeta");
    qRegisterMetaType<PositionSample>("PositionSample");
    qRegisterMetaType<ToiletRecord>("ToiletRecord");
    qRegisterMetaType<QVector<ToiletRecord> >("QVector<ToiletRecord>");
    OpeningHours::registerMetaTypes();
}

void StorageWorker::setTileCacheCleaner(const std::function<void()> &cleaner)
{
    m_tileCacheCleaner = cleaner;
    m_store.setTileCacheCleaner(cleaner);
}

bool StorageWorker::ResetNoticeReopener::reopenAndNotifyReset()
{
    return m_worker->reopenWithResetNotice();
}

bool StorageWorker::reopenWithResetNotice()
{
    // The clear closed the database to delete its -wal/-shm sidecars; this
    // puts it back. open() runs again, so this can also quarantine.
    const bool ok = m_database.reopen();
    // Read regardless of `ok`: a re-open that quarantined and then failed
    // has still discarded the user's saved results.
    emitResetNoticeIfPending();
    return ok;
}

void StorageWorker::emitResetNoticeIfPending()
{
    // The single reader of the reset flag. Both writers reach it: the
    // session-start open (openInternal()) and the clear-all re-open
    // (reopenWithResetNotice()). Clearing before emitting makes the notice
    // once per reset event.
    if (m_database.wasReset()) {
        m_database.clearResetFlag();
        emit databaseWasReset();
    }
}

bool StorageWorker::openInternal(const QString &path, const QString &connectionName)
{
    m_open = m_database.open(path, connectionName);
    emitResetNoticeIfPending();
    if (!m_open) {
        // Never fatal: the session runs with no cache and every query goes
        // to the network.
        qCWarning(lcData, "StorageWorker: running without local storage this session");
        emit storageUnavailable();
        return false;
    }
    emit ready();
    return true;
}

void StorageWorker::start()
{
    openInternal(AppPaths::dbPath(), QStringLiteral("sailtoilet-worker"));
}

void StorageWorker::startAt(const QString &dbPath, const QString &connectionName)
{
    openInternal(dbPath, connectionName);
}

void StorageWorker::loadCandidates(quint32 requestId, double lat, double lon, int radiusM)
{
    const ToiletStore::LoadResult r = m_store.loadCandidates(lat, lon, radiusM);
    emit candidatesLoaded(requestId, r.records, r.hours, r.meta);
}

void StorageWorker::ingest(QueryKey key, BBox box, int radiusM, QByteArray body, qint64 fetchedAtUtc)
{
    int count = 0;
    int dropped = 0;
    ToiletStore::IngestError err = ToiletStore::IngestOk;
    if (m_store.ingest(key, box, radiusM, body, fetchedAtUtc, &count, &dropped, &err)) {
        emit ingested(key, count, dropped);
    } else {
        emit ingestFailed(key, int(err));
    }
}

void StorageWorker::freshAreas()
{
    // The worker reads its own clock: a wall-clock value marshalled from
    // the GUI thread would be stale by the queue latency, and freshness is
    // the one comparison where that matters.
    const qint64 nowUtc = QDateTime::currentMSecsSinceEpoch() / 1000;
    emit freshAreasLoaded(m_store.freshAreas(nowUtc));
}

void StorageWorker::clearCache()
{
    m_store.clearCache();
    emit cacheCleared();
}

void StorageWorker::clearAll()
{
    m_store.clearAll();
    emit allCleared();
}

void StorageWorker::stats()
{
    const ToiletStore::Stats s = m_store.stats();
    emit statsLoaded(s.recordCount, s.dbBytes, s.newestFetchUtc);
}

void StorageWorker::shutdown()
{
    m_database.checkpointTruncate();
    m_database.close();
    m_open = false;
}
