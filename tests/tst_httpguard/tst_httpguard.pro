QT += testlib network
QT -= gui
CONFIG += testcase console c++11
TARGET = tst_httpguard
TEMPLATE = app

SOURCES += tst_httpguard.cpp \
    ../../src/net/HttpRequestGuard.cpp \
    ../../src/net/NetworkPolicy.cpp \
    ../../src/net/NetworkAccess.cpp \
    ../../src/net/NoOpCookieJar.cpp \
    ../../src/geo/SlippyMath.cpp \
    ../../src/app/Logging.cpp
HEADERS += ../../src/net/HttpRequestGuard.h \
    ../../src/net/NetworkPolicy.h \
    ../../src/net/NetworkAccess.h \
    ../../src/net/NoOpCookieJar.h \
    ../../src/map/TileProvider.h \
    ../../src/geo/SlippyMath.h \
    ../../src/app/Logging.h
INCLUDEPATH += ../../src ../../src/net ../../src/app
INCLUDEPATH += ..
