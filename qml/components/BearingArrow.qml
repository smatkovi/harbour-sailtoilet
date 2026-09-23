import QtQuick 2.0
import Sailfish.Silica 1.0

// North-referenced direction indicator. The app has no compass, so the
// arrow is relative to north-up, not to how the device is held.
// A rotated glyph rather than an image so it scales with the font size.
Item {
    id: root

    property real bearingDeg: 0
    property color arrowColor: Theme.secondaryColor
    property real glyphSize: Theme.fontSizeSmall

    width: glyphSize
    height: glyphSize

    Label {
        anchors.centerIn: parent
        textFormat: Text.PlainText
        font.pixelSize: root.glyphSize
        color: root.arrowColor
        text: "↑"
        rotation: root.bearingDeg
    }
}
