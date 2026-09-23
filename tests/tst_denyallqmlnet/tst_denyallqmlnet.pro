QT += testlib network qml
QT -= gui
CONFIG += testcase console c++11
TARGET = tst_denyallqmlnet
TEMPLATE = app

SOURCES += tst_denyallqmlnet.cpp \
    ../../src/net/DenyAllQmlNetworkFactory.cpp \
    ../../src/app/Logging.cpp
HEADERS += ../../src/net/DenyAllQmlNetworkFactory.h \
    ../../src/app/Logging.h
INCLUDEPATH += ../../src/net ../../src/app
INCLUDEPATH += ..
