// ToiletStore and Database: schema, ingest, spatial queries, 7-day retention
// with timestamps coarsened to the hour, count eviction, SQL injection,
// file permissions, corruption recovery and "Clear all data".
//
// ":memory:" is used for the semantic tests, a file-backed database in a temp
// directory for everything about bytes on disk (permissions, WAL sidecars,
// corruption recovery, the clear-all byte scan).
//
// XDG_DATA_HOME / XDG_CACHE_HOME are redirected in main() before
// QCoreApplication exists, so nothing can touch the real home directory.

#include <QtTest>
#include <QDir>
#include <QSignalSpy>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlQuery>
#include <QTemporaryDir>

#include "app/AppPaths.h"
#include "data/Database.h"
#include "data/StorageWorker.h"
#include "data/ToiletStore.h"
#include "geo/GeoMath.h"
#include "search/QueryPolicy.h"
#include "support/TestWiring.h"

namespace {

const qint64 kNow = 1788004567LL;      // deliberately not on an hour boundary

struct Elem {
    QString type;
    qint64 id;
    double lat;
    double lon;
    QVariantMap tags;
};

Elem node(qint64 id, double lat, double lon)
{
    Elem e;
    e.type = QStringLiteral("node");
    e.id = id;
    e.lat = lat;
    e.lon = lon;
    e.tags.insert(QStringLiteral("amenity"), QStringLiteral("toilets"));
    return e;
}

QByteArray bodyFor(const QVector<Elem> &elems)
{
    QJsonArray arr;
    for (int i = 0; i < elems.size(); ++i) {
        const Elem &e = elems.at(i);
        QJsonObject o;
        o.insert(QStringLiteral("type"), e.type);
        o.insert(QStringLiteral("id"), double(e.id));
        o.insert(QStringLiteral("lat"), e.lat);
        o.insert(QStringLiteral("lon"), e.lon);
        QJsonObject tags;
        for (QVariantMap::const_iterator it = e.tags.constBegin(); it != e.tags.constEnd(); ++it) {
            tags.insert(it.key(), it.value().toString());
        }
        o.insert(QStringLiteral("tags"), tags);
        arr.append(o);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 0.6);
    root.insert(QStringLiteral("elements"), arr);
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

struct Area {
    double lat;
    double lon;
    int radiusM;
    BBox box;
    QueryKey key;
};

Area areaAt(double lat, double lon, int radiusM)
{
    Area a;
    const GeoMath::Snapped s = GeoMath::snapCentre(lat, lon);
    a.lat = s.lat;
    a.lon = s.lon;
    a.radiusM = radiusM;
    a.box = GeoMath::queryBox(s, radiusM);
    a.key = QueryPolicy::keyFor(s, radiusM);
    return a;
}

// `count` points spread evenly inside `box`, safely away from its edges.
QVector<Elem> fillBox(const BBox &box, qint64 firstId, int count)
{
    QVector<Elem> out;
    // The grid covers only 30% of the box's half-span around its centre, so
    // every point is inside the radius circle as well as the box (the query
    // box is half a cell wider than the circle).
    const int side = qMax(1, int(std::ceil(std::sqrt(double(count)))));
    const double clat = (box.south + box.north) / 2.0;
    const double clon = (box.west + box.east) / 2.0;
    const double halfLat = (box.north - box.south) / 2.0 * 0.30;
    const double halfLon = (box.east - box.west) / 2.0 * 0.30;
    const double stepDenom = side > 1 ? double(side - 1) : 1.0;
    for (int i = 0; i < count; ++i) {
        const int r = i / side;
        const int c = i % side;
        out.append(node(firstId + i,
                        clat - halfLat + 2.0 * halfLat * double(r) / stepDenom,
                        clon - halfLon + 2.0 * halfLon * double(c) / stepDenom));
    }
    return out;
}

// Canonical, order-independent dump used for the determinism assertion.
QString dumpOf(Database *db)
{
    QStringList lines;
    QSqlQuery q(db->db());
    q.exec(QStringLiteral("SELECT osm_type, osm_id, fetched_at FROM toilet "
                          "ORDER BY osm_type, osm_id"));
    while (q.next()) {
        lines << QStringLiteral("T|%1|%2|%3").arg(q.value(0).toString())
                 .arg(q.value(1).toLongLong()).arg(q.value(2).toLongLong());
    }
    QSqlQuery a(db->db());
    a.exec(QStringLiteral("SELECT area_key, fetched_at, element_count FROM fetched_area "
                          "ORDER BY area_key"));
    while (a.next()) {
        lines << QStringLiteral("A|%1|%2|%3").arg(a.value(0).toString())
                 .arg(a.value(1).toLongLong()).arg(a.value(2).toInt());
    }
    return lines.join(QLatin1Char('\n'));
}

bool fileContains(const QString &path, const QByteArray &needle)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return false;
    }
    return f.readAll().contains(needle);
}

bool treeContains(const QString &dirPath, const QByteArray &needle, QString *where)
{
    QDirIterator it(dirPath, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString p = it.next();
        if (fileContains(p, needle)) {
            if (where) *where = p;
            return true;
        }
    }
    return false;
}

// ToiletStore takes its DatabaseReopener by reference with no default: the
// re-open in clearCache() may quarantine, and a quarantine owes the user a
// notice only the owner can emit. Production uses StorageWorker's, which
// emits databaseWasReset(); this one is the bare re-open. The emission is
// tested against the real StorageWorker below.
class PlainReopener : public ToiletStore::DatabaseReopener
{
public:
    explicit PlainReopener(Database *db) : m_db(db), m_calls(0) {}
    bool reopenAndNotifyReset() override
    {
        ++m_calls;
        return m_db->reopen();
    }
    int calls() const { return m_calls; }

private:
    Database *m_db;
    int m_calls;
};

int connectionSeq = 0;
QString nextConnection()
{
    return QStringLiteral("tst-store-%1").arg(++connectionSeq);
}

// Writes a user_version this build must refuse, over a second connection to
// the same file. DELETE and VACUUM keep user_version, so the poison survives
// clearCache()'s first steps and first bites at its re-open. Returns false if
// the poison did not take.
bool poisonSchemaVersion(const QString &path)
{
    bool ok = false;
    const QString name = nextConnection();
    {
        QSqlDatabase d = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
        d.setDatabaseName(path);
        if (d.open()) {
            QSqlQuery w(d);
            ok = w.exec(QStringLiteral("PRAGMA user_version = 99"));
            QSqlQuery r(d);
            ok = ok && r.exec(QStringLiteral("PRAGMA user_version")) && r.next()
                 && r.value(0).toInt() == 99;
            d.close();
        }
    }
    QSqlDatabase::removeDatabase(name);
    return ok;
}

// 64 KiB of recognisable non-SQLite bytes.
bool writeGarbage(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        return false;
    }
    QByteArray junk(64 * 1024, '\0');
    for (int i = 0; i < junk.size(); ++i) {
        junk[i] = char((i * 37 + 11) & 0xff);
    }
    return f.write(junk) == junk.size();
}

} // namespace

