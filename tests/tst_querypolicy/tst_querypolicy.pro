QT += testlib
QT -= gui
CONFIG += testcase console c++11
TARGET = tst_querypolicy
TEMPLATE = app

SOURCES += tst_querypolicy.cpp \
    ../../src/search/QueryPolicy.cpp \
    ../../src/geo/GeoMath.cpp
HEADERS += ../../src/search/QueryPolicy.h \
    ../../src/geo/GeoMath.h \
    ../../src/geo/GeoTypes.h
INCLUDEPATH += ../../src
INCLUDEPATH += $$PWD/..
