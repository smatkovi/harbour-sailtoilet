# harbour-sailtoilet.pro -- SailToilet, a SailfishOS public-toilet finder.
#
# Code must stay Qt 5.6-compatible even though the SDK's Qt is newer: no
# Qt.callLater, QRandomGenerator, QtQuick.Layouts, QtLocation, `required
# property` or anything newer than C++11. tools/check-qml-baseline.sh and
# tools/check-security-gates.sh enforce this.

TARGET = harbour-sailtoilet

# The single source of the app version; rpm/harbour-sailtoilet.spec must
# agree (tools/bump-version.sh moves both, --check detects drift). It ends
# up in the User-Agent sent to overpass-api.de and tile.openstreetmap.org.
VERSION = 1.8.12
DEFINES += APP_VERSION=\\\"$$VERSION\\\"

CONFIG += sailfishapp sailfishapp_i18n c++11

# No QtLocation: it is not on Harbour's allowed import list and the Sailfish
# build lacks the osm plugin. The map is a custom slippy map over QtQuick.
QT += qml quick network sql positioning

# Release builds: compile out debug/info logging, and harden the binary
# (stack protector, fortified libc calls, full RELRO, PIE).
CONFIG(release, debug|release) {
    DEFINES += QT_NO_DEBUG_OUTPUT QT_NO_INFO_OUTPUT

    QMAKE_CXXFLAGS += -fstack-protector-strong -D_FORTIFY_SOURCE=2 -O2
    QMAKE_CXXFLAGS += -fPIE
    QMAKE_LFLAGS   += -Wl,-z,relro,-z,now
    QMAKE_LFLAGS   += -pie
}

SOURCES += \
    src/main.cpp \
    src/app/AppGraph.cpp \
    src/app/AppLanguage.cpp \
    src/app/AppPaths.cpp \
    src/app/AppSettings.cpp \
    src/app/BuildInfo.cpp \
    src/app/UnitFormatter.cpp \
    src/app/ClockService.cpp \
    src/app/TextSanitizer.cpp \
    src/app/Logging.cpp \
    src/geo/GeoMath.cpp \
    src/geo/SlippyMath.cpp \
    src/net/NetworkPolicy.cpp \
    src/net/NetworkAccess.cpp \
    src/net/HttpRequestGuard.cpp \
    src/net/NoOpCookieJar.cpp \
    src/net/DenyAllQmlNetworkFactory.cpp \
    src/data/Database.cpp \
    src/data/ToiletStore.cpp \
    src/data/StorageWorker.cpp \
    src/overpass/OverpassQuery.cpp \
    src/overpass/OverpassParser.cpp \
    src/overpass/OverpassClient.cpp \
    src/search/QueryPolicy.cpp \
    src/search/SearchController.cpp \
    src/search/ToiletListModel.cpp \
    src/search/OpeningHours.cpp \
    src/location/PositionService.cpp \
    src/map/MapController.cpp \
    src/map/TileGridModel.cpp \
    src/map/TileLoader.cpp \
    src/map/TileImageProvider.cpp \
    src/cover/CoverController.cpp

HEADERS += \
    src/app/AppGraph.h \
    src/app/AppLanguage.h \
    src/app/AppPaths.h \
    src/app/AppSettings.h \
    src/app/BuildInfo.h \
    src/app/UnitFormatter.h \
    src/app/ClockService.h \
    src/app/TextSanitizer.h \
    src/app/Logging.h \
    src/geo/GeoTypes.h \
    src/geo/GeoMath.h \
    src/geo/SlippyMath.h \
    src/net/Endpoints.h \
    src/net/NetworkPolicy.h \
    src/net/NetworkAccess.h \
    src/net/HttpRequestGuard.h \
    src/net/NoOpCookieJar.h \
    src/net/DenyAllQmlNetworkFactory.h \
    src/data/ToiletRecord.h \
    src/data/Database.h \
    src/data/ToiletStore.h \
    src/data/StorageWorker.h \
    src/overpass/OverpassQuery.h \
    src/overpass/OverpassParser.h \
    src/overpass/OverpassClient.h \
    src/search/QueryPolicy.h \
    src/search/SearchController.h \
    src/search/ToiletListModel.h \
    src/search/OpeningHours.h \
    src/location/PositionService.h \
    src/map/TileProvider.h \
    src/map/MapController.h \
    src/map/TileGridModel.h \
    src/map/TileLoader.h \
    src/map/TileImageProvider.h \
    src/cover/CoverController.h

DISTFILES += \
    qml/harbour-sailtoilet.qml \
    qml/pages/MainPage.qml \
    qml/pages/DetailPage.qml \
    qml/pages/MapPage.qml \
    qml/pages/SettingsPage.qml \
    qml/pages/AboutPage.qml \
    qml/cover/CoverPage.qml \
    qml/components/ToiletDelegate.qml \
    qml/components/FactBadge.qml \
    qml/components/StatusBanner.qml \
    qml/components/BannerNotes.qml \
    qml/components/TopCutoutInset.qml \
    qml/components/RadiusHeader.qml \
    qml/components/BearingArrow.qml \
    qml/components/OpeningHoursRow.qml \
    qml/components/EmptyState.qml \
    qml/components/PositionDemand.qml \
    qml/components/MapView.qml \
    qml/components/MapTileGrid.qml \
    qml/components/MapMarkerLayer.qml \
    qml/components/MapControls.qml \
    qml/components/AttributionLabel.qml \
    qml/components/SearchOutcomeNote.qml \
    rpm/harbour-sailtoilet.spec \
    rpm/harbour-sailtoilet.changes \
    harbour-sailtoilet.desktop \
    translations/*.ts

SAILFISHAPP_ICONS = 86x86 108x108 128x128 172x172

# Ship the licence text in the app's own data directory (GPLv3 sec. 4).
licence.files = LICENSE
licence.path  = /usr/share/$${TARGET}
INSTALLS += licence

TRANSLATIONS += translations/harbour-sailtoilet.ts \
                translations/harbour-sailtoilet-es.ts \
                translations/harbour-sailtoilet-ru.ts \
                translations/harbour-sailtoilet-sv.ts

# Regenerate with:
#   lupdate src qml -ts translations/*.ts -locations none -no-obsolete
# Scan the directories, not this .pro: the .qml files are in DISTFILES,
# which lupdate ignores, so `lupdate harbour-sailtoilet.pro` drops every
# QML string.

# tests/ holds independent host-Qt qmake projects (no sailfishapp/Silica),
# not part of this build. Run them with tools/run-host-tests.sh.

# Make every object depend on this file, so a VERSION bump rebuilds
# BuildInfo.o instead of shipping a stale APP_VERSION. Must stay last: it
# reads SOURCES as it stands at include time.
REBUILD_DEPS = $$_PRO_FILE_
include(build/rebuild-deps.pri)
