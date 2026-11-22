# Checks every translations/*.ts against the English source file and the
# TRANSLATIONS list in harbour-sailtoilet.pro.
#   qmake-qt5 && make && QT_QPA_PLATFORM=offscreen ./tst_translations
QT += testlib
QT -= gui
CONFIG += testcase console c++11
CONFIG -= app_bundle
TARGET = tst_translations
TEMPLATE = app

# Repository root, so the test reads the .ts files and the .pro off disk.
DEFINES += SAILTOILET_SRC_ROOT=\\\"$$PWD/../..\\\"

SOURCES += tst_translations.cpp
INCLUDEPATH += $$PWD/..

# Rebuild when a baked -D path changes (see tests/support/BakedPaths.h).
include(../support/baked-paths.pri)
