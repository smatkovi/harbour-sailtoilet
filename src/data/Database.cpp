#include "Database.h"

#include "../app/Logging.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QVariant>

// Every SQL string in the application, as a literal, here.
namespace Sql {

const char *const kPragmaJournalWal            = "PRAGMA journal_mode = WAL";
const char *const kPragmaSynchronousNormal     = "PRAGMA synchronous = NORMAL";
const char *const kPragmaForeignKeysOn         = "PRAGMA foreign_keys = ON";
const char *const kPragmaAutoVacuumIncremental = "PRAGMA auto_vacuum = INCREMENTAL";
// The TEMP `present` table holds OSM ids from the response. Keeping the
// temp store in memory means they never reach a file outside the app
// database, where a wipe could not reach them.
const char *const kPragmaTempStoreMemory       = "PRAGMA temp_store = MEMORY";
const char *const kPragmaUserVersionRead       = "PRAGMA user_version";
const char *const kPragmaUserVersionSet1       = "PRAGMA user_version = 1";
const char *const kPragmaQuickCheck            = "PRAGMA quick_check";
const char *const kPragmaPageCount             = "PRAGMA page_count";
const char *const kPragmaPageSize              = "PRAGMA page_size";
const char *const kPragmaFreelistCount         = "PRAGMA freelist_count";
const char *const kPragmaIncrementalVacuum     = "PRAGMA incremental_vacuum";
const char *const kPragmaWalCheckpointTruncate = "PRAGMA wal_checkpoint(TRUNCATE)";
const char *const kVacuum                      = "VACUUM";

const char *const kCreateToilet =
    "CREATE TABLE IF NOT EXISTS toilet ("
    "  osm_type       TEXT    NOT NULL CHECK (osm_type IN ('node','way','relation')),"
    "  osm_id         INTEGER NOT NULL CHECK (osm_id > 0),"
    "  lat            REAL    NOT NULL CHECK (lat BETWEEN -90 AND 90),"
    "  lon            REAL    NOT NULL CHECK (lon BETWEEN -180 AND 180),"
    "  name           TEXT,   fee TEXT,  charge TEXT,  opening_hours TEXT,  access TEXT,"
    "  wheelchair     TEXT,   changing_table TEXT,  unisex TEXT,  male TEXT,  female TEXT,"
    "  disposal       TEXT,   operator TEXT,  description TEXT,  level TEXT,  check_date TEXT,"
    "  fetched_at     INTEGER NOT NULL,"
    "  PRIMARY KEY (osm_type, osm_id)"
    ") WITHOUT ROWID";
const char *const kCreateToiletLatLonIndex =
    "CREATE INDEX IF NOT EXISTS idx_toilet_lat_lon ON toilet (lat, lon)";
const char *const kCreateToiletFetchedIndex =
    "CREATE INDEX IF NOT EXISTS idx_toilet_fetched ON toilet (fetched_at)";
const char *const kCreateFetchedArea =
    "CREATE TABLE IF NOT EXISTS fetched_area ("
    "  area_key       TEXT    PRIMARY KEY,"
    "  south REAL NOT NULL, west REAL NOT NULL, north REAL NOT NULL, east REAL NOT NULL,"
    "  radius_m       INTEGER NOT NULL CHECK (radius_m IN (500,1000,2000,5000)),"
    "  fetched_at     INTEGER NOT NULL,"
    "  element_count  INTEGER NOT NULL"
    ")";
const char *const kCreateAreaFetchedIndex =
    "CREATE INDEX IF NOT EXISTS idx_area_fetched ON fetched_area (fetched_at)";

// The replace-in-box set difference uses a TEMP table, never an IN-list
// built by string concatenation.
const char *const kCreateTempPresent =
    "CREATE TEMP TABLE IF NOT EXISTS present (osm_type TEXT, osm_id INTEGER)";
const char *const kClearTempPresent = "DELETE FROM present";
const char *const kDropTempPresent  = "DROP TABLE IF EXISTS present";

const char *const kSelectCandidatesInBox =
    "SELECT osm_type, osm_id, lat, lon, name, fee, charge, opening_hours, access,"
    " wheelchair, changing_table, unisex, male, female, disposal, operator,"
    " description, level, check_date, fetched_at"
    " FROM toilet WHERE lat BETWEEN ? AND ? AND lon BETWEEN ? AND ?";

// INSERT OR REPLACE against the (osm_type, osm_id) primary key rather than
// UPSERT (SQLite 3.24.0+): the device SQLite version is not pinned, and
// INSERT OR REPLACE works on every version.
const char *const kInsertToilet =
    "INSERT OR REPLACE INTO toilet (osm_type, osm_id, lat, lon, name, fee, charge,"
    " opening_hours, access, wheelchair, changing_table, unisex, male, female,"
    " disposal, operator, description, level, check_date, fetched_at)"
    " VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)";

// Correlated NOT EXISTS rather than the row-value `NOT IN` form: row values
// need SQLite 3.15.0, and `NOT IN` over a subquery containing a NULL
// returns no rows, which would silently disable eviction.
const char *const kDeleteVanishedInBox =
    "DELETE FROM toilet WHERE lat BETWEEN ? AND ? AND lon BETWEEN ? AND ?"
    " AND NOT EXISTS (SELECT 1 FROM present p"
    "                 WHERE p.osm_type = toilet.osm_type AND p.osm_id = toilet.osm_id)";

const char *const kInsertFetchedArea =
    "INSERT OR REPLACE INTO fetched_area (area_key, south, west, north, east,"
    " radius_m, fetched_at, element_count) VALUES (?,?,?,?,?,?,?,?)";

const char *const kSelectAreasSince =
    "SELECT area_key, south, west, north, east, radius_m, fetched_at, element_count"
    " FROM fetched_area WHERE fetched_at >= ? ORDER BY fetched_at DESC, area_key ASC";

const char *const kDeleteToiletsOlderThan = "DELETE FROM toilet WHERE fetched_at < ?";
const char *const kDeleteAreasOlderThan   = "DELETE FROM fetched_area WHERE fetched_at < ?";

const char *const kCountToilets = "SELECT COUNT(*) FROM toilet";

// Deterministic eviction order: oldest fetch first, area_key as the
// tie-break so two identical ingest sequences always evict identically.
const char *const kSelectOldestArea =
    "SELECT area_key, south, west, north, east FROM fetched_area"
    " ORDER BY fetched_at ASC, area_key ASC LIMIT 1";
const char *const kDeleteAreaByKey   = "DELETE FROM fetched_area WHERE area_key = ?";
// Evicting an area deletes only the toilets no other fetched area still
// covers; otherwise a newer overlapping area would lose rows while still
// counting as fresh coverage. Parameters: south, north, west, east, then
// the evicted area_key.
const char *const kDeleteToiletsInBox =
    "DELETE FROM toilet WHERE lat BETWEEN ? AND ? AND lon BETWEEN ? AND ?"
    " AND NOT EXISTS (SELECT 1 FROM fetched_area a WHERE a.area_key <> ?"
    " AND toilet.lat BETWEEN a.south AND a.north"
    " AND toilet.lon BETWEEN a.west AND a.east)";

const char *const kDeleteAllToilets = "DELETE FROM toilet";
const char *const kDeleteAllAreas   = "DELETE FROM fetched_area";

const char *const kSelectStats = "SELECT COUNT(*), COALESCE(MAX(fetched_at), 0) FROM toilet";

QString presentInsertSql(int rowCount)
{
    const int rows = qBound(1, rowCount, Database::kPresentBatchRows);
    // Built from literals; the only variable part is how many fixed
    // "(?,?)" groups are appended. No caller-supplied text reaches this.
    QString sql = QString::fromLatin1("INSERT INTO present (osm_type, osm_id) VALUES ");
    sql.reserve(sql.size() + rows * 7);
    for (int i = 0; i < rows; ++i) {
        if (i > 0) {
            sql += QLatin1Char(',');
        }
        sql += QLatin1String("(?,?)");
    }
    return sql;
}

} // namespace Sql

