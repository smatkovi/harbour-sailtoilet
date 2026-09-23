TEMPLATE = app
TARGET = tst_slippymath
QT += testlib gui quick network
CONFIG += testcase c++11 console
CONFIG -= app_bundle

SRC = $$PWD/../../src
INCLUDEPATH += $$SRC

HEADERS += \
    $$SRC/geo/SlippyMath.h \
    $$SRC/map/TileProvider.h \
    $$SRC/net/Endpoints.h

SOURCES += \
    tst_slippymath.cpp \
    $$SRC/geo/SlippyMath.cpp
INCLUDEPATH += $$PWD/..
