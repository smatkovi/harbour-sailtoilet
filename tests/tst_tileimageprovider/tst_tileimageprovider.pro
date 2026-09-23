TEMPLATE = app
TARGET = tst_tileimageprovider
QT += testlib gui quick network
CONFIG += testcase c++11 console
CONFIG -= app_bundle

SRC = $$PWD/../../src
INCLUDEPATH += $$SRC

# The tile validation logic is inline in TileImageProvider.h so it can be
# tested without TileLoader/NetworkAccess. The header is deliberately not in
# HEADERS: its Q_OBJECT classes are defined in TileImageProvider.cpp, which is
# not compiled here, so moc output would not link.
HEADERS += \
    $$SRC/map/TileProvider.h

SOURCES += \
    tst_tileimageprovider.cpp
INCLUDEPATH += $$PWD/..
