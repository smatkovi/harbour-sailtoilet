TEMPLATE = app
TARGET = tst_tilegridmodel
QT += testlib gui quick network
CONFIG += testcase c++11 console
CONFIG -= app_bundle

SRC = $$PWD/../../src
INCLUDEPATH += $$SRC

# MapController drives its TileLoader through name-based invokeMethod, so the
# viewport path links without the network stack.
HEADERS += \
    $$SRC/geo/SlippyMath.h \
    $$SRC/map/MapController.h \
    $$SRC/map/TileGridModel.h \
    $$SRC/map/TileProvider.h \
    $$SRC/app/Logging.h

SOURCES += \
    tst_tilegridmodel.cpp \
    $$SRC/geo/SlippyMath.cpp \
    $$SRC/map/MapController.cpp \
    $$SRC/map/TileGridModel.cpp \
    $$SRC/app/Logging.cpp

# The shared QML-surface allowlist table.
INCLUDEPATH += $$PWD/..
HEADERS += $$PWD/../qmlsurface/QmlSurfaceAllowlist.h