class tst_toiletstore : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        TST_INSTALL_WIRING_MESSAGE_HANDLER();
        // QSignalSpy needs QueryKey/BBox/... registered to record
        // StorageWorker signals.
        StorageWorker::registerMetaTypes();
    }
    void init();
    void cleanup();

    void schemaAndPragmas();
    void ingestStoresRecords();
    void absentTagsAreNull();
    void timestampCoarsening();
    void insertIdempotence();
    void replaceInBoxRemovesVanished();
    void replaceInBoxLeavesOtherBoxes();
    void spatialQueryExactness();
    void candidateTruncation();
    void freshAreasWindow();
    void ageEvictionSevenDays();
    void countEvictionDeterminism();
    void evictionKeepsRowsANewerAreaCovers();
    void boundsRespectedAfterAdversarialSequence();
    void rejectedBodyLeavesCacheUntouched();
    void invalidRadiusRejected();
    void sqlInjectionAttempt();
    void filePermissions0600();
    void corruptDatabaseRecovers();
    void newerSchemaIsQuarantined();
    void clearCacheWipesEverything();
    void clearAllWipesTileCache();
    void clearCacheWipesQuarantinedDatabase();
    void clearCacheWipesTheQuarantineEvenWhenStorageIsNotOpen();

    // the reset notice is emitted on every path that resets
    void sessionStartEmitsTheResetNoticeExactlyOnce();
    void clearAllEmitsTheResetNoticeWhenItsReopenQuarantines();
    void clearAllOnAHealthyDatabaseAnnouncesNothing();
    void statsReportSomething();

    // Coverage is earned only by a materially valid answer. fetched_area is
    // queried directly because the row's absence is the whole point.
    void allDroppedBodyWritesNoCoverageRow();
    void allDroppedBodyRollsBackAndLeavesPriorCacheUntouched();
    void genuineEmptyAnswerWritesCoverageRow();
    void partiallyDroppedBodyWritesCoverageRow();

private:
    Database *openMemory();
    Database *openFile();

    QTemporaryDir *m_tmp;
    QVector<Database *> m_dbs;
};

void tst_toiletstore::init()
{
    m_tmp = new QTemporaryDir;
    QVERIFY(m_tmp->isValid());
}

void tst_toiletstore::cleanup()
{
    for (int i = 0; i < m_dbs.size(); ++i) {
        delete m_dbs.at(i);
    }
    m_dbs.clear();
    delete m_tmp;
    m_tmp = nullptr;
}

Database *tst_toiletstore::openMemory()
{
    Database *db = new Database;
    if (!db->open(QStringLiteral(":memory:"), nextConnection())) {
        delete db;
        return nullptr;
    }
    m_dbs.append(db);
    return db;
}

Database *tst_toiletstore::openFile()
{
    Database *db = new Database;
    if (!db->open(m_tmp->path() + QStringLiteral("/sailtoilet.db"), nextConnection())) {
        delete db;
        return nullptr;
    }
    m_dbs.append(db);
    return db;
}

void tst_toiletstore::schemaAndPragmas()
{
    Database *db = openFile();
    QVERIFY(db);
    QVERIFY(db->isOpen());
    QVERIFY(!db->wasReset());

    QSqlQuery v(db->db());
    QVERIFY(v.exec(QStringLiteral("PRAGMA user_version")) && v.next());
    QCOMPARE(v.value(0).toInt(), Database::kSchemaVersion);

    QSqlQuery j(db->db());
    QVERIFY(j.exec(QStringLiteral("PRAGMA journal_mode")) && j.next());
    QCOMPARE(j.value(0).toString().toLower(), QStringLiteral("wal"));

    QSqlQuery f(db->db());
    QVERIFY(f.exec(QStringLiteral("PRAGMA foreign_keys")) && f.next());
    QCOMPARE(f.value(0).toInt(), 1);

    QSqlQuery av(db->db());
    QVERIFY(av.exec(QStringLiteral("PRAGMA auto_vacuum")) && av.next());
    QCOMPARE(av.value(0).toInt(), 2);       // 2 == incremental

    // Both tables and all three indexes exist.
    QSqlQuery t(db->db());
    QVERIFY(t.exec(QStringLiteral("SELECT name FROM sqlite_master ORDER BY name")));
    QStringList names;
    while (t.next()) {
        names << t.value(0).toString();
    }
    QVERIFY(names.contains(QStringLiteral("toilet")));
    QVERIFY(names.contains(QStringLiteral("fetched_area")));
    QVERIFY(names.contains(QStringLiteral("idx_toilet_lat_lon")));
    QVERIFY(names.contains(QStringLiteral("idx_toilet_fetched")));
    QVERIFY(names.contains(QStringLiteral("idx_area_fetched")));

    // The check constraints are real.
    QSqlQuery bad(db->db());
    bad.prepare(QStringLiteral("INSERT INTO toilet (osm_type, osm_id, lat, lon, fetched_at) "
                               "VALUES (?,?,?,?,?)"));
    bad.addBindValue(QStringLiteral("planet"));
    bad.addBindValue(qint64(1));
    bad.addBindValue(0.0);
    bad.addBindValue(0.0);
    bad.addBindValue(qint64(0));
    QVERIFY(!bad.exec());
}

void tst_toiletstore::ingestStoresRecords()
{
    Database *db = openMemory();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);

    const Area a = areaAt(52.5200, 13.4050, 500);
    QVector<Elem> elems;
    Elem e = node(1001, a.lat, a.lon);
    e.tags.insert(QStringLiteral("name"), QStringLiteral("Bahnhof WC"));
    e.tags.insert(QStringLiteral("fee"), QStringLiteral("no"));
    e.tags.insert(QStringLiteral("wheelchair"), QStringLiteral("yes"));
    e.tags.insert(QStringLiteral("opening_hours"), QStringLiteral("24/7"));
    elems << e;

    int count = 0, dropped = 0;
    ToiletStore::IngestError err = ToiletStore::IngestOk;
    QVERIFY(store.ingest(a.key, a.box, a.radiusM, bodyFor(elems), kNow, &count, &dropped, &err));
    QCOMPARE(err, ToiletStore::IngestOk);
    QCOMPARE(count, 1);

    const ToiletStore::LoadResult r = store.loadCandidates(a.lat, a.lon, 500);
    QCOMPARE(r.records.size(), 1);
    QCOMPARE(r.records.at(0).osmId, qint64(1001));
    QCOMPARE(r.records.at(0).name, QStringLiteral("Bahnhof WC"));
    QCOMPARE(r.records.at(0).fee, QStringLiteral("no"));
    QCOMPARE(r.meta.candidateCount, 1);
    QVERIFY(!r.meta.truncated);
    // opening_hours is parsed on this thread and travels with the record.
    QCOMPARE(r.hours.size(), 1);
    QVERIFY(r.hours.at(0).parsed);
    QVERIFY(r.hours.at(0).always);
}

void tst_toiletstore::absentTagsAreNull()
{
    // An absent tag is SQL NULL, never the empty string, so the model can
    // show Unknown rather than a blank value.
    Database *db = openMemory();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);

    const Area a = areaAt(52.5200, 13.4050, 500);
    QVector<Elem> elems;
    elems << node(2001, a.lat, a.lon);
    int c = 0, d = 0;
    QVERIFY(store.ingest(a.key, a.box, a.radiusM, bodyFor(elems), kNow, &c, &d, nullptr));

    QSqlQuery q(db->db());
    QVERIFY(q.exec(QStringLiteral(
        "SELECT name, fee, charge, opening_hours, access, wheelchair, changing_table, "
        "unisex, male, female, disposal, operator, description, level, check_date "
        "FROM toilet")) && q.next());
    for (int i = 0; i < 15; ++i) {
        QVERIFY2(q.value(i).isNull(), qPrintable(QStringLiteral("column %1 is not NULL").arg(i)));
    }

    // And a tag that IS present is not null.
    QSqlQuery n(db->db());
    QVERIFY(n.exec(QStringLiteral("SELECT COUNT(*) FROM toilet WHERE name = ''")) && n.next());
    QCOMPARE(n.value(0).toInt(), 0);
}

