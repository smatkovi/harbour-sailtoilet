# Checks every translations/*.ts against the English source file, the
# TRANSLATIONS list in harbour-sailtoilet.pro and the in-app language table
# (src/app/AppLanguage: AC-21.12, MIT-QML-21(b)(d)), and ties the contexts
# derived from the src/ and qml/ sources plus the .pro CONFIG to
# AppLanguage::ownContexts() (MIT-QML-21(e)).
#   qmake-qt5 && make && QT_QPA_PLATFORM=offscreen ./tst_translations
QT += testlib
QT -= gui
CONFIG += testcase console c++11
CONFIG -= app_bundle
TARGET = tst_translations
TEMPLATE = app

# Repository root, so the test reads the .ts files and the .pro off disk.
DEFINES += SAILTOILET_SRC_ROOT=\\\"$$PWD/../..\\\"

SOURCES += tst_translations.cpp \
    ../../src/app/AppLanguage.cpp \
    ../../src/app/Logging.cpp
HEADERS += ../../src/app/AppLanguage.h \
    ../../src/app/Logging.h
INCLUDEPATH += ../../src/app
INCLUDEPATH += $$PWD/..

# Rebuild when a baked -D path changes (see tests/support/BakedPaths.h).
include(../support/baked-paths.pri)
