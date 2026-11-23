# Host-Qt unit test for src/app/UnitFormatter (and the AppSettings it reads
# units from).
#   qmake-qt5 && make && QT_QPA_PLATFORM=offscreen ./tst_unitformatter
QT += testlib
QT -= gui
CONFIG += testcase console c++11
CONFIG -= app_bundle
TARGET = tst_unitformatter
TEMPLATE = app

SOURCES += tst_unitformatter.cpp \
    ../../src/app/UnitFormatter.cpp \
    ../../src/app/AppLanguage.cpp \
    ../../src/app/AppSettings.cpp \
    ../../src/app/AppPaths.cpp \
    ../../src/app/Logging.cpp
HEADERS += ../../src/app/UnitFormatter.h \
    ../../src/app/AppLanguage.h \
    ../../src/app/AppSettings.h \
    ../../src/app/AppPaths.h \
    ../../src/app/Logging.h
INCLUDEPATH += ../../src/app

# The shared QML-surface allowlist table.
INCLUDEPATH += ..
HEADERS += ../qmlsurface/QmlSurfaceAllowlist.h
