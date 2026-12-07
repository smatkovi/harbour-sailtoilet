#include "AppGraph.h"

#include <QAtomicInt>
#include <QCoreApplication>
#include <QMetaObject>
#include <QQmlEngine>
#include <QThread>
#include <QThreadPool>
#include <QtQml>

#include "AppPaths.h"
#include "AppSettings.h"
#include "BuildInfo.h"
#include "ClockService.h"
#include "Logging.h"
#include "UnitFormatter.h"

#include "../cover/CoverController.h"
#include "../data/StorageWorker.h"
#include "../location/PositionService.h"
#include "../map/MapController.h"
#include "../map/TileGridModel.h"
#include "../map/TileImageProvider.h"
#include "../map/TileLoader.h"
#include "../net/DenyAllQmlNetworkFactory.h"
#include "../net/NetworkAccess.h"
#include "../overpass/OverpassClient.h"
#include "../search/SearchController.h"
#include "../search/ToiletListModel.h"

namespace {

const char *const kUri = "harbour.sailtoilet";
const int kVersionMajor = 1;
const int kVersionMinor = 0;

AppGraph *g_graph = nullptr;

// Singleton providers. QML asks for a new instance through these factories;
// each returns the one object AppGraph already built and wired, with
// CppOwnership, so C++ and QML share exactly one object graph.
QObject *provideSettings(QQmlEngine *, QJSEngine *) { return g_graph->settings(); }

template <typename T>
QObject *keepAlive(T *obj)
{
    if (obj) {
        QQmlEngine::setObjectOwnership(obj, QQmlEngine::CppOwnership);
    }
    return obj;
}

} // namespace

AppGraph::AppGraph(bool stubs)
    : QObject(QCoreApplication::instance())
    , m_stubs(stubs)
    , m_shutDown(false)
    , m_settings(nullptr)
    , m_formatter(nullptr)
    , m_clock(nullptr)
    , m_position(nullptr)
    , m_network(nullptr)
    , m_overpass(nullptr)
    , m_worker(nullptr)
    , m_workerThread(nullptr)
    , m_model(nullptr)
    , m_search(nullptr)
    , m_cover(nullptr)
    , m_tileGrid(nullptr)
    , m_tileLoader(nullptr)
    , m_map(nullptr)
{
}

AppGraph::~AppGraph()
{
    if (g_graph == this) {
        g_graph = nullptr;
    }
}

AppGraph *AppGraph::instance()
{
    return g_graph;
}

// Guards the one cross-thread blocking call in the app (the tile-cache hop
// below). Cleared as soon as shutdown() starts, before it blocks the GUI
// thread in QThread::wait(): a worker hopping to the GUI thread after that
// would wait for an event loop that is no longer pumping, and QThread would
// be destroyed while still running. Skipping the hop at shutdown is harmless:
// the worker still removes the tile directory.
static QAtomicInt g_guiEventLoopRunning(1);

void AppGraph::build(bool stubs)
{
    if (g_graph) {
        return;
    }
    // Published before any object exists, so nothing can ever read an empty
    // QCoreApplication::applicationVersion().
    BuildInfo::publishToApplication();
    g_graph = new AppGraph(stubs);
    g_graph->construct();
    g_graph->registerQmlTypes();
}

