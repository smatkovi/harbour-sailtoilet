QT += testlib network
QT -= gui
CONFIG += testcase console c++11
TARGET = tst_overpassclient
TEMPLATE = app

SOURCES += tst_overpassclient.cpp \
    ../../src/overpass/OverpassClient.cpp \
    ../../src/overpass/OverpassQuery.cpp \
    ../../src/net/NetworkAccess.cpp \
    ../../src/net/NetworkPolicy.cpp \
    ../../src/net/NoOpCookieJar.cpp \
    ../../src/net/HttpRequestGuard.cpp \
    ../../src/app/TextSanitizer.cpp \
    ../../src/app/Logging.cpp
HEADERS += ../../src/overpass/OverpassClient.h \
    ../../src/overpass/OverpassQuery.h \
    ../../src/net/NetworkAccess.h \
    ../../src/net/NetworkPolicy.h \
    ../../src/net/NoOpCookieJar.h \
    ../../src/net/HttpRequestGuard.h \
    ../../src/net/Endpoints.h \
    ../../src/app/TextSanitizer.h \
    ../../src/app/Logging.h \
    ../../src/geo/GeoTypes.h
INCLUDEPATH += ../../src/overpass ../../src/net ../../src/app ../../src/geo ../../src/data
INCLUDEPATH += ..
