# Drives the real QML image/loader/rich-text pipeline to prove the engine
# cannot fetch from the network. Needs quick, not Silica.
QT += testlib qml quick network
CONFIG += testcase console c++11
TARGET = tst_qmlnetworksinks
TEMPLATE = app

SOURCES += tst_qmlnetworksinks.cpp \
    ../../src/net/DenyAllQmlNetworkFactory.cpp \
    ../../src/app/Logging.cpp
HEADERS += ../../src/net/DenyAllQmlNetworkFactory.h \
    ../../src/app/Logging.h
INCLUDEPATH += ../../src/net ../../src/app
INCLUDEPATH += $$PWD/..