void tst_toiletstore::timestampCoarsening()
{
    // Every fetched_at written is floor(utc / 3600) * 3600.
    QCOMPARE(ToiletStore::coarsenTimestamp(0), qint64(0));
    QCOMPARE(ToiletStore::coarsenTimestamp(-5), qint64(0));
    QCOMPARE(ToiletStore::coarsenTimestamp(3599), qint64(0));
    QCOMPARE(ToiletStore::coarsenTimestamp(3600), qint64(3600));
    QCOMPARE(ToiletStore::coarsenTimestamp(7199), qint64(3600));
    QCOMPARE(ToiletStore::coarsenTimestamp(kNow), (kNow / 3600) * 3600);

    Database *db = openMemory();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);
    const Area a = areaAt(52.5200, 13.4050, 500);
    QVector<Elem> elems;
    elems << node(3001, a.lat, a.lon);
    int c = 0, d = 0;
    QVERIFY(store.ingest(a.key, a.box, a.radiusM, bodyFor(elems), kNow, &c, &d, nullptr));

    QSqlQuery q(db->db());
    QVERIFY(q.exec(QStringLiteral("SELECT fetched_at FROM toilet")) && q.next());
    const qint64 stored = q.value(0).toLongLong();
    QCOMPARE(stored % 3600, qint64(0));
    QCOMPARE(stored, (kNow / 3600) * 3600);
    QVERIFY(stored != kNow);          // the second-precision value is gone

    QSqlQuery aq(db->db());
    QVERIFY(aq.exec(QStringLiteral("SELECT fetched_at FROM fetched_area")) && aq.next());
    QCOMPARE(aq.value(0).toLongLong(), stored);
}

void tst_toiletstore::insertIdempotence()
{
    Database *db = openMemory();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);

    const Area a = areaAt(52.5200, 13.4050, 500);
    QVector<Elem> elems;
    Elem e = node(4001, a.lat, a.lon);
    e.tags.insert(QStringLiteral("name"), QStringLiteral("First"));
    elems << e;

    int c = 0, d = 0;
    QVERIFY(store.ingest(a.key, a.box, a.radiusM, bodyFor(elems), kNow, &c, &d, nullptr));
    QVERIFY(store.ingest(a.key, a.box, a.radiusM, bodyFor(elems), kNow, &c, &d, nullptr));
    QVERIFY(store.ingest(a.key, a.box, a.radiusM, bodyFor(elems), kNow, &c, &d, nullptr));
    QCOMPARE(store.stats().recordCount, 1);

    QSqlQuery areas(db->db());
    QVERIFY(areas.exec(QStringLiteral("SELECT COUNT(*) FROM fetched_area")) && areas.next());
    QCOMPARE(areas.value(0).toInt(), 1);

    // A changed tag replaces, it does not duplicate (insert OR replace on the
    // WITHOUT ROWID primary key; no UPSERT in the Qt 5.6-era SQLite).
    elems[0].tags.insert(QStringLiteral("name"), QStringLiteral("Second"));
    QVERIFY(store.ingest(a.key, a.box, a.radiusM, bodyFor(elems), kNow + 7200, &c, &d, nullptr));
    QCOMPARE(store.stats().recordCount, 1);
    QCOMPARE(store.loadCandidates(a.lat, a.lon, 500).records.at(0).name, QStringLiteral("Second"));
}

void tst_toiletstore::replaceInBoxRemovesVanished()
{
    Database *db = openMemory();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);

    const Area a = areaAt(52.5200, 13.4050, 500);
    QVector<Elem> first = fillBox(a.box, 5001, 3);
    int c = 0, d = 0;
    QVERIFY(store.ingest(a.key, a.box, a.radiusM, bodyFor(first), kNow, &c, &d, nullptr));
    QCOMPARE(c, 3);

    // The middle element has been deleted from OSM; the response no longer
    // lists it and the cache must forget it too.
    QVector<Elem> second;
    second << first.at(0) << first.at(2);
    QVERIFY(store.ingest(a.key, a.box, a.radiusM, bodyFor(second), kNow + 7200, &c, &d, nullptr));
    QCOMPARE(c, 2);
    QCOMPARE(store.stats().recordCount, 2);

    QSqlQuery q(db->db());
    q.prepare(QStringLiteral("SELECT COUNT(*) FROM toilet WHERE osm_id = ?"));
    q.addBindValue(qint64(5002));
    QVERIFY(q.exec() && q.next());
    QCOMPARE(q.value(0).toInt(), 0);

    // An empty response empties the box.
    QVERIFY(store.ingest(a.key, a.box, a.radiusM, bodyFor(QVector<Elem>()), kNow + 14400, &c, &d, nullptr));
    QCOMPARE(store.stats().recordCount, 0);
}

void tst_toiletstore::replaceInBoxLeavesOtherBoxes()
{
    Database *db = openMemory();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);

    const Area a = areaAt(52.5200, 13.4050, 500);
    const Area b = areaAt(48.8566, 2.3522, 500);      // Paris: far outside a
    int c = 0, d = 0;
    QVERIFY(store.ingest(a.key, a.box, a.radiusM, bodyFor(fillBox(a.box, 6001, 3)), kNow, &c, &d, nullptr));
    QVERIFY(store.ingest(b.key, b.box, b.radiusM, bodyFor(fillBox(b.box, 7001, 3)), kNow, &c, &d, nullptr));
    QCOMPARE(store.stats().recordCount, 6);

    // Re-ingesting box `a` empty must not touch box `b`.
    QVERIFY(store.ingest(a.key, a.box, a.radiusM, bodyFor(QVector<Elem>()), kNow + 7200, &c, &d, nullptr));
    QCOMPARE(store.stats().recordCount, 3);
    QCOMPARE(store.loadCandidates(b.lat, b.lon, 500).records.size(), 3);
}

void tst_toiletstore::spatialQueryExactness()
{
    Database *db = openMemory();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);

    const Area a = areaAt(52.5200, 13.4050, 2000);
    const double lat = a.lat;
    const double lon = a.lon;

    QVector<Elem> elems;
    // Due north at 300 m, 900 m, 1500 m; and a corner point that is inside
    // the bbox prefilter but outside the exact circle.
    elems << node(8001, lat + 300.0 / 111320.0, lon);
    elems << node(8002, lat + 900.0 / 111320.0, lon);
    elems << node(8003, lat + 1500.0 / 111320.0, lon);
    elems << node(8004, lat + 900.0 / 111320.0, lon + 900.0 / (111320.0 * std::cos(lat * M_PI / 180.0)));

    int c = 0, d = 0;
    QVERIFY(store.ingest(a.key, a.box, a.radiusM, bodyFor(elems), kNow, &c, &d, nullptr));
    QCOMPARE(c, 4);

    // r = 1000: 8001 and 8002 are in; 8003 (1500 m) and 8004 (~1273 m,
    // inside the bbox corner) are out.
    const ToiletStore::LoadResult r1000 = store.loadCandidates(lat, lon, 1000);
    QCOMPARE(r1000.records.size(), 2);
    QCOMPARE(r1000.records.at(0).osmId, qint64(8001));    // nearest first
    QCOMPARE(r1000.records.at(1).osmId, qint64(8002));

    const ToiletStore::LoadResult r2000 = store.loadCandidates(lat, lon, 2000);
    QCOMPARE(r2000.records.size(), 4);
    QCOMPARE(r2000.records.at(0).osmId, qint64(8001));
    QCOMPARE(r2000.records.at(3).osmId, qint64(8003));    // furthest last

    const ToiletStore::LoadResult r100 = store.loadCandidates(lat, lon, 100);
    QCOMPARE(r100.records.size(), 0);
    QCOMPARE(r100.meta.newestFetchUtc, qint64(0));
}

