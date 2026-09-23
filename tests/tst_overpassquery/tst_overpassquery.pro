QT += testlib
QT -= gui
CONFIG += testcase console c++11
TARGET = tst_overpassquery
TEMPLATE = app

SOURCES += tst_overpassquery.cpp \
    ../../src/overpass/OverpassQuery.cpp
HEADERS += ../../src/overpass/OverpassQuery.h \
    ../../src/geo/GeoTypes.h
INCLUDEPATH += ../../src/overpass ../../src/geo
INCLUDEPATH += $$PWD/..
