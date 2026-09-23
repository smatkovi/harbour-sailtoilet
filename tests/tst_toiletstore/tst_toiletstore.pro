QT += testlib sql
QT -= gui
CONFIG += testcase console c++11
TARGET = tst_toiletstore
TEMPLATE = app

SOURCES += tst_toiletstore.cpp \
    ../../src/data/Database.cpp \
    ../../src/data/ToiletStore.cpp \
    ../../src/data/StorageWorker.cpp \
    ../../src/search/OpeningHours.cpp \
    ../../src/search/QueryPolicy.cpp \
    ../../src/geo/GeoMath.cpp \
    ../../src/overpass/OverpassParser.cpp \
    ../../src/app/TextSanitizer.cpp \
    ../../src/app/AppPaths.cpp \
    ../../src/app/Logging.cpp
HEADERS += ../../src/data/Database.h \
    ../../src/data/ToiletStore.h \
    ../../src/data/StorageWorker.h \
    ../../src/data/ToiletRecord.h \
    ../../src/search/OpeningHours.h \
    ../../src/search/QueryPolicy.h \
    ../../src/geo/GeoMath.h \
    ../../src/geo/GeoTypes.h \
    ../../src/overpass/OverpassParser.h
INCLUDEPATH += ../../src
INCLUDEPATH += $$PWD/..
