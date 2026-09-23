# Needs Qt5Positioning: runs in the Sailfish SDK build engine or on a host with
# qt5-location installed.
QT += testlib positioning
QT -= gui
CONFIG += testcase console c++11
TARGET = tst_positionservice
TEMPLATE = app

SOURCES += tst_positionservice.cpp \
    ../../src/location/PositionService.cpp \
    ../../src/app/Logging.cpp
HEADERS += ../../src/location/PositionService.h \
    ../../src/geo/GeoTypes.h
INCLUDEPATH += ../../src

# The shared QML-surface allowlist table.
INCLUDEPATH += ..
HEADERS += ../qmlsurface/QmlSurfaceAllowlist.h
