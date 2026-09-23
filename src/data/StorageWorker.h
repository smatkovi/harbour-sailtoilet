#ifndef SAILTOILET_STORAGEWORKER_H
#define SAILTOILET_STORAGEWORKER_H

// StorageWorker: the QThread host for Database + ToiletStore, and the only
// object in the app that touches QSqlDatabase.
//
// AppGraph moves an instance onto a dedicated app-lifetime QThread and
// connects QThread::started to start(). Every public slot then runs on that
// thread and every result comes back as a queued signal carrying value
// types only, never a pointer or a reference into worker state.
//
// Auto connections are direct when sender and receiver share a thread, so
// unit tests use the class synchronously by never moving it to a thread.
//
// Every asynchronous read carries a caller-chosen requestId and every write
// its QueryKey; the caller discards superseded results. This class only
// echoes the id back.

#include "../geo/GeoTypes.h"
#include "../search/OpeningHours.h"
#include "Database.h"
#include "ToiletRecord.h"
#include "ToiletStore.h"

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QVector>

#include <functional>

class StorageWorker : public QObject
{
    Q_OBJECT
public:
    explicit StorageWorker(QObject *parent = nullptr);
    ~StorageWorker() override;

    // Registers every metatype this class puts into a queued connection.
    // AppGraph calls it once, before the worker thread starts. Idempotent.
    static void registerMetaTypes();

    // Installed before start(); invoked (on this thread) from clearCache /
    // clearAll. AppGraph passes a callable that hops
    // to the GUI thread with a blocking queued call to
    // NetworkAccess::clearTileCache(), because QNetworkDiskCache is not
    // thread-safe and NetworkAccess is GUI-thread-owned. Safe from
    // deadlock: the GUI thread is never blocked waiting on this worker.
    void setTileCacheCleaner(const std::function<void()> &cleaner);

public slots:
    // Opens the production database (AppPaths::dbPath()).
    void start();
    // Test/alternate entry point: ":memory:" or an explicit temp path.
    void startAt(const QString &dbPath, const QString &connectionName);

    void loadCandidates(quint32 requestId, double lat, double lon, int radiusM);
    void ingest(QueryKey key, BBox box, int radiusM, QByteArray body, qint64 fetchedAtUtc);
    void freshAreas();
    void clearCache();
    void clearAll();
    void stats();

    // PRAGMA wal_checkpoint(TRUNCATE) + clean close. Wired to aboutToQuit
    // via a queued call; the GUI then quits and waits the thread (<= 2 s).
    void shutdown();

signals:
    void ready();
    // The previous database was unusable and has been reset. Emitted once
    // per reset event (a quarantine can also happen on the re-open during a
    // clear-all). The UI shows "Saved results were reset".
    void databaseWasReset();
    void storageUnavailable();

    void candidatesLoaded(quint32 requestId, QVector<ToiletRecord> records,
                          QVector<OpeningHours::RuleSet> hours, CacheMeta meta);
    void ingested(QueryKey key, int count, int dropped);
    // `reason` is a ToiletStore::IngestError value, never a message: the UI
    // maps the class to localised text itself.
    void ingestFailed(QueryKey key, int reason);
    void freshAreasLoaded(QVector<FetchedArea> areas);
    void cacheCleared();
    void allCleared();
    void statsLoaded(int recordCount, qint64 dbBytes, qint64 newestFetchUtc);

private:
    // The store is not a QObject and cannot emit the reset notice, but the
    // re-open it needs during a clear can quarantine. This worker-owned
    // action is passed to ToiletStore's constructor by reference, so a store
    // without it cannot be built.
    //
    // Declared before m_store and destroyed after it, so the reference the
    // store holds is valid for the store's whole life.
    class ResetNoticeReopener : public ToiletStore::DatabaseReopener
    {
    public:
        explicit ResetNoticeReopener(StorageWorker *worker) : m_worker(worker) {}
        bool reopenAndNotifyReset() override;

    private:
        StorageWorker *m_worker;    // the owner; never null, never reseated
    };

    bool openInternal(const QString &path, const QString &connectionName);

    // A quarantine can happen only on the session-start open and the
    // clear-all re-open, and both go through these two functions, so every
    // writer of the reset flag is followed by a reader that emits.
    bool reopenWithResetNotice();
    // The only caller of Database::wasReset().
    void emitResetNoticeIfPending();

    Database m_database;
    ResetNoticeReopener m_reopener;   // declared before m_store: see above
    ToiletStore m_store;
    std::function<void()> m_tileCacheCleaner;
    bool m_open;
};

#endif // SAILTOILET_STORAGEWORKER_H
