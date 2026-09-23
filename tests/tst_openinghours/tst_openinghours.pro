QT += testlib
QT -= gui
CONFIG += testcase console c++11
TARGET = tst_openinghours
TEMPLATE = app

SOURCES += tst_openinghours.cpp \
    ../../src/search/OpeningHours.cpp
HEADERS += ../../src/search/OpeningHours.h
INCLUDEPATH += ../../src
INCLUDEPATH += $$PWD/..