// ---------------------------------------------------------------------------

namespace {

const char *const kMemoryPath = ":memory:";

QStringList sidecarSuffixes()
{
    QStringList s;
    s << QString() << QStringLiteral("-wal") << QStringLiteral("-shm");
    return s;
}

} // namespace

const int Database::kSchemaVersion;
const int Database::kPresentBatchRows;

Database::Database()
    : m_memory(false)
    , m_wasReset(false)
{
}

Database::~Database()
{
    close();
}

bool Database::isOpen() const
{
    return m_db.isValid() && m_db.isOpen();
}

QSqlDatabase &Database::db()
{
    return m_db;
}

const QString &Database::path() const
{
    return m_path;
}

bool Database::isMemory() const
{
    return m_memory;
}

bool Database::wasReset() const
{
    return m_wasReset;
}

void Database::clearResetFlag()
{
    m_wasReset = false;
}

void Database::dropConnection()
{
    if (m_db.isValid() && m_db.isOpen()) {
        m_db.close();
    }
    const QString name = m_connectionName;
    m_db = QSqlDatabase();          // release our own handle first
    if (!name.isEmpty() && QSqlDatabase::contains(name)) {
        QSqlDatabase::removeDatabase(name);
    }
}

void Database::close()
{
    // The connection name and the path are kept: reopen() needs both.
    dropConnection();
}