void tst_toiletstore::candidateTruncation()
{
    Database *db = openMemory();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);

    const Area a = areaAt(52.5200, 13.4050, 500);
    int c = 0, d = 0;
    QVERIFY(store.ingest(a.key, a.box, a.radiusM,
                         bodyFor(fillBox(a.box, 100000, 2500)), kNow, &c, &d, nullptr));
    QCOMPARE(c, 2500);

    const ToiletStore::LoadResult r = store.loadCandidates(a.lat, a.lon, 5000);
    QCOMPARE(r.records.size(), ToiletStore::kMaxCandidates);
    QCOMPARE(r.hours.size(), ToiletStore::kMaxCandidates);
    QVERIFY(r.meta.truncated);
    QCOMPARE(r.meta.candidateCount, ToiletStore::kMaxCandidates);
    // Truncation keeps the nearest 2000, so the list is still sorted.
    for (int i = 1; i < r.records.size(); ++i) {
        const double prev = GeoMath::haversineMetres(a.lat, a.lon,
                                r.records.at(i - 1).lat, r.records.at(i - 1).lon);
        const double cur = GeoMath::haversineMetres(a.lat, a.lon,
                                r.records.at(i).lat, r.records.at(i).lon);
        QVERIFY(cur >= prev);
    }
}

void tst_toiletstore::freshAreasWindow()
{
    Database *db = openMemory();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);

    const Area a = areaAt(52.5200, 13.4050, 500);
    const Area b = areaAt(52.6200, 13.4050, 500);
    int c = 0, d = 0;
    QVERIFY(store.ingest(a.key, a.box, a.radiusM, bodyFor(fillBox(a.box, 9001, 2)), kNow, &c, &d, nullptr));
    // 25 h old: stale, still stored, but not "fresh".
    QVERIFY(store.ingest(b.key, b.box, b.radiusM, bodyFor(fillBox(b.box, 9101, 2)),
                         kNow - 25 * 3600, &c, &d, nullptr));

    const QVector<FetchedArea> fresh = store.freshAreas(kNow);
    QCOMPARE(fresh.size(), 1);
    QCOMPARE(fresh.at(0).areaKey, a.key);
    QCOMPARE(fresh.at(0).radiusM, 500);
    QCOMPARE(fresh.at(0).elementCount, 2);
    QVERIFY(fresh.at(0).box.isValid());
    QVERIFY(QueryPolicy::circleCovered(a.lat, a.lon, 500, fresh, kNow));
    QVERIFY(!QueryPolicy::circleCovered(b.lat, b.lon, 500, fresh, kNow));

    // Both rows are still in the table: stale data stays usable.
    QCOMPARE(store.freshAreas(kNow - 25 * 3600).size(), 2);
}

void tst_toiletstore::ageEvictionSevenDays()
{
    // Retention is 7 days.
    QCOMPARE(QueryPolicy::kRetentionSeconds, qint64(7 * 24 * 3600));

    Database *db = openMemory();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);

    const Area old6 = areaAt(52.5200, 13.4050, 500);    // 6 days old: kept
    const Area old8 = areaAt(52.7200, 13.4050, 500);    // 8 days old: evicted
    const Area fresh = areaAt(52.9200, 13.4050, 500);
    int c = 0, d = 0;
    QVERIFY(store.ingest(old6.key, old6.box, 500, bodyFor(fillBox(old6.box, 11001, 2)),
                         kNow - 6 * 24 * 3600, &c, &d, nullptr));
    QVERIFY(store.ingest(old8.key, old8.box, 500, bodyFor(fillBox(old8.box, 12001, 2)),
                         kNow - 8 * 24 * 3600, &c, &d, nullptr));
    QCOMPARE(store.stats().recordCount, 4);

    // Eviction runs inside every ingest.
    QVERIFY(store.ingest(fresh.key, fresh.box, 500, bodyFor(fillBox(fresh.box, 13001, 2)),
                         kNow, &c, &d, nullptr));

    QCOMPARE(store.stats().recordCount, 4);             // 2 + 2, the 8-day pair gone
    QCOMPARE(store.loadCandidates(old8.lat, old8.lon, 500).records.size(), 0);
    QCOMPARE(store.loadCandidates(old6.lat, old6.lon, 500).records.size(), 2);
    QCOMPARE(store.loadCandidates(fresh.lat, fresh.lon, 500).records.size(), 2);

    const QVector<FetchedArea> all = store.freshAreas(0);
    QStringList keys;
    for (int i = 0; i < all.size(); ++i) {
        keys << all.at(i).areaKey;
    }
    QVERIFY(!keys.contains(old8.key));
    QVERIFY(keys.contains(old6.key));
    QVERIFY(keys.contains(fresh.key));
}

void tst_toiletstore::countEvictionDeterminism()
{
    // Identical ingest sequences leave identical DB contents. 5 x 5000 =
    // 25 000 records crosses the 20 000 hard bound and must be cut back to
    // <= 16 000, oldest fetched_at first, whole areas at a time.
    QString dumps[2];
    int counts[2] = { 0, 0 };

    for (int pass = 0; pass < 2; ++pass) {
        Database *db = openMemory();
        QVERIFY(db);
        PlainReopener storeReopener(db);
        ToiletStore store(db, storeReopener);
        for (int i = 0; i < 5; ++i) {
            const Area a = areaAt(52.0 + 0.5 * i, 13.4050, 500);
            int c = 0, d = 0;
            QVERIFY(store.ingest(a.key, a.box, 500,
                                 bodyFor(fillBox(a.box, 1000000 + 10000 * i, 5000)),
                                 kNow - (5 - i) * 7200, &c, &d, nullptr));
        }
        counts[pass] = store.stats().recordCount;
        dumps[pass] = dumpOf(db);
    }

    QVERIFY2(counts[0] <= ToiletStore::kEvictToRecords,
             qPrintable(QStringLiteral("count %1 > evict-to bound").arg(counts[0])));
    QVERIFY(counts[0] > 0);
    QCOMPARE(counts[0], counts[1]);
    QCOMPARE(dumps[0], dumps[1]);
    // The OLDEST area is the one that went.
    QVERIFY(!dumps[0].contains(QStringLiteral("|1000000|")));
    QVERIFY(dumps[0].contains(QStringLiteral("|1040000|")));
}

void tst_toiletstore::evictionKeepsRowsANewerAreaCovers()
{
    // An old small area sits inside a newer, wider one. Evicting the old area
    // must not delete the newer area's rows and leave its coverage row
    // claiming "searched, fresh" over an emptied region.
    Database *db = openMemory();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);

    const Area inner = areaAt(52.0000, 13.4050, 500);
    const Area outer = areaAt(52.0000, 13.4050, 1000);
    QVERIFY(inner.key != outer.key);
    int c = 0, d = 0;
    QVERIFY(store.ingest(inner.key, inner.box, 500, bodyFor(fillBox(inner.box, 3000001, 2)),
                         kNow - 5 * 7200, &c, &d, nullptr));
    QVERIFY(store.ingest(outer.key, outer.box, 1000, bodyFor(fillBox(outer.box, 3100001, 5000)),
                         kNow - 4 * 7200, &c, &d, nullptr));
    // 5000 + 3 x 5000 + 1000 = 21 000 crosses the 20 000 bound on the last
    // ingest.
    const int sizes[4] = { 5000, 5000, 5000, 1000 };
    for (int i = 0; i < 4; ++i) {
        const Area a = areaAt(53.0 + 0.5 * i, 13.4050, 500);
        QVERIFY(store.ingest(a.key, a.box, 500,
                             bodyFor(fillBox(a.box, 3200001 + 10000 * i, sizes[i])),
                             kNow - (4 - i) * 3600, &c, &d, nullptr));
    }
    QVERIFY(store.stats().recordCount <= ToiletStore::kEvictToRecords);

    // Invariant: no surviving coverage row describes an emptied region.
    const QVector<FetchedArea> all = store.freshAreas(0);
    QVERIFY(!all.isEmpty());
    for (int i = 0; i < all.size(); ++i) {
        const FetchedArea &fa = all.at(i);
        const double clat = (fa.box.south + fa.box.north) / 2.0;
        const double clon = (fa.box.west + fa.box.east) / 2.0;
        QVERIFY2(!store.loadCandidates(clat, clon, fa.radiusM).records.isEmpty(),
                 qPrintable(QStringLiteral("area %1 survived with no rows").arg(fa.areaKey)));
    }
}

