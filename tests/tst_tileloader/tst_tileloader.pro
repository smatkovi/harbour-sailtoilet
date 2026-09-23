TEMPLATE = app
TARGET = tst_tileloader
QT += testlib gui quick network
CONFIG += testcase c++11 console
CONFIG -= app_bundle

SRC = $$PWD/../../src
INCLUDEPATH += $$SRC

# NoOpCookieJar is a QObject, so its header must be moc'd. Keep comments
# above a continued assignment, never inside it.
HEADERS += \
    $$SRC/map/TileLoader.h \
    $$SRC/map/TileProvider.h \
    $$SRC/geo/SlippyMath.h \
    $$SRC/app/Logging.h \
    $$SRC/net/NetworkAccess.h \
    $$SRC/net/NetworkPolicy.h \
    $$SRC/net/HttpRequestGuard.h \
    $$SRC/net/NoOpCookieJar.h

SOURCES += \
    tst_tileloader.cpp \
    $$SRC/map/TileLoader.cpp \
    $$SRC/geo/SlippyMath.cpp \
    $$SRC/app/Logging.cpp \
    $$SRC/net/NetworkAccess.cpp \
    $$SRC/net/NetworkPolicy.cpp \
    $$SRC/net/HttpRequestGuard.cpp \
    $$SRC/net/NoOpCookieJar.cpp

# One test reads src/map/TileLoader.cpp from disk.
DEFINES += SAILTOILET_SRC_ROOT=\\\"$$PWD/../..\\\"

# The shared QML-surface allowlist table.
INCLUDEPATH += $$PWD/..
HEADERS += $$PWD/../qmlsurface/QmlSurfaceAllowlist.h

# Rebuild when a baked -D path changes (see tests/support/BakedPaths.h).
include(../support/baked-paths.pri)
