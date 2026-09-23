#ifndef SAILTOILET_DATABASE_H
#define SAILTOILET_DATABASE_H

// Database: the only place SQL text exists in this application.
//
// Every statement ToiletStore runs is a string literal declared in the Sql
// namespace below and defined in Database.cpp. ToiletStore prepares them
// and binds values; it never composes, concatenates or .arg()s SQL.
// QSqlQuery::exec(const QString&) is used only for the literal PRAGMA/DDL
// statements in this file.
//
// The one statement whose text varies is the multi-row insert into the TEMP
// `present` table (its VALUES list length follows the batch size). It is
// built by Sql::presentInsertSql(int) from literals, with one placeholder
// per column; the values are still bound.
//
// After open() the db file and its -wal/-shm sidecars are set to 0600. The
// sidecars are forced into existence first with a trivial write
// transaction, because setPermissions() on a missing path is a silent no-op
// and WAL mode would then create -wal with the process umask.
//
// open() never fails fatally. If the file cannot be opened, user_version is
// unreadable, quick_check is not "ok", or a migration fails, the file and
// its sidecars are renamed to <name>.corrupt-<unix> and a fresh database is
// created. wasReset() then reports true once so the UI can show "Saved
// results were reset". Older *.corrupt-* files are deleted on the next
// successful start.
//
// Threading: an instance must be used from exactly one thread
// (StorageWorker's thread in the app, the test thread in tests).
//
// Portions adapted from harbour-sailtide (MIT licence, same author):
//   Copyright (c) 2026 Linuxman. Permission is hereby granted, free of
//   charge, to any person obtaining a copy of this software and associated
//   documentation files (the "Software"), to deal in the Software without
//   restriction. THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY
//   KIND. (Full text: https://gitea.com/Linuxman/harbour-sailtide/LICENSE)

#include <QSqlDatabase>
#include <QString>

// The complete SQL surface of the application. Definitions in Database.cpp.
namespace Sql {

// DDL / PRAGMA — executed with exec(literal) only.
extern const char *const kPragmaJournalWal;
extern const char *const kPragmaSynchronousNormal;
extern const char *const kPragmaForeignKeysOn;
extern const char *const kPragmaAutoVacuumIncremental;
extern const char *const kPragmaTempStoreMemory;
extern const char *const kPragmaUserVersionRead;
extern const char *const kPragmaUserVersionSet1;
extern const char *const kPragmaQuickCheck;
extern const char *const kPragmaPageCount;
extern const char *const kPragmaPageSize;
extern const char *const kPragmaFreelistCount;
extern const char *const kPragmaIncrementalVacuum;
extern const char *const kPragmaWalCheckpointTruncate;
extern const char *const kVacuum;

extern const char *const kCreateToilet;
extern const char *const kCreateToiletLatLonIndex;
extern const char *const kCreateToiletFetchedIndex;
extern const char *const kCreateFetchedArea;
extern const char *const kCreateAreaFetchedIndex;

extern const char *const kCreateTempPresent;
extern const char *const kClearTempPresent;
extern const char *const kDropTempPresent;

// Prepared statements (positional binds, in the order written here).
extern const char *const kSelectCandidatesInBox;
extern const char *const kInsertToilet;
extern const char *const kDeleteVanishedInBox;
extern const char *const kInsertFetchedArea;
extern const char *const kSelectAreasSince;
extern const char *const kDeleteToiletsOlderThan;
extern const char *const kDeleteAreasOlderThan;
extern const char *const kCountToilets;
extern const char *const kSelectOldestArea;
extern const char *const kDeleteAreaByKey;
extern const char *const kDeleteToiletsInBox;
extern const char *const kDeleteAllToilets;
extern const char *const kDeleteAllAreas;
extern const char *const kSelectStats;

// "INSERT INTO present (osm_type, osm_id) VALUES (?,?),(?,?)..." with
// exactly `rowCount` value groups. Built from literals here so that no SQL
// text is ever assembled outside this translation unit. rowCount is clamped
// to [1, kPresentBatchRows].
QString presentInsertSql(int rowCount);

} // namespace Sql

class Database
{
public:
    Database();
    ~Database();

    // path == ":memory:" selects the in-memory mode used by tests: no
    // permission fixing, no corruption quarantine (there is no file), no
    // WAL sidecars. Any other path is the production file-backed mode.
    // Returns false only if even the freshly recreated database could not
    // be opened; the caller then runs with no cache but must still start.
    bool open(const QString &path, const QString &connectionName);
    // Closes and re-opens the same path under the same connection name, so
    // "Clear all data" can delete the -wal/-shm sidecars while closed.
    //
    // This runs open() again and can therefore quarantine, so its one
    // caller is StorageWorker::reopenWithResetNotice(), which reads the reset
    // flag right afterwards. Calling it directly would raise a notice nobody
    // delivers.
    bool reopen();
    void close();
    bool isOpen() const;
    QSqlDatabase &db();
    const QString &path() const;
    bool isMemory() const;

    // One-time flag: true when the previous database was quarantined and
    // replaced during open() or reopen(). Its only reader is
    // StorageWorker::emitResetNoticeIfPending(); a second reader could
    // swallow the notice.
    bool wasReset() const;
    void clearResetFlag();

    // Removes every `<db>*.corrupt-<unix>` file the quarantine left behind,
    // including one set aside during this session. "Clear all data" must
    // remove every location-bearing byte, and purgeOldQuarantine() only runs
    // on a later successful open.
    void purgeQuarantine();

    // PRAGMA wal_checkpoint(TRUNCATE). Used on shutdown and by clearCache.
    bool checkpointTruncate();
    // Re-asserts 0600 on the db file and both sidecars.
    bool applyFilePermissions();

    static const int kSchemaVersion = 1;
    // Rows per multi-row insert into the TEMP present table. Each row binds
    // two parameters, so this must stay at or below 499: SQLite before
    // 3.32.0 caps a statement at 999 placeholders by default, and the
    // on-device SQLite version is not pinned.
    static const int kPresentBatchRows = 499;

private:
    bool openConnection(const QString &path, const QString &connectionName);
    bool applyPragmas();
    bool integrityOk();
    bool readUserVersion(int *version);
    bool migrate();
    bool touchWalSidecars();
    void quarantine(const QString &path);
    void purgeOldQuarantine(const QString &path);
    void dropConnection();

    QSqlDatabase m_db;
    QString m_connectionName;
    QString m_path;
    bool m_memory;
    bool m_wasReset;
};

#endif // SAILTOILET_DATABASE_H