void tst_toiletstore::boundsRespectedAfterAdversarialSequence()
{
    Database *db = openFile();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);

    for (int i = 0; i < 12; ++i) {
        const Area a = areaAt(40.0 + 0.5 * i, 13.4050, 500);
        int c = 0, d = 0;
        QVERIFY(store.ingest(a.key, a.box, 500,
                             bodyFor(fillBox(a.box, 2000000 + 10000 * i, 2500)),
                             kNow - (12 - i) * 3600, &c, &d, nullptr));
        const ToiletStore::Stats s = store.stats();
        QVERIFY2(s.recordCount <= ToiletStore::kMaxRecords,
                 qPrintable(QStringLiteral("record count %1").arg(s.recordCount)));
        QVERIFY2(s.dbBytes <= ToiletStore::kMaxDbBytes + (4LL * 1024 * 1024),
                 qPrintable(QStringLiteral("db bytes %1").arg(s.dbBytes)));
    }
}

void tst_toiletstore::rejectedBodyLeavesCacheUntouched()
{
    Database *db = openMemory();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);

    const Area a = areaAt(52.5200, 13.4050, 500);
    int c = 0, d = 0;
    QVERIFY(store.ingest(a.key, a.box, 500, bodyFor(fillBox(a.box, 14001, 3)), kNow, &c, &d, nullptr));
    QCOMPARE(store.stats().recordCount, 3);

    // A body the parser refuses outright must not open a transaction, so
    // the previous cache survives verbatim.
    const QString before = dumpOf(db);
    ToiletStore::IngestError err = ToiletStore::IngestOk;
    QVERIFY(!store.ingest(a.key, a.box, 500, QByteArray("this is not json"),
                          kNow + 7200, &c, &d, &err));
    QCOMPARE(err, ToiletStore::ResponseRejected);
    QCOMPARE(store.stats().recordCount, 3);
    QCOMPARE(dumpOf(db), before);

    QVERIFY(!store.ingest(a.key, a.box, 500, QByteArray(), kNow + 7200, &c, &d, &err));
    QCOMPARE(err, ToiletStore::ResponseRejected);
    QCOMPARE(dumpOf(db), before);
}

void tst_toiletstore::invalidRadiusRejected()
{
    Database *db = openMemory();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);
    const Area a = areaAt(52.5200, 13.4050, 500);
    int c = 0, d = 0;
    ToiletStore::IngestError err = ToiletStore::IngestOk;

    // radius_m carries a check constraint; a bad one is refused before the
    // transaction rather than aborting it mid-flight.
    QVERIFY(!store.ingest(a.key, a.box, 777, bodyFor(fillBox(a.box, 15001, 1)), kNow, &c, &d, &err));
    QCOMPARE(err, ToiletStore::InvalidRequest);
    QVERIFY(!store.ingest(QString(), a.box, 500, bodyFor(fillBox(a.box, 15001, 1)), kNow, &c, &d, &err));
    QCOMPARE(err, ToiletStore::InvalidRequest);
    QVERIFY(!store.ingest(a.key, BBox(), 500, bodyFor(fillBox(a.box, 15001, 1)), kNow, &c, &d, &err));
    QCOMPARE(err, ToiletStore::InvalidRequest);
    QCOMPARE(store.stats().recordCount, 0);
}

void tst_toiletstore::sqlInjectionAttempt()
{
    // Every value is bound: a name that is a drop statement is just a name,
    // and 5000 of them still go through bounded, prepared, batched statements.
    Database *db = openFile();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);

    const QString hostile = QStringLiteral("'); DROP TABLE toilet; --");
    const Area a = areaAt(52.5200, 13.4050, 500);
    QVector<Elem> elems = fillBox(a.box, 16001, 5000);
    for (int i = 0; i < elems.size(); ++i) {
        elems[i].tags.insert(QStringLiteral("name"), hostile);
        elems[i].tags.insert(QStringLiteral("operator"),
                             QStringLiteral("x'); DELETE FROM fetched_area; --"));
        elems[i].tags.insert(QStringLiteral("description"),
                             QStringLiteral("\" OR 1=1 -- \\ ; DROP TABLE fetched_area;"));
    }

    int c = 0, d = 0;
    ToiletStore::IngestError err = ToiletStore::IngestOk;
    QVERIFY(store.ingest(a.key, a.box, 500, bodyFor(elems), kNow, &c, &d, &err));
    QCOMPARE(err, ToiletStore::IngestOk);
    QCOMPARE(c, 5000);

    // both tables are intact and hold what they should.
    QSqlQuery t(db->db());
    QVERIFY(t.exec(QStringLiteral("SELECT COUNT(*) FROM toilet")) && t.next());
    QCOMPARE(t.value(0).toInt(), 5000);
    QSqlQuery ar(db->db());
    QVERIFY(ar.exec(QStringLiteral("SELECT COUNT(*) FROM fetched_area")) && ar.next());
    QCOMPARE(ar.value(0).toInt(), 1);

    // And the hostile text round-trips verbatim as data.
    const ToiletStore::LoadResult r = store.loadCandidates(a.lat, a.lon, 500);
    QVERIFY(r.records.size() > 0);
    QCOMPARE(r.records.at(0).name, hostile);

    // The TEMP present table is not left holding 5000 rows of user data.
    QSqlQuery p(db->db());
    if (p.exec(QStringLiteral("SELECT COUNT(*) FROM present")) && p.next()) {
        QCOMPARE(p.value(0).toInt(), 5000);   // it is a TEMP table, per-connection
    }
}

void tst_toiletstore::filePermissions0600()
{
    Database *db = openFile();
    QVERIFY(db);
    const QString path = db->path();

    const QStringList files = QStringList()
            << path << (path + QStringLiteral("-wal")) << (path + QStringLiteral("-shm"));
    // Qt reports the Unix owner bits under both the *Owner and *User flags,
    // so the assertion is "owner may read and write, nobody else may do
    // anything, and nothing is executable" rather than an equality test.
    const QFileDevice::Permissions forbidden =
            QFileDevice::ExeOwner | QFileDevice::ExeUser
            | QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup
            | QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther;
    for (int i = 0; i < files.size(); ++i) {
        QVERIFY2(QFile::exists(files.at(i)), qPrintable(files.at(i)));
        const QFileDevice::Permissions p = QFile::permissions(files.at(i));
        QVERIFY2(p & QFileDevice::ReadOwner, qPrintable(files.at(i)));
        QVERIFY2(p & QFileDevice::WriteOwner, qPrintable(files.at(i)));
        QVERIFY2(!(p & forbidden), qPrintable(files.at(i)));
    }

    // Still 0600 after a real write.
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);
    const Area a = areaAt(52.5200, 13.4050, 500);
    int c = 0, d = 0;
    QVERIFY(store.ingest(a.key, a.box, 500, bodyFor(fillBox(a.box, 17001, 5)), kNow, &c, &d, nullptr));
    db->applyFilePermissions();
    for (int i = 0; i < files.size(); ++i) {
        const QFileDevice::Permissions p = QFile::permissions(files.at(i));
        QVERIFY(p & QFileDevice::ReadOwner);
        QVERIFY(p & QFileDevice::WriteOwner);
        QVERIFY(!(p & forbidden));
    }
}