void AppGraph::construct()
{
    // Metatypes before the worker thread exists: every cross-thread payload
    // is a registered value type.
    StorageWorker::registerMetaTypes();

    // Used for tile PNG validation + decode only.
    QThreadPool::globalInstance()->setMaxThreadCount(4);

    QObject *owner = this;

    m_settings = new AppSettings(owner);
    m_formatter = new UnitFormatter(m_settings, owner);
    m_clock = new ClockService(owner);
    m_position = new PositionService(owner);

    m_network = new NetworkAccess(BuildInfo::userAgent(), AppPaths::tileCacheDir(), owner);
    m_overpass = new OverpassClient(m_network, owner);
    // The only place that knows both: the stored instance choice follows the
    // setting, and takes effect on the next query.
    m_overpass->setEndpointIndex(m_settings->overpassServer());
    {
        AppSettings *settings = m_settings;
        OverpassClient *overpass = m_overpass;
        connect(settings, &AppSettings::overpassServerChanged, overpass, [settings, overpass]() {
            overpass->setEndpointIndex(settings->overpassServer());
        });
    }

    m_worker = new StorageWorker();          // no parent: lives on its thread
    m_workerThread = new QThread(owner);
    m_worker->moveToThread(m_workerThread);
    connect(m_workerThread, &QThread::finished, m_worker, &QObject::deleteLater);

    // "Clear all data": the worker must clear the HTTP tile cache before
    // it removes the tile directory, but QNetworkDiskCache is not
    // thread-safe and NetworkAccess is GUI-owned. Hop to the GUI thread and
    // block until it is done. This cannot deadlock: the GUI thread never
    // blocks waiting on the worker.
    NetworkAccess *net = m_network;
    m_worker->setTileCacheCleaner([net]() {
        // clearTileCache() must be a SLOT for this name lookup to resolve;
        // tst_networkpolicy pins that.
        if (!g_guiEventLoopRunning.loadAcquire()) {
            return;   // shutting down -- see g_guiEventLoopRunning above
        }
        const bool ok = QMetaObject::invokeMethod(net, "clearTileCache", Qt::BlockingQueuedConnection);
        Q_ASSERT(ok);
        if (!ok) qCWarning(lcApp, "AppGraph: clearTileCache dispatch failed");
    });

    m_model = new ToiletListModel(owner);
    // autoStart = true: the controller posts start() to itself and runs its
    // startup handshake on the first event-loop turn.
    m_search = new SearchController(m_settings, m_model, m_worker, m_overpass,
                                    m_network->policy(), /*autoStart=*/true, owner);
    m_cover = new CoverController(m_model, owner);

    // Positioning -> search wiring. This is the only place that knows both
    // PositionService and SearchController. The target slots are private on
    // purpose: Qt exposes every public slot of a QML-registered object to
    // QML, so a public onFixAccepted would let any page inject a fake fix.
    // Private slots need string-based connects and by-name invokeMethod,
    // and a by-name miss fails silently (returns false). So every by-name
    // return in this file is captured, Q_ASSERTed and logged with
    // qCWarning (release builds have no Q_ASSERT).
    {
        const bool c = connect(m_position, SIGNAL(fixAccepted(double,double,double,qint64)),
                               m_search,   SLOT(onFixAccepted(double,double,double,qint64)));
        Q_ASSERT(c);
        if (!c) qCWarning(lcApp, "AppGraph: fixAccepted -> onFixAccepted connect failed");
    }
    // stateChanged()/demandChanged() carry no arguments; read the two ints
    // and forward them to onPositionStatus(int,int) by name.
    {
        PositionService *pos = m_position;
        SearchController *search = m_search;
        const bool c1 = connect(m_position, &PositionService::stateChanged, m_search,
                                [pos, search]() {
            const bool ok = QMetaObject::invokeMethod(search, "onPositionStatus", Qt::DirectConnection,
                                                      Q_ARG(int, pos->state()),
                                                      Q_ARG(int, pos->demand()));
            Q_ASSERT(ok);
            if (!ok) qCWarning(lcApp, "AppGraph: onPositionStatus dispatch (state) failed");
        });
        Q_ASSERT(c1);
        if (!c1) qCWarning(lcApp, "AppGraph: stateChanged -> onPositionStatus connect failed");
        const bool c2 = connect(m_position, &PositionService::demandChanged, m_search,
                                [pos, search]() {
            const bool ok = QMetaObject::invokeMethod(search, "onPositionStatus", Qt::DirectConnection,
                                                      Q_ARG(int, pos->state()),
                                                      Q_ARG(int, pos->demand()));
            Q_ASSERT(ok);
            if (!ok) qCWarning(lcApp, "AppGraph: onPositionStatus dispatch (demand) failed");
        });
        Q_ASSERT(c2);
        if (!c2) qCWarning(lcApp, "AppGraph: demandChanged -> onPositionStatus connect failed");
    }

    m_tileGrid = new TileGridModel(owner);
    m_tileLoader = new TileLoader(m_network, owner);
    m_map = new MapController(m_tileGrid, m_tileLoader, owner);

    // Tile channel -> search channel. tileHostAnswered() means the tile
    // server answered with a tile; it is not networkResumed(), which means
    // "ask again". The slot only clears state and issues no request.
    //
    // m_search is created before m_tileLoader and is the connection's
    // context object, so it is destroyed first and the connection is gone
    // before either pointer could dangle.
    //
    // The typed connect is only Q_ASSERTed, not logged: it can only fail on
    // a null sender or receiver, and the set of warning formats is fixed
    // (a security gate matches it exactly).
    {
        SearchController *search = m_search;
        const bool c = connect(m_tileLoader, &TileLoader::tileHostAnswered, m_search,
                               [search]() {
            const bool ok = QMetaObject::invokeMethod(search, "onTileHostAnswered",
                                                      Qt::DirectConnection);
            Q_ASSERT(ok);
            if (!ok) qCWarning(lcApp, "AppGraph: onTileHostAnswered dispatch failed");
        });
        Q_ASSERT(c);
        Q_UNUSED(c)   // Release compiles Q_ASSERT out; see above.
    }

    // The minute tick drives open-now re-evaluation, the cache-age labels and
    // the tile channel's recovery from an outage pause, so no extra timer is
    // needed. setNowUtc and onMinuteTick are private slots: by name, return
    // asserted.
    {
        const bool c = connect(m_clock, &ClockService::nowUtcChanged, m_search, [this]() {
            const bool ok = QMetaObject::invokeMethod(m_search, "setNowUtc", Qt::DirectConnection,
                                                      Q_ARG(qint64, m_clock->nowUtc()));
            Q_ASSERT(ok);
            if (!ok) qCWarning(lcApp, "AppGraph: setNowUtc dispatch failed");
            // A miss here would have no visible symptom (tiles would just
            // never come back), hence the assert and warning.
            // The null test is a construction-order guard, not a lifetime
            // one. Lifetime safety comes from ownership order: m_search (the
            // context object) and m_clock are created before m_tileLoader,
            // so the connection is gone before the pointer could dangle.
            if (m_tileLoader) {
                const bool t = QMetaObject::invokeMethod(m_tileLoader, "onMinuteTick",
                                                         Qt::DirectConnection);
                Q_ASSERT(t);
                if (!t) qCWarning(lcApp, "AppGraph: onMinuteTick dispatch failed");
            }
        });
        Q_ASSERT(c);
        if (!c) qCWarning(lcApp, "AppGraph: nowUtcChanged -> setNowUtc connect failed");
    }

    if (!m_stubs) {
        connect(m_workerThread, &QThread::started, m_worker, &StorageWorker::start);
        m_workerThread->start();
    }

    // The gate starts closed. main.cpp opens it from the first
    // applicationStateChanged; a stubbed (test) graph never opens it.
    setApplicationActive(false);
}

