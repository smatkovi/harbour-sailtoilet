import QtQuick 2.0
import Sailfish.Silica 1.0
import harbour.sailtoilet 1.0

// Ported from harbour-sailtide (qml/components/MapPinLayer.qml), MIT
// licensed, (c) 2025 the harbour-sailtide authors — CON-05 / MIT-PKG-02.
//
// The user's position plus one marker per toilet in the current (filtered)
// result set. Tapping a marker opens its detail page; taps on empty map are
// ignored, so there is no full-surface MouseArea.
//
// Lives inside MapView's scaled `layers` item because screenX/screenY return
// world-pixel coordinates, the same space as the tiles. Each marker
// counter-scales about its own tip so it keeps its on-screen size during a
// pinch while staying anchored to the map feature.
//
// Markers carry no text label: OSM names are untrusted and are shown only in
// the list and detail page as plain text.
Item {
    id: root

    signal markerClicked(int row)

    // screenX/screenY/isVisible are Q_INVOKABLE, so bindings do not depend on
    // the viewport by themselves. This counter, bumped on viewportChanged()
    // and read via the comma operator below, supplies that dependency.
    property int _viewportTick: 0

    readonly property real _counterScale: 1 / Math.max(0.05, MapController.fractionalScale)

    Connections {
        target: MapController
        onViewportChanged: root._viewportTick++
    }

    // The device position, drawn first so a toilet marker on top of it stays
    // tappable.
    Item {
        id: userDot

        visible: PositionService.hasFix
                 && (root._viewportTick, MapController.isVisible(PositionService.latitude,
                                                                 PositionService.longitude))
        width: Theme.iconSizeSmall
        height: Theme.iconSizeSmall
        transformOrigin: Item.Center
        scale: root._counterScale
        x: (root._viewportTick, MapController.screenX(PositionService.longitude) - width / 2)
        y: (root._viewportTick, MapController.screenY(PositionService.latitude) - height / 2)

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: Theme.rgba(Theme.highlightColor, PositionService.coarse ? 0.35 : 0.8)
            border.width: 2
            border.color: Theme.highlightDimmerColor
        }
    }

    Repeater {
        model: ToiletModel

        delegate: Item {
            id: marker

            readonly property bool onScreen: (root._viewportTick,
                                              MapController.isVisible(model.lat, model.lon))

            visible: onScreen
            width: Theme.iconSizeSmall
            height: Theme.iconSizeSmall
            // x/y place the marker's bottom centre on the coordinate, so the
            // counter-scale pivots there.
            transformOrigin: Item.Bottom
            scale: root._counterScale
            x: (root._viewportTick, MapController.screenX(model.lon) - width / 2)
            y: (root._viewportTick, MapController.screenY(model.lat) - height)

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                width: parent.width
                height: parent.height
                radius: width / 2
                color: Theme.highlightBackgroundColor
                border.width: 2
                border.color: Theme.primaryColor
            }

            // Touch target is at least Theme.itemSizeSmall and transparent.
            MouseArea {
                anchors.centerIn: parent
                width: Math.max(Theme.itemSizeSmall, parent.width)
                height: Math.max(Theme.itemSizeSmall, parent.height)
                onClicked: root.markerClicked(index)
            }
        }
    }
}