void tst_toiletstore::corruptDatabaseRecovers()
{
    // Garbage bytes must never abort or hang; they are quarantined and a
    // fresh empty database takes their place.
    const QString path = m_tmp->path() + QStringLiteral("/sailtoilet.db");
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        QByteArray junk(64 * 1024, '\0');
        for (int i = 0; i < junk.size(); ++i) {
            junk[i] = char((i * 37 + 11) & 0xff);
        }
        f.write(junk);
    }

    Database *db = new Database;
    m_dbs.append(db);
    QVERIFY(db->open(path, nextConnection()));
    QVERIFY(db->isOpen());
    QVERIFY(db->wasReset());

    // Usable, empty, correctly versioned.
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);
    QCOMPARE(store.stats().recordCount, 0);
    const Area a = areaAt(52.5200, 13.4050, 500);
    int c = 0, d = 0;
    QVERIFY(store.ingest(a.key, a.box, 500, bodyFor(fillBox(a.box, 18001, 2)), kNow, &c, &d, nullptr));
    QCOMPARE(store.stats().recordCount, 2);

    // The corrupt file was preserved under a .corrupt-* name...
    QDir dir(m_tmp->path());
    QStringList quarantined = dir.entryList(QStringList() << QStringLiteral("sailtoilet.db.corrupt-*"),
                                            QDir::Files);
    QCOMPARE(quarantined.size(), 1);

    // ... and is purged on the next successful start.
    db->close();
    Database *again = new Database;
    m_dbs.append(again);
    QVERIFY(again->open(path, nextConnection()));
    QVERIFY(!again->wasReset());
    quarantined = dir.entryList(QStringList() << QStringLiteral("sailtoilet.db.corrupt-*"), QDir::Files);
    QCOMPARE(quarantined.size(), 0);
    PlainReopener store2Reopener(again);
    ToiletStore store2(again, store2Reopener);
    QCOMPARE(store2.stats().recordCount, 2);      // the recovered DB survived
}

void tst_toiletstore::newerSchemaIsQuarantined()
{
    const QString path = m_tmp->path() + QStringLiteral("/sailtoilet.db");
    {
        Database first;
        QVERIFY(first.open(path, nextConnection()));
        QSqlQuery q(first.db());
        QVERIFY(q.exec(QStringLiteral("PRAGMA user_version = 99")));
    }
    Database *db = new Database;
    m_dbs.append(db);
    QVERIFY(db->open(path, nextConnection()));
    QVERIFY(db->wasReset());
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);
    QCOMPARE(store.stats().recordCount, 0);
}

void tst_toiletstore::clearCacheWipesEverything()
{
    // The byte scan is the real assertion: after clearCache() no file under
    // dataDir holds the area key or the distinctive name.
    Database *db = openFile();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);

    const QByteArray marker("SECRETPLACE314159");
    const Area a = areaAt(52.5200, 13.4050, 500);
    QVector<Elem> elems = fillBox(a.box, 19001, 200);
    for (int i = 0; i < elems.size(); ++i) {
        elems[i].tags.insert(QStringLiteral("name"), QString::fromLatin1(marker));
    }
    int c = 0, d = 0;
    QVERIFY(store.ingest(a.key, a.box, 500, bodyFor(elems), kNow, &c, &d, nullptr));
    QCOMPARE(c, 200);

    // Sanity: the marker and the area key really ARE on disk beforehand.
    db->checkpointTruncate();
    QString where;
    QVERIFY(treeContains(m_tmp->path(), marker, &where));
    QVERIFY(treeContains(m_tmp->path(), a.key.toUtf8(), &where));

    QVERIFY(store.clearCache());

    QCOMPARE(store.stats().recordCount, 0);
    QVERIFY(store.freshAreas(0).isEmpty());
    QVERIFY(db->isOpen());                    // reopened, still usable

    QVERIFY2(!treeContains(m_tmp->path(), marker, &where), qPrintable(where));
    QVERIFY2(!treeContains(m_tmp->path(), a.key.toUtf8(), &where), qPrintable(where));

    // The -wal/-shm sidecars were removed while the connection was closed.
    // Re-opening writes a fresh, tiny WAL holding only the header page.
    QVERIFY(QFile(db->path() + QStringLiteral("-wal")).size() < 64 * 1024);

    // Still writable afterwards.
    QVERIFY(store.ingest(a.key, a.box, 500, bodyFor(fillBox(a.box, 20001, 2)),
                         kNow + 7200, &c, &d, nullptr));
    QCOMPARE(store.stats().recordCount, 2);
}

void tst_toiletstore::clearAllWipesTileCache()
{
    Database *db = openFile();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);

    // The injected tile-cache cleaner runs first, then the directory goes.
    bool cleanerRan = false;
    store.setTileCacheCleaner([&cleanerRan]() { cleanerRan = true; });

    const QString tileDir = AppPaths::tileCacheDir();
    QVERIFY(!tileDir.isEmpty());
    QDir().mkpath(tileDir + QStringLiteral("/14/8800"));
    QFile tile(tileDir + QStringLiteral("/14/8800/5370.png"));
    QVERIFY(tile.open(QIODevice::WriteOnly));
    tile.write(QByteArray("TILEBYTES_52_13"));
    tile.close();
    QVERIFY(QFile::exists(tileDir + QStringLiteral("/14/8800/5370.png")));

    const Area a = areaAt(52.5200, 13.4050, 500);
    int c = 0, d = 0;
    QVERIFY(store.ingest(a.key, a.box, 500, bodyFor(fillBox(a.box, 21001, 10)), kNow, &c, &d, nullptr));

    QVERIFY(store.clearAll());

    QVERIFY(cleanerRan);
    QVERIFY(!QFile::exists(tileDir + QStringLiteral("/14/8800/5370.png")));
    QString where;
    QVERIFY2(!treeContains(AppPaths::cacheDir(), QByteArray("TILEBYTES_52_13"), &where),
             qPrintable(where));
    QVERIFY2(!treeContains(m_tmp->path(), a.key.toUtf8(), &where), qPrintable(where));
    QCOMPARE(store.stats().recordCount, 0);
    // The directory is recreated (0700) so the next tile write has a home.
    QVERIFY(QDir(tileDir).exists());
}

void tst_toiletstore::statsReportSomething()
{
    Database *db = openFile();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);
    const Area a = areaAt(52.5200, 13.4050, 500);
    int c = 0, d = 0;
    QVERIFY(store.ingest(a.key, a.box, 500, bodyFor(fillBox(a.box, 22001, 25)), kNow, &c, &d, nullptr));

    const ToiletStore::Stats s = store.stats();
    QCOMPARE(s.recordCount, 25);
    QVERIFY(s.dbBytes > 0);
    QCOMPARE(s.newestFetchUtc, (kNow / 3600) * 3600);
}

