# Host-Qt unit test for src/geo/GeoMath.
#   qmake-qt5 && make && QT_QPA_PLATFORM=offscreen ./tst_geomath
QT += testlib
QT -= gui
CONFIG += testcase console c++11
CONFIG -= app_bundle
TARGET = tst_geomath
TEMPLATE = app

SOURCES += tst_geomath.cpp \
    ../../src/geo/GeoMath.cpp
HEADERS += ../../src/geo/GeoMath.h \
    ../../src/geo/GeoTypes.h
INCLUDEPATH += ../../src/geo
INCLUDEPATH += $$PWD/..