bool Database::openConnection(const QString &path, const QString &connectionName)
{
    m_connectionName = connectionName;
    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
    m_db.setDatabaseName(path);
    return m_db.open();
}

bool Database::applyPragmas()
{
    QSqlQuery q(m_db);
    // exec(literal) is the only permitted form for PRAGMA/DDL.
    bool ok = q.exec(QLatin1String(Sql::kPragmaForeignKeysOn));
    ok = q.exec(QLatin1String(Sql::kPragmaAutoVacuumIncremental)) && ok;
    ok = q.exec(QLatin1String(Sql::kPragmaTempStoreMemory)) && ok;
    if (!m_memory) {
        // WAL is meaningless (and unsupported) for :memory:.
        ok = q.exec(QLatin1String(Sql::kPragmaJournalWal)) && ok;
        ok = q.exec(QLatin1String(Sql::kPragmaSynchronousNormal)) && ok;
    }
    return ok;
}

bool Database::integrityOk()
{
    // quick_check is the cheap structural check; a corrupt page
    // or a non-SQLite file fails here (or already failed at open()).
    QSqlQuery q(m_db);
    if (!q.exec(QLatin1String(Sql::kPragmaQuickCheck)) || !q.next()) {
        return false;
    }
    return q.value(0).toString().compare(QStringLiteral("ok"), Qt::CaseInsensitive) == 0;
}

bool Database::readUserVersion(int *version)
{
    QSqlQuery q(m_db);
    if (!q.exec(QLatin1String(Sql::kPragmaUserVersionRead)) || !q.next()) {
        return false;
    }
    bool ok = false;
    const int v = q.value(0).toInt(&ok);
    if (!ok || v < 0) {
        return false;
    }
    *version = v;
    return true;
}

bool Database::migrate()
{
    int version = 0;
    if (!readUserVersion(&version)) {
        return false;
    }
    if (version > kSchemaVersion) {
        // A database written by a newer build. Treat as unusable rather
        // than guessing at its schema; the quarantine path resets it.
        return false;
    }
    if (version == kSchemaVersion) {
        return true;
    }

    QSqlQuery q(m_db);
    bool ok = true;
    if (version < 1) {
        ok = ok && q.exec(QLatin1String(Sql::kCreateToilet));
        ok = ok && q.exec(QLatin1String(Sql::kCreateToiletLatLonIndex));
        ok = ok && q.exec(QLatin1String(Sql::kCreateToiletFetchedIndex));
        ok = ok && q.exec(QLatin1String(Sql::kCreateFetchedArea));
        ok = ok && q.exec(QLatin1String(Sql::kCreateAreaFetchedIndex));
        ok = ok && q.exec(QLatin1String(Sql::kPragmaUserVersionSet1));
    }
    if (!ok) {
        qCWarning(lcData, "Database: schema migration failed");
    }
    return ok;
}

bool Database::touchWalSidecars()
{
    if (m_memory) {
        return true;
    }
    // -wal and -shm must exist before setPermissions() can affect them. A
    // write transaction creates them; rewriting user_version is the smallest
    // idempotent write.
    if (!m_db.transaction()) {
        return false;
    }
    QSqlQuery q(m_db);
    if (!q.exec(QLatin1String(Sql::kPragmaUserVersionSet1))) {
        m_db.rollback();
        return false;
    }
    if (!m_db.commit()) {
        m_db.rollback();
        return false;
    }
    return true;
}