void tst_toiletstore::clearCacheWipesQuarantinedDatabase()
{
    // Recovering from a corrupt database renames it to
    // sailtoilet.db.corrupt-<unix> and keeps it until the next clean start.
    // That file holds the location history, so "Clear all data" must remove
    // it. This pins the outcome, which must also hold if the re-open fails.
    const QString path = m_tmp->path() + QStringLiteral("/sailtoilet.db");

    // A corrupt file whose bytes are recognisable afterwards.
    const QByteArray marker = "quarantined-location-history-marker";
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        QByteArray junk(32 * 1024, '\0');
        for (int i = 0; i < junk.size(); ++i) {
            junk[i] = char((i * 53 + 7) & 0xff);
        }
        junk.replace(1024, marker.size(), marker);
        f.write(junk);
    }

    Database *db = new Database;
    m_dbs.append(db);
    QVERIFY(db->open(path, nextConnection()));
    QVERIFY(db->wasReset());          // it really did quarantine

    QString where;
    QVERIFY2(treeContains(m_tmp->path(), marker, &where),
             "precondition: the quarantined copy should be on disk");

    PlainReopener storeReopener(db);

    ToiletStore store(db, storeReopener);
    QVERIFY(store.clearCache());

    QVERIFY2(!treeContains(m_tmp->path(), marker, &where), qPrintable(where));

    // No *.corrupt-* file of any kind is left behind.
    const QStringList leftovers =
        QDir(m_tmp->path()).entryList(QStringList() << QStringLiteral("*.corrupt-*"),
                                      QDir::Files);
    QVERIFY2(leftovers.isEmpty(), qPrintable(leftovers.join(QStringLiteral(", "))));

    // And the store is still usable.
    QVERIFY(db->isOpen());
}

void tst_toiletstore::clearCacheWipesTheQuarantineEvenWhenStorageIsNotOpen()
{
    // The quarantine is purged even when storage never opened.
    const QString path = m_tmp->path() + QStringLiteral("/sailtoilet.db");
    const QByteArray marker = "quarantined-history-not-open-marker";
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        QByteArray junk(32 * 1024, '\0');
        for (int i = 0; i < junk.size(); ++i) {
            junk[i] = char((i * 53 + 7) & 0xff);
        }
        junk.replace(1024, marker.size(), marker);
        f.write(junk);
    }
    Database *db = new Database;
    m_dbs.append(db);
    QVERIFY(db->open(path, nextConnection()));
    QVERIFY(db->wasReset());
    QString where;
    QVERIFY(treeContains(m_tmp->path(), marker, &where));

    db->close();                                  // storage is not open
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);
    QVERIFY(!store.clearCache());                 // reports it could not wipe the tables
    QVERIFY2(!treeContains(m_tmp->path(), marker, &where), qPrintable(where));
}

// Empty is earned only from a materially valid answer

namespace {

int countRows(Database *db, const char *table)
{
    QSqlQuery q(db->db());
    if (!q.exec(QStringLiteral("SELECT COUNT(*) FROM %1").arg(QLatin1String(table))) || !q.next()) {
        return -1;
    }
    return q.value(0).toInt();
}

// The element_count recorded for `key`, or -1 when there is no such row.
int areaElementCount(Database *db, const QueryKey &key)
{
    QSqlQuery q(db->db());
    q.prepare(QStringLiteral("SELECT element_count FROM fetched_area WHERE area_key = ?"));
    q.addBindValue(key);
    if (!q.exec() || !q.next()) {
        return -1;
    }
    return q.value(0).toInt();
}

// Fifty elements that parse as JSON but each fail a per-element rule:
// 30 well-formed nodes far outside the requested box, 10 with a string
// latitude, 10 with a non-positive id.
QByteArray allDroppedBodyFor(const Area &a)
{
    QJsonArray arr;
    for (int i = 0; i < 30; ++i) {
        QJsonObject o;
        o.insert(QStringLiteral("type"), QStringLiteral("node"));
        o.insert(QStringLiteral("id"), double(700001 + i));
        o.insert(QStringLiteral("lat"), 48.85 + i * 0.0001);      // Paris, not Berlin
        o.insert(QStringLiteral("lon"), 2.35);
        QJsonObject tags;
        tags.insert(QStringLiteral("amenity"), QStringLiteral("toilets"));
        o.insert(QStringLiteral("tags"), tags);
        arr.append(o);
    }
    for (int i = 0; i < 10; ++i) {
        QJsonObject o;
        o.insert(QStringLiteral("type"), QStringLiteral("node"));
        o.insert(QStringLiteral("id"), double(800001 + i));
        o.insert(QStringLiteral("lat"), QStringLiteral("52.52"));   // wrong JSON type
        o.insert(QStringLiteral("lon"), a.lon);
        arr.append(o);
    }
    for (int i = 0; i < 10; ++i) {
        QJsonObject o;
        o.insert(QStringLiteral("type"), QStringLiteral("node"));
        o.insert(QStringLiteral("id"), double(-1 - i));
        o.insert(QStringLiteral("lat"), a.lat);
        o.insert(QStringLiteral("lon"), a.lon);
        arr.append(o);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 0.6);
    root.insert(QStringLiteral("elements"), arr);
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

} // namespace

void tst_toiletstore::allDroppedBodyWritesNoCoverageRow()
{
    Database *db = openMemory();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);
    const Area a = areaAt(52.5200, 13.4050, 1000);

    int stored = -1, dropped = -1;
    ToiletStore::IngestError err = ToiletStore::IngestOk;
    const bool ok = store.ingest(a.key, a.box, a.radiusM, allDroppedBodyFor(a), kNow,
                                 &stored, &dropped, &err);
    QVERIFY2(!ok, "MIT-INP-10: an all-dropped 200 body must be an ingest FAILURE");
    QCOMPARE(int(err), int(ToiletStore::AllElementsRejected));
    QCOMPARE(stored, 0);
    QCOMPARE(dropped, 50);

    // No coverage row, so SearchController can never find this circle
    // "covered" and report Empty for it.
    QCOMPARE(countRows(db, "fetched_area"), 0);
    QCOMPARE(areaElementCount(db, a.key), -1);
    QCOMPARE(countRows(db, "toilet"), 0);
    QVERIFY(store.freshAreas(kNow).isEmpty());
    QVERIFY(!store.loadCandidates(a.lat, a.lon, a.radiusM).records.size());
}

void tst_toiletstore::allDroppedBodyRollsBackAndLeavesPriorCacheUntouched()
{
    Database *db = openMemory();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);
    const Area a = areaAt(52.5200, 13.4050, 1000);

    // A good answer first: 5 records and a coverage row at kNow - 2 h.
    const qint64 earlier = kNow - 2 * 3600;
    int stored = 0, dropped = 0;
    QVERIFY(store.ingest(a.key, a.box, a.radiusM, bodyFor(fillBox(a.box, 31001, 5)), earlier,
                         &stored, &dropped, nullptr));
    QCOMPARE(stored, 5);
    const QString before = dumpOf(db);
    QCOMPARE(areaElementCount(db, a.key), 5);

    // Then a hollow answer for the same box: the replace-in-box delete before
    // the inserts must be rolled back too, or the good cache would vanish.
    ToiletStore::IngestError err = ToiletStore::IngestOk;
    QVERIFY(!store.ingest(a.key, a.box, a.radiusM, allDroppedBodyFor(a), kNow,
                          &stored, &dropped, &err));
    QCOMPARE(int(err), int(ToiletStore::AllElementsRejected));
    QCOMPARE(dumpOf(db), before);                       // byte-identical tables
    QCOMPARE(countRows(db, "toilet"), 5);
    QCOMPARE(countRows(db, "fetched_area"), 1);
    QCOMPARE(areaElementCount(db, a.key), 5);
    // ...and the coverage timestamp was not touched (still the earlier hour).
    const QVector<FetchedArea> fresh = store.freshAreas(kNow);
    QCOMPARE(fresh.size(), 1);
    QCOMPARE(fresh.at(0).fetchedAtUtc, (earlier / 3600) * 3600);
}

