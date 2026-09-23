QT += testlib network
QT -= gui
CONFIG += testcase console c++11
TARGET = tst_networkpolicy
TEMPLATE = app

SOURCES += tst_networkpolicy.cpp \
    ../../src/net/NetworkPolicy.cpp \
    ../../src/net/NetworkAccess.cpp \
    ../../src/net/NoOpCookieJar.cpp \
    ../../src/net/HttpRequestGuard.cpp \
    ../../src/app/Logging.cpp
HEADERS += ../../src/net/NetworkPolicy.h \
    ../../src/net/NetworkAccess.h \
    ../../src/net/NoOpCookieJar.h \
    ../../src/net/HttpRequestGuard.h \
    ../../src/net/Endpoints.h \
    ../../src/app/Logging.h
INCLUDEPATH += ../../src/net ../../src/app
INCLUDEPATH += $$PWD/..
