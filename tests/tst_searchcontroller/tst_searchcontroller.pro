# Needs no QtPositioning. Nothing touches the real network: initTestCase()
# points the application proxy at a local QTcpServer that never answers, so an
# admitted request stays pending until the test releases it.
QT += testlib sql network
QT -= gui
CONFIG += testcase console c++11
TARGET = tst_searchcontroller
TEMPLATE = app

SOURCES += tst_searchcontroller.cpp \
    ../../src/search/SearchController.cpp \
    ../../src/search/QueryPolicy.cpp \
    ../../src/search/OpeningHours.cpp \
    ../../src/search/ToiletListModel.cpp \
    ../../src/geo/GeoMath.cpp \
    ../../src/overpass/OverpassClient.cpp \
    ../../src/overpass/OverpassQuery.cpp \
    ../../src/overpass/OverpassParser.cpp \
    ../../src/net/NetworkAccess.cpp \
    ../../src/net/NetworkPolicy.cpp \
    ../../src/net/NoOpCookieJar.cpp \
    ../../src/net/HttpRequestGuard.cpp \
    ../../src/data/Database.cpp \
    ../../src/data/ToiletStore.cpp \
    ../../src/data/StorageWorker.cpp \
    ../../src/app/AppLanguage.cpp \
    ../../src/app/AppSettings.cpp \
    ../../src/app/AppPaths.cpp \
    ../../src/app/TextSanitizer.cpp \
    ../../src/app/Logging.cpp
HEADERS += ../../src/search/SearchController.h \
    ../../src/search/QueryPolicy.h \
    ../../src/search/OpeningHours.h \
    ../../src/search/ToiletListModel.h \
    ../../src/geo/GeoMath.h \
    ../../src/geo/GeoTypes.h \
    ../../src/overpass/OverpassClient.h \
    ../../src/overpass/OverpassQuery.h \
    ../../src/overpass/OverpassParser.h \
    ../../src/net/NetworkAccess.h \
    ../../src/net/NetworkPolicy.h \
    ../../src/net/NoOpCookieJar.h \
    ../../src/net/HttpRequestGuard.h \
    ../../src/net/Endpoints.h \
    ../../src/data/Database.h \
    ../../src/data/ToiletStore.h \
    ../../src/data/StorageWorker.h \
    ../../src/data/ToiletRecord.h \
    ../../src/app/AppLanguage.h \
    ../../src/app/AppSettings.h \
    ../../src/app/AppPaths.h \
    ../../src/app/TextSanitizer.h \
    ../../src/app/Logging.h
INCLUDEPATH += ../../src

# Some tests read src/app/AppGraph.cpp and src/map/TileLoader.h from disk,
# because AppGraph cannot be linked here (it needs QtPositioning).
DEFINES += SAILTOILET_SRC_ROOT=\\\"$$PWD/../..\\\"

# The shared QML-surface allowlist table.
INCLUDEPATH += ..
HEADERS += ../qmlsurface/QmlSurfaceAllowlist.h

# Rebuild when a baked -D path changes (see tests/support/BakedPaths.h).
include(../support/baked-paths.pri)