void AppGraph::registerQmlTypes()
{
    // Everything QML touches is a singleton in `harbour.sailtoilet 1.0`.
    // No context properties, no instantiable type
    // with side effects: constructing something in QML can never start
    // positioning or a network request.
    qmlRegisterSingletonType<AppSettings>(kUri, kVersionMajor, kVersionMinor, "AppSettings",
        [](QQmlEngine *, QJSEngine *) -> QObject * { return keepAlive(g_graph->m_settings); });
    qmlRegisterSingletonType<UnitFormatter>(kUri, kVersionMajor, kVersionMinor, "UnitFormatter",
        [](QQmlEngine *, QJSEngine *) -> QObject * { return keepAlive(g_graph->m_formatter); });
    qmlRegisterSingletonType<ClockService>(kUri, kVersionMajor, kVersionMinor, "ClockService",
        [](QQmlEngine *, QJSEngine *) -> QObject * { return keepAlive(g_graph->m_clock); });
    qmlRegisterSingletonType<PositionService>(kUri, kVersionMajor, kVersionMinor, "PositionService",
        [](QQmlEngine *, QJSEngine *) -> QObject * { return keepAlive(g_graph->m_position); });
    qmlRegisterSingletonType<SearchController>(kUri, kVersionMajor, kVersionMinor, "ToiletSearch",
        [](QQmlEngine *, QJSEngine *) -> QObject * { return keepAlive(g_graph->m_search); });
    qmlRegisterSingletonType<ToiletListModel>(kUri, kVersionMajor, kVersionMinor, "ToiletModel",
        [](QQmlEngine *, QJSEngine *) -> QObject * { return keepAlive(g_graph->m_model); });
    qmlRegisterSingletonType<CoverController>(kUri, kVersionMajor, kVersionMinor, "CoverController",
        [](QQmlEngine *, QJSEngine *) -> QObject * { return keepAlive(g_graph->m_cover); });
    qmlRegisterSingletonType<MapController>(kUri, kVersionMajor, kVersionMinor, "MapController",
        [](QQmlEngine *, QJSEngine *) -> QObject * { return keepAlive(g_graph->m_map); });
    // Registered so MapPage can read TileLoader.lastFailureClass and the
    // FailureClass enum for the "tiles unavailable" label, and call
    // cancelAll() when the page goes Inactive.
    qmlRegisterSingletonType<TileLoader>(kUri, kVersionMajor, kVersionMinor, "TileLoader",
        [](QQmlEngine *, QJSEngine *) -> QObject * { return keepAlive(g_graph->m_tileLoader); });

    // Exposed only as MapController.tileGrid; QML must never construct one.
    qmlRegisterUncreatableType<TileGridModel>(kUri, kVersionMajor, kVersionMinor, "TileGridModel",
        QStringLiteral("TileGridModel is owned by MapController"));

    (void)provideSettings;
}