bool Database::applyFilePermissions()
{
    if (m_memory || m_path.isEmpty()) {
        return true;
    }
    // 0600: owner read/write only, on the db and both WAL sidecars.
    const QFileDevice::Permissions perms = QFileDevice::ReadOwner | QFileDevice::WriteOwner;
    const QStringList suffixes = sidecarSuffixes();
    bool ok = true;
    for (int i = 0; i < suffixes.size(); ++i) {
        const QString p = m_path + suffixes.at(i);
        if (QFileInfo::exists(p)) {
            ok = QFile::setPermissions(p, perms) && ok;
        }
    }
    return ok;
}

void Database::quarantine(const QString &path)
{
    // Rename rather than delete: the corrupt file is the only evidence if
    // this ever needs diagnosing.
    const qint64 stamp = QDateTime::currentMSecsSinceEpoch() / 1000;
    const QString suffixBase = QStringLiteral(".corrupt-") + QString::number(stamp);
    const QStringList suffixes = sidecarSuffixes();
    for (int i = 0; i < suffixes.size(); ++i) {
        const QString from = path + suffixes.at(i);
        if (!QFileInfo::exists(from)) {
            continue;
        }
        const QString to = path + suffixes.at(i) + suffixBase;
        if (!QFile::rename(from, to)) {
            // Renaming failed (read-only dir, name clash). Removing is the
            // only remaining way to guarantee a usable database; the user's
            // cache is expendable, a wedged app is not.
            QFile::remove(from);
        }
    }
    // No path, size or SQL error text is logged.
    qCWarning(lcData, "Database: unusable file quarantined, starting from empty");
}

void Database::purgeQuarantine()
{
    // Unlike purgeOldQuarantine(), this also removes a file quarantined
    // during this session: the user asked for everything to go.
    if (m_memory) {
        return;
    }
    const QString p = path();
    if (p.isEmpty()) {
        return;
    }
    purgeOldQuarantine(p);
}

void Database::purgeOldQuarantine(const QString &path)
{
    const QFileInfo info(path);
    QDir dir(info.absolutePath());
    if (!dir.exists()) {
        return;
    }
    QStringList filters;
    filters << info.fileName() + QStringLiteral(".corrupt-*")
            << info.fileName() + QStringLiteral("-wal.corrupt-*")
            << info.fileName() + QStringLiteral("-shm.corrupt-*");
    const QStringList stale = dir.entryList(filters, QDir::Files);
    for (int i = 0; i < stale.size(); ++i) {
        QFile::remove(dir.absoluteFilePath(stale.at(i)));
    }
}

bool Database::open(const QString &path, const QString &connectionName)
{
    close();
    m_path = path;
    m_memory = (path == QLatin1String(kMemoryPath));
    m_wasReset = false;

    // Two attempts at most: the original file, then a freshly created one
    // after quarantine. Never abort or block.
    for (int attempt = 0; attempt < 2; ++attempt) {
        bool good = openConnection(path, connectionName);
        if (good) {
            good = applyPragmas();
        }
        if (good && !m_memory) {
            good = integrityOk();
        }
        if (good) {
            int version = 0;
            good = readUserVersion(&version);
        }
        if (good) {
            good = migrate();
        }
        if (good) {
            good = touchWalSidecars();
        }

        if (good) {
            applyFilePermissions();
            // Only on a start that did not itself quarantine, so the file
            // this call just set aside survives until the next start.
            if (!m_memory && !m_wasReset) {
                purgeOldQuarantine(path);
            }
            return true;
        }

        dropConnection();
        if (m_memory || attempt == 1) {
            // An in-memory database that will not open, or a second
            // failure on a brand-new file: give up on storage, but return
            // control immediately. StorageWorker reports this as a
            // no-cache session; the app still runs.
            qCWarning(lcData, "Database: storage unavailable this session");
            return false;
        }
        quarantine(path);
        m_wasReset = true;
    }
    return false;
}

bool Database::reopen()
{
    const QString path = m_path;
    const QString name = m_connectionName;
    if (path.isEmpty() || name.isEmpty()) {
        return false;
    }
    const bool wasReset = m_wasReset;
    const bool ok = open(path, name);
    // open() clears the flag on entry, so OR in a reset raised before this
    // call. The only caller, StorageWorker::reopenWithResetNotice(), reads
    // the flag straight afterwards via emitResetNoticeIfPending().
    m_wasReset = m_wasReset || wasReset;
    return ok;
}

bool Database::checkpointTruncate()
{
    if (!isOpen() || m_memory) {
        return true;
    }
    QSqlQuery q(m_db);
    return q.exec(QLatin1String(Sql::kPragmaWalCheckpointTruncate));
}
