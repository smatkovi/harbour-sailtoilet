# Host-Qt unit test for src/app/ClockService. ClockService does not depend on
# QGuiApplication, so no GUI is needed.
#   qmake-qt5 && make && QT_QPA_PLATFORM=offscreen ./tst_clockservice
QT += testlib
QT -= gui
CONFIG += testcase console c++11
CONFIG -= app_bundle
TARGET = tst_clockservice
TEMPLATE = app

SOURCES += tst_clockservice.cpp \
    ../../src/app/ClockService.cpp
HEADERS += ../../src/app/ClockService.h \
    ../qmlsurface/QmlSurfaceAllowlist.h
INCLUDEPATH += ../../src ..
