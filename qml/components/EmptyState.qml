import QtQuick 2.0
import Sailfish.Silica 1.0

// A standard Silica ViewPlaceholder plus at most one action button, so every
// empty/error state looks like one family.
//
// The root type is ViewPlaceholder itself: it positions itself relative to
// the enclosing SilicaListView/SilicaFlickable and must be a direct child of
// it. Wrapping it in an Item makes it draw over the page header.
//
// `actionText` goes to a Button label, which has no textFormat control, so
// callers pass only qsTr() literals and backend-formatted phrases, never
// OSM record text.
ViewPlaceholder {
    id: root

    // ViewPlaceholder defaults to Text.AutoText; pin it to plain text.
    textFormat: Text.PlainText

    property string actionText: ""
    property bool actionVisible: true

    signal actionTriggered()

    Button {
        // When the placeholder is enabled, Silica adds a PulleyAnimationHint
        // MouseArea as a later child at the same z, which would swallow taps
        // on this button. z: 1 keeps the button above it without reading a
        // Silica-private property. Drags still reach the list.
        z: 1

        anchors {
            horizontalCenter: parent.horizontalCenter
            top: parent.verticalCenter
            topMargin: Theme.itemSizeLarge
        }
        visible: root.enabled && root.actionText !== "" && root.actionVisible
        text: root.actionText
        onClicked: root.actionTriggered()
    }
}
