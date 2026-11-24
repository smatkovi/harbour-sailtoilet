# Host-Qt unit test for src/app/AppLanguage (FR-54, MIT-STO-08, MIT-QML-21).
#   qmake-qt5 && make && QT_QPA_PLATFORM=offscreen ./tst_applanguage
#
# The fixture catalogues under fixtures/ are compiled to .qm files in this
# directory AT QMAKE TIME, with the lrelease that belongs to this qmake's Qt
# (qtPrepareTool, not whatever `lrelease` is first on PATH). A missing or
# failing lrelease stops qmake with error(): this suite never skips.
QT += testlib
QT -= gui
CONFIG += testcase console c++11
CONFIG -= app_bundle
TARGET = tst_applanguage
TEMPLATE = app

SOURCES += tst_applanguage.cpp \
    ../../src/app/AppLanguage.cpp \
    ../../src/app/Logging.cpp
HEADERS += ../../src/app/AppLanguage.h \
    ../../src/app/Logging.h
INCLUDEPATH += ../../src/app
INCLUDEPATH += $$PWD/..

# ---- Fixture catalogues -------------------------------------------------
# Same flag as sailfishapp_i18n: -nounfinished, so an unfinished message is
# absent from the .qm exactly as it is on the device.
qtPrepareTool(LRELEASE, lrelease, , system)
!exists($$LRELEASE_EXE): \
    error("tst_applanguage: lrelease not found at $$LRELEASE_EXE (install the Qt 5 linguist tools); this suite needs it to build its fixtures")

FIXTURE_TS = \
    harbour-sailtoilet \
    harbour-sailtoilet-es \
    harbour-sailtoilet-ru \
    harbour-sailtoilet-sv \
    empty
for (fixture, FIXTURE_TS) {
    fixture_in = $$PWD/fixtures/$${fixture}.ts
    fixture_out = $$OUT_PWD/$${fixture}.qm
    !system($$LRELEASE -silent -nounfinished $$system_quote($$fixture_in) -qm $$system_quote($$fixture_out)): \
        error("tst_applanguage: lrelease failed on fixtures/$${fixture}.ts")
    !exists($$fixture_out): \
        error("tst_applanguage: lrelease produced no $${fixture}.qm")
    # A fixture edit re-runs qmake (and so lrelease) on the next `make`.
    QMAKE_INTERNAL_INCLUDED_FILES += $$fixture_in
}

# The .qm directory (this build directory; suites build in place) and the
# repository root, checked at runtime by tests/support/BakedPaths.h.
DEFINES += SAILTOILET_QM_DIR=\\\"$$OUT_PWD\\\"
DEFINES += SAILTOILET_SRC_ROOT=\\\"$$PWD/../..\\\"

# Rebuild when a baked -D path changes (see tests/support/BakedPaths.h).
include(../support/baked-paths.pri)
