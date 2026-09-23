# Loads the real qml/components/PositionDemand.qml from disk in a QQmlEngine
# with a stub PositionService. Needs quick (it is an Item) but not Silica.
QT += testlib qml quick
CONFIG += testcase console c++11
TARGET = tst_positiondemand
TEMPLATE = app

DEFINES += SAILTOILET_QML_DIR=\\\"$$PWD/../../qml\\\"

SOURCES += tst_positiondemand.cpp
INCLUDEPATH += $$PWD/..

# Rebuild when a baked -D path changes (see tests/support/BakedPaths.h).
include(../support/baked-paths.pri)