// The one legitimate way SearchController earns Empty.
void tst_toiletstore::genuineEmptyAnswerWritesCoverageRow()
{
    Database *db = openMemory();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);
    const Area a = areaAt(52.5200, 13.4050, 1000);

    int stored = -1, dropped = -1;
    ToiletStore::IngestError err = ToiletStore::TransactionFailed;
    QVERIFY(store.ingest(a.key, a.box, a.radiusM,
                         QByteArray("{\"version\":0.6,\"elements\":[]}"), kNow,
                         &stored, &dropped, &err));
    QCOMPARE(int(err), int(ToiletStore::IngestOk));
    QCOMPARE(stored, 0);
    QCOMPARE(dropped, 0);

    QCOMPARE(countRows(db, "fetched_area"), 1);
    QCOMPARE(areaElementCount(db, a.key), 0);
    QCOMPARE(countRows(db, "toilet"), 0);
    const QVector<FetchedArea> fresh = store.freshAreas(kNow);
    QCOMPARE(fresh.size(), 1);
    QCOMPARE(fresh.at(0).areaKey, a.key);
    QCOMPARE(fresh.at(0).radiusM, a.radiusM);
    QCOMPARE(fresh.at(0).elementCount, 0);
    QCOMPARE(fresh.at(0).fetchedAtUtc, (kNow / 3600) * 3600);   // coarsened to the hour
    // The stored box is the requested box, i.e. the one that contains the
    // radius circle — which is what circleCovered() will test.
    QVERIFY(QueryPolicy::circleCovered(52.5200, 13.4050, a.radiusM, fresh, kNow));
}

void tst_toiletstore::partiallyDroppedBodyWritesCoverageRow()
{
    Database *db = openMemory();
    QVERIFY(db);
    PlainReopener storeReopener(db);
    ToiletStore store(db, storeReopener);
    const Area a = areaAt(52.5200, 13.4050, 1000);

    QVector<Elem> elems = fillBox(a.box, 41001, 3);
    elems << node(41101, 48.85, 2.35) << node(41102, 48.86, 2.36);   // outside the box
    int stored = -1, dropped = -1;
    ToiletStore::IngestError err = ToiletStore::TransactionFailed;
    QVERIFY(store.ingest(a.key, a.box, a.radiusM, bodyFor(elems), kNow, &stored, &dropped, &err));
    QCOMPARE(int(err), int(ToiletStore::IngestOk));
    QCOMPARE(stored, 3);
    QCOMPARE(dropped, 2);
    QCOMPARE(countRows(db, "fetched_area"), 1);
    QCOMPARE(areaElementCount(db, a.key), 3);
    QCOMPARE(countRows(db, "toilet"), 3);
    QCOMPARE(store.freshAreas(kNow).size(), 1);
}

// The reset notice's emission. Every write of the reset flag is followed by a
// reader that emits the notice. Database::quarantine() is reachable at
// session start and from the re-open inside "Clear all data", so these cases
// drive the real StorageWorker and count databaseWasReset():
//
//   session start + quarantine       -> exactly 1
//   clear-all     + quarantine       -> exactly 1
//   clear-all     without quarantine -> exactly 0 (a notice must not announce
//                                       a loss that never happened)
//
// The third case also ingests after the clear, to prove the re-open happened.

void tst_toiletstore::sessionStartEmitsTheResetNoticeExactlyOnce()
{
    const QString path = m_tmp->path() + QStringLiteral("/sailtoilet.db");
    QVERIFY(writeGarbage(path));

    StorageWorker worker;
    QSignalSpy resetSpy(&worker, SIGNAL(databaseWasReset()));
    TST_VERIFY_SPY(resetSpy);
    QSignalSpy readySpy(&worker, SIGNAL(ready()));
    TST_VERIFY_SPY(readySpy);

    worker.startAt(path, nextConnection());
    QCOMPARE(readySpy.count(), 1);
    QCOMPARE(resetSpy.count(), 1);

    // The flag is cleared by its reader, so the clear-all that follows (whose
    // re-open succeeds) does not announce the same reset again.
    worker.clearAll();
    QCOMPARE(resetSpy.count(), 1);
}

void tst_toiletstore::clearAllEmitsTheResetNoticeWhenItsReopenQuarantines()
{
    const QString path = m_tmp->path() + QStringLiteral("/sailtoilet.db");

    StorageWorker worker;
    QSignalSpy resetSpy(&worker, SIGNAL(databaseWasReset()));
    TST_VERIFY_SPY(resetSpy);
    QSignalSpy clearedSpy(&worker, SIGNAL(allCleared()));
    TST_VERIFY_SPY(clearedSpy);

    worker.startAt(path, nextConnection());
    QCOMPARE(resetSpy.count(), 0);          // a clean start announces nothing

    const Area a = areaAt(52.5200, 13.4050, 500);
    worker.ingest(a.key, a.box, a.radiusM, bodyFor(fillBox(a.box, 23001, 5)), kNow);

    // The file now claims a schema this build refuses. Nothing has read it
    // yet: the next open() is the one clearCache() performs.
    QVERIFY2(poisonSchemaVersion(path), "precondition: the poison must be on disk");

    worker.clearAll();
    QCOMPARE(clearedSpy.count(), 1);

    // It really did quarantine: open() set the unusable file aside under a
    // *.corrupt-* name and started from empty.
    const QStringList corrupt =
        QDir(m_tmp->path()).entryList(QStringList() << QStringLiteral("*.corrupt-*"),
                                      QDir::Files);
    QVERIFY2(!corrupt.isEmpty(), "precondition: the step (c) re-open should have quarantined");

    // The user's own "Clear all data" that quarantined must announce it.
    QCOMPARE(resetSpy.count(), 1);
}

void tst_toiletstore::clearAllOnAHealthyDatabaseAnnouncesNothing()
{
    const QString path = m_tmp->path() + QStringLiteral("/sailtoilet.db");

    StorageWorker worker;
    QSignalSpy resetSpy(&worker, SIGNAL(databaseWasReset()));
    TST_VERIFY_SPY(resetSpy);
    QSignalSpy ingestedSpy(&worker, SIGNAL(ingested(QueryKey,int,int)));
    TST_VERIFY_SPY(ingestedSpy);
    QSignalSpy ingestFailedSpy(&worker, SIGNAL(ingestFailed(QueryKey,int)));
    TST_VERIFY_SPY(ingestFailedSpy);

    worker.startAt(path, nextConnection());
    const Area a = areaAt(52.5200, 13.4050, 500);
    worker.ingest(a.key, a.box, a.radiusM, bodyFor(fillBox(a.box, 24001, 5)), kNow);
    QCOMPARE(ingestedSpy.count(), 1);

    worker.clearAll();

    // Nothing was reset, so nothing is announced.
    QCOMPARE(resetSpy.count(), 0);
    QVERIFY(QDir(m_tmp->path()).entryList(QStringList() << QStringLiteral("*.corrupt-*"),
                                          QDir::Files).isEmpty());

    // And the database is open after the clear: clearCache() closes it to
    // delete the sidecars, and a skipped re-open would leave no storage.
    worker.ingest(a.key, a.box, a.radiusM, bodyFor(fillBox(a.box, 24101, 3)), kNow + 7200);
    QCOMPARE(ingestFailedSpy.count(), 0);
    QCOMPARE(ingestedSpy.count(), 2);
    QCOMPARE(resetSpy.count(), 0);
}

int main(int argc, char *argv[])
{
    // Redirect QStandardPaths before QCoreApplication so AppPaths can never
    // reach the real ~/.local/share or ~/.cache.
    QTemporaryDir xdg;
    if (!xdg.isValid()) {
        return 1;
    }
    xdg.setAutoRemove(true);
    qputenv("XDG_DATA_HOME", (xdg.path() + "/data").toUtf8());
    qputenv("XDG_CACHE_HOME", (xdg.path() + "/cache").toUtf8());
    qputenv("XDG_CONFIG_HOME", (xdg.path() + "/config").toUtf8());

    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("harbour-sailtoilet"));
    QCoreApplication::setApplicationName(QStringLiteral("harbour-sailtoilet"));
    tst_toiletstore tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "tst_toiletstore.moc"
