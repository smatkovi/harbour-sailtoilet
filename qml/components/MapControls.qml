import QtQuick 2.0
import Sailfish.Silica 1.0
import harbour.sailtoilet 1.0

// Ported from harbour-sailtide (qml/components/{MapControls,MapControlButton}
// .qml), MIT licensed, (c) 2025 the harbour-sailtide authors — CON-05 /
// MIT-PKG-02.
//
// Re-centre plus zoom ± (pan/pinch live in MapView). Every touch target is
// Theme.itemSizeMedium.
//
// Each button has its own dark scrim and a white glyph: theme icons take the
// ambience colour, and a pale glyph is nearly invisible over an OSM map,
// whose background the app does not control.
Column {
    id: root

    property bool recentreEnabled: true

    signal zoomInRequested()
    signal zoomOutRequested()
    signal recentreRequested()

    spacing: Theme.paddingSmall

    Item {
        width: Theme.itemSizeMedium
        height: Theme.itemSizeMedium

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: Qt.rgba(0, 0, 0, 0.5)
            // A hairline edge so the control still has a shape against a
            // very dark patch of map.
            border.color: Qt.rgba(1, 1, 1, 0.25)
            border.width: 1
            opacity: zoomInButton.enabled ? 1.0 : 0.4
        }

        IconButton {
            id: zoomInButton

            anchors.fill: parent
            enabled: MapController.zoom < MapController.zoomMax
            icon.source: "image://theme/icon-m-add"
            icon.color: pressed ? Theme.highlightColor : "white"
            onClicked: root.zoomInRequested()
        }
    }

    Item {
        width: Theme.itemSizeMedium
        height: Theme.itemSizeMedium

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: Qt.rgba(0, 0, 0, 0.5)
            border.color: Qt.rgba(1, 1, 1, 0.25)
            border.width: 1
            opacity: zoomOutButton.enabled ? 1.0 : 0.4
        }

        IconButton {
            id: zoomOutButton

            anchors.fill: parent
            enabled: MapController.zoom > MapController.zoomMin
            icon.source: "image://theme/icon-m-remove"
            icon.color: pressed ? Theme.highlightColor : "white"
            onClicked: root.zoomOutRequested()
        }
    }

    Item {
        width: Theme.itemSizeMedium
        height: Theme.itemSizeMedium

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: Qt.rgba(0, 0, 0, 0.5)
            border.color: Qt.rgba(1, 1, 1, 0.25)
            border.width: 1
            opacity: recentreButton.enabled ? 1.0 : 0.4
        }

        IconButton {
            id: recentreButton

            anchors.fill: parent
            // The page already holds position demand while active and
            // decides what a recentre means; this only signals up.
            enabled: root.recentreEnabled
            icon.source: "image://theme/icon-m-location"
            icon.color: pressed ? Theme.highlightColor : "white"
            onClicked: root.recentreRequested()
        }
    }
}
