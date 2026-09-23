QT += testlib
QT -= gui
CONFIG += testcase console c++11
TARGET = tst_overpassparser
TEMPLATE = app

SOURCES += tst_overpassparser.cpp \
    ../../src/overpass/OverpassParser.cpp \
    ../../src/app/TextSanitizer.cpp \
    ../../src/app/Logging.cpp
HEADERS += ../../src/overpass/OverpassParser.h \
    ../../src/app/TextSanitizer.h \
    ../../src/app/Logging.h \
    ../../src/data/ToiletRecord.h \
    ../../src/geo/GeoTypes.h
INCLUDEPATH += ../../src/overpass ../../src/app ../../src/data ../../src/geo

RESOURCES += fixtures.qrc
INCLUDEPATH += $$PWD/..
