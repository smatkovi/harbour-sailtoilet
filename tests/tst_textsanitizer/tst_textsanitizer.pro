QT += testlib
QT -= gui
CONFIG += testcase console c++11
TARGET = tst_textsanitizer
TEMPLATE = app

SOURCES += tst_textsanitizer.cpp \
    ../../src/app/TextSanitizer.cpp
HEADERS += ../../src/app/TextSanitizer.h
INCLUDEPATH += ../../src/app
INCLUDEPATH += $$PWD/..
