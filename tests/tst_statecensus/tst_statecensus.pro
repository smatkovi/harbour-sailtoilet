# Checks that every QML switch over SearchController::State (and MapPage's
# switch over ManualOutcome) ends in a neutral default, never a substantive
# claim such as "No toilets found".
#
# The binding bodies are extracted from the shipped .qml files and evaluated
# in a bare QJSEngine with stub globals, so no Silica or QQmlEngine is needed.
# SearchController.h is both #included (enum values) and parsed from disk
# (enumerator names and count), so a new enumerator fails the suite by name.
QT += testlib qml
CONFIG += testcase console c++11
TARGET = tst_statecensus
TEMPLATE = app

DEFINES += SAILTOILET_QML_DIR=\\\"$$PWD/../../qml\\\"
DEFINES += SAILTOILET_SRC_DIR=\\\"$$PWD/../../src\\\"

SOURCES += tst_statecensus.cpp
INCLUDEPATH += $$PWD/.. $$PWD/../../src

# SearchController.h is deliberately not in HEADERS: only its enums are used,
# and moc output would reference slots this suite does not link.

# Rebuild when a baked -D path changes (see tests/support/BakedPaths.h).
include(../support/baked-paths.pri)