void AppGraph::installOn(QQmlEngine *engine)
{
    if (!engine || !g_graph) {
        return;
    }

    // Must happen before the engine loads any QML. Every
    // QML-originated fetch (a rich-text <img>, an Image with an http
    // source, XMLHttpRequest, a remote Loader) is refused by this factory,
    // so the app's outbound surface really is the two hosts in
    // NetworkAccess and nothing else. Image providers are not network and
    // are unaffected.
    engine->setNetworkAccessManagerFactory(new DenyAllQmlNetworkFactory);

    // Ownership passes to the engine.
    engine->addImageProvider(QStringLiteral("sailtoilet-tiles"),
                             new TileImageProvider(g_graph->m_tileLoader));
}

void AppGraph::setApplicationActive(bool active)
{
    if (!g_graph) {
        return;
    }
    // One gate for all consumers. When the app is not Active the network
    // admits nothing new and aborts every tile download, positioning stops
    // and the source is destroyed, and the minute tick stops, so the cover
    // cannot start a fetch, a position session or a tick. A search already
    // on the wire may finish, so the cover shows its results.
    if (g_graph->m_network) {
        g_graph->m_network->setNetworkAllowed(active);
    }
    if (g_graph->m_position) {
        // Private slot: by name, return asserted.
        const bool ok = QMetaObject::invokeMethod(g_graph->m_position, "setApplicationActive",
                                                  Qt::DirectConnection, Q_ARG(bool, active));
        Q_ASSERT(ok);
        if (!ok) qCWarning(lcApp, "AppGraph: PositionService setApplicationActive dispatch failed");
    }
    if (g_graph->m_clock) {
        // Private slot: by name, return asserted.
        const bool ok = QMetaObject::invokeMethod(g_graph->m_clock, "setApplicationActive",
                                                  Qt::DirectConnection, Q_ARG(bool, active));
        Q_ASSERT(ok);
        if (!ok) qCWarning(lcApp, "AppGraph: ClockService setApplicationActive dispatch failed");
    }
    if (g_graph->m_tileLoader && !active) {
        g_graph->m_tileLoader->cancelAll();
    }
    if (g_graph->m_search) {
        // Private slot: by name, return asserted.
        const bool ok = QMetaObject::invokeMethod(g_graph->m_search, "setApplicationActive",
                                                  Qt::DirectConnection, Q_ARG(bool, active));
        Q_ASSERT(ok);
        if (!ok) qCWarning(lcApp, "AppGraph: SearchController setApplicationActive dispatch failed");
    }
}

void AppGraph::shutdown()
{
    AppGraph *g = g_graph;
    if (!g || g->m_shutDown) {
        return;
    }
    g->m_shutDown = true;
    // Before anything else, and in particular before the wait() below.
    g_guiEventLoopRunning.storeRelease(0);

    if (g->m_network) {
        g->m_network->abortAll();
    }
    if (g->m_tileLoader) {
        g->m_tileLoader->cancelAll();
    }
    if (g->m_overpass) {
        g->m_overpass->cancel();
    }
    if (g->m_settings) {
        g->m_settings->sync();
    }

    if (g->m_workerThread && g->m_workerThread->isRunning()) {
        // Queued so it runs on the worker thread; the worker checkpoints the
        // WAL and closes SQLite cleanly before the event loop exits.
        const bool ok = QMetaObject::invokeMethod(g->m_worker, "shutdown", Qt::QueuedConnection);
        Q_ASSERT(ok);
        if (!ok) qCWarning(lcApp, "AppGraph: StorageWorker shutdown dispatch failed");
        g->m_workerThread->quit();
        if (!g->m_workerThread->wait(2000)) {
            qCWarning(lcApp, "AppGraph: storage worker did not finish within 2 s");
        }
    }

    // Tile decode runnables hold a raw TileImageResponse* owned by the QML
    // engine. main() destroys the QQuickView right after this returns, so a
    // decode still in flight would write through a dangling pointer. The
    // global pool only drains at static destruction, i.e. after main() --
    // too late. Bounded so a wedged decode cannot hang the exit.
    if (!QThreadPool::globalInstance()->waitForDone(2000)) {
        qCWarning(lcApp, "AppGraph: tile decode pool did not drain within 2 s");
    }
}
