QT += testlib
QT -= gui
CONFIG += testcase console c++11
TARGET = tst_toiletlistmodel
TEMPLATE = app

SOURCES += tst_toiletlistmodel.cpp \
    ../../src/search/ToiletListModel.cpp \
    ../../src/search/OpeningHours.cpp \
    ../../src/geo/GeoMath.cpp
HEADERS += ../../src/search/ToiletListModel.h \
    ../../src/search/OpeningHours.h \
    ../../src/geo/GeoMath.h \
    ../../src/data/ToiletRecord.h
INCLUDEPATH += ../../src

# The shared QML-surface allowlist table.
INCLUDEPATH += ..
HEADERS += ../qmlsurface/QmlSurfaceAllowlist.h
