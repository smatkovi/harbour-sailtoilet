# Checks that the version compiled in matches harbour-sailtoilet.pro and the
# RPM spec on disk, and that the User-Agent built from it is exact.
#   qmake-qt5 && make && QT_QPA_PLATFORM=offscreen ./tst_buildinfo
QT += testlib
QT -= gui
CONFIG += testcase console c++11
CONFIG -= app_bundle
TARGET = tst_buildinfo
TEMPLATE = app

# Derived from the root .pro, never a literal. An empty result would still
# compile, so it is refused here.
APP_VER = $$system(sed -n 's/^VERSION[[:space:]]*=[[:space:]]*//p' $$PWD/../../harbour-sailtoilet.pro)
isEmpty(APP_VER): error("tst_buildinfo.pro: could not derive VERSION from harbour-sailtoilet.pro (ADR-013 / MIT-NET-09)")
DEFINES += APP_VERSION=\\\"$$APP_VER\\\"

# Repository root, so the test can read the .pro and spec back off disk and
# compare them with the compiled-in value.
DEFINES += SAILTOILET_SRC_ROOT=\\\"$$PWD/../..\\\"

SOURCES += tst_buildinfo.cpp \
    ../../src/app/BuildInfo.cpp
HEADERS += ../../src/app/BuildInfo.h \
    ../../src/net/Endpoints.h
INCLUDEPATH += ../../src
INCLUDEPATH += $$PWD/..

# Rebuild when a baked -D path changes (see tests/support/BakedPaths.h).
include(../support/baked-paths.pri)
