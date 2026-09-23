import QtQuick 2.0
import Sailfish.Silica 1.0
import harbour.sailtoilet 1.0

// Ported from harbour-sailtide (qml/components/AttributionLabel.qml), MIT
// licensed, (c) 2025 the harbour-sailtide authors — CON-05 / MIT-PKG-02.
//
// Permanently visible on the map surface and never dismissible. MapPage
// anchors it bottom-left, clear of the MapControls at bottom-right.
//
// One of the app's three Qt.openUrlExternally() call sites; the URL is a
// compile-time constant from TileProvider.h, never built from data.
//
// Two rectangles: this BackgroundItem is the touch target and is at least
// Theme.itemSizeSmall tall (it grows upward, since MapPage anchors it
// bottom + left); the `chip` Rectangle is the painted part and keeps the
// text-sized height.
//
// Silica's BackgroundItem parents children to its internal `content`, which
// fills the item, and paints its own background as the press highlight. So
// the chip is bottom-anchored with an explicit height rather than filling its
// parent, and highlightedColor is transparent so the enlarged hit area never
// paints over the map. Press feedback is the Label's highlight colour.
// No _-prefixed Silica member is read here.
BackgroundItem {
    id: root

    width: label.implicitWidth + 2 * Theme.paddingSmall
    // Floor at BackgroundItem's own implicitHeight; the label term keeps the
    // target tracking the text at any font scale.
    height: Math.max(Theme.itemSizeSmall, label.implicitHeight + Theme.paddingSmall)
    // The item's own background is the press highlight; keep it invisible.
    highlightedColor: "transparent"

    onClicked: Qt.openUrlExternally(MapController.attributionUrl)

    Rectangle {
        id: chip

        // `parent` is Silica's internal `content`, which equals the item's
        // rectangle; `root` is the grandparent and cannot be anchored to.
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        // The text-sized chip height, independent of the taller hit area.
        height: label.implicitHeight + Theme.paddingSmall
        color: Qt.rgba(0, 0, 0, 0.5)

        Label {
            id: label

            // Centred in the chip, not the item, so the text stays on its
            // background.
            anchors.centerIn: parent
            // Build-time constant, but still plain text like all app text.
            textFormat: Text.PlainText
            font.pixelSize: Theme.fontSizeExtraSmall
            color: root.highlighted ? Theme.highlightColor : "white"
            text: MapController.attributionText
        }
    }
}
