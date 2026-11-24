# Host-Qt unit test for src/app/AppSettings + src/app/AppPaths.
#   qmake-qt5 && make && QT_QPA_PLATFORM=offscreen ./tst_appsettings
QT += testlib
QT -= gui
CONFIG += testcase console c++11
CONFIG -= app_bundle
TARGET = tst_appsettings
TEMPLATE = app

SOURCES += tst_appsettings.cpp \
    ../../src/app/AppLanguage.cpp \
    ../../src/app/AppSettings.cpp \
    ../../src/app/AppPaths.cpp \
    ../../src/app/Logging.cpp
HEADERS += ../../src/app/AppLanguage.h \
    ../../src/app/AppSettings.h \
    ../../src/app/AppPaths.h \
    ../../src/app/Logging.h
INCLUDEPATH += ../../src/app

# The shared QML-surface allowlist table.
INCLUDEPATH += ..
HEADERS += ../qmlsurface/QmlSurfaceAllowlist.h
