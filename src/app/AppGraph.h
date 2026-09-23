#ifndef SAILTOILET_APPGRAPH_H
#define SAILTOILET_APPGRAPH_H

// AppGraph: builds the whole object graph and registers the QML singletons
// of `harbour.sailtoilet 1.0`. main.cpp is a shell; this class has no
// Silica/sailfishapp dependencies so a headless test binary can link it.
//
// Nothing is exposed as a QML context property: every C++ object QML touches
// is a registered singleton.
//
// Ordering matters:
//   1. metatypes are registered before the worker thread starts (queued
//      connections carry value payloads only);
//   2. the QML network factory is installed before any QML is loaded,
//      otherwise an <img> in a rich-text label could reach the network;
//   3. positioning, network and the clock are gated on the application
//      state from one place.

#include <QObject>
#include <QString>

class QQmlEngine;
class QThread;

class AppSettings;
class UnitFormatter;
class ClockService;
class PositionService;
class NetworkAccess;
class OverpassClient;
class StorageWorker;
class ToiletListModel;
class SearchController;
class CoverController;
class MapController;
class TileGridModel;
class TileLoader;

class AppGraph : public QObject
{
    Q_OBJECT
public:
    // Builds the graph and registers the QML types. Call once, after
    // QGuiApplication exists and before any QML is loaded.
    //
    // `stubs` is for tests: the storage thread is not started and the
    // application-state gate is left closed, so no
    // database, no positioning session and no network request can happen
    // while a test drives the UI.
    static void build(bool stubs = false);

    // Installs the engine-level pieces. Must be called before the engine
    // loads any QML.
    static void installOn(QQmlEngine *engine);

    // Mirrors QGuiApplication::applicationState() into every gate.
    static void setApplicationActive(bool active);

    // aboutToQuit path: abort replies, cancel tiles, checkpoint the WAL,
    // quit + wait the worker (<= 2 s), sync settings.
    static void shutdown();

    static AppGraph *instance();

    // Accessors (used by main.cpp, the test harness and installOn()).
    AppSettings *settings() const { return m_settings; }
    NetworkAccess *network() const { return m_network; }
    TileLoader *tileLoader() const { return m_tileLoader; }
    StorageWorker *storageWorker() const { return m_worker; }
    bool stubbed() const { return m_stubs; }

private:
    explicit AppGraph(bool stubs);
    ~AppGraph();

    void construct();
    void registerQmlTypes();

    bool m_stubs;
    bool m_shutDown;

    AppSettings *m_settings;
    UnitFormatter *m_formatter;
    ClockService *m_clock;
    PositionService *m_position;
    NetworkAccess *m_network;
    OverpassClient *m_overpass;
    StorageWorker *m_worker;
    QThread *m_workerThread;
    ToiletListModel *m_model;
    SearchController *m_search;
    CoverController *m_cover;
    TileGridModel *m_tileGrid;
    TileLoader *m_tileLoader;
    MapController *m_map;
};

#endif // SAILTOILET_APPGRAPH_H
