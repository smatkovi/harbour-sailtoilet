# Loads the real qml/components/BannerNotes.qml from disk in a QQmlEngine.
# BannerNotes is a QtObject importing only QtQuick, so no quick/gui module and
# no stub singletons are needed.
QT += testlib qml
CONFIG += testcase console c++11
TARGET = tst_bannernotes
TEMPLATE = app

DEFINES += SAILTOILET_QML_DIR=\\\"$$PWD/../../qml\\\"

SOURCES += tst_bannernotes.cpp
INCLUDEPATH += $$PWD/..

# Rebuild when a baked -D path changes (see tests/support/BakedPaths.h).
include(../support/baked-paths.pri)
