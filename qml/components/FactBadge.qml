import QtQuick 2.0
import Sailfish.Silica 1.0

// One at-a-glance fact (fee / wheelchair / changing table / open now / …).
//
// Information is never carried by colour alone: every badge shows a glyph
// and a short word, and the tones also differ in shape:
//
//   Positive : filled panel, "✓"
//   Negative : outlined panel, "✗"
//   Caution  : outlined panel, "!"           (e.g. wheelchair = limited)
//   Unknown  : hairline panel at reduced opacity, "?"
//              (deliberately not the negative glyph or shape)
//
// Glyphs are text rather than theme icons so they scale with the system font
// size and cannot go missing from a device's icon set.
Item {
    id: root

    // Plain ints rather than an enum, which would need a qmldir.
    readonly property int toneUnknown: 0
    readonly property int tonePositive: 1
    readonly property int toneNegative: 2
    readonly property int toneCaution: 3

    property int tone: toneUnknown

    // Always a qsTr() literal from the caller, never record data; the Label
    // still sets textFormat explicitly.
    property string label: ""

    property real fontSize: Theme.fontSizeExtraSmall

    readonly property string glyph: tone === tonePositive ? "✓"
                                  : tone === toneNegative ? "✗"
                                  : tone === toneCaution ? "!"
                                  : "?"

    readonly property color _accent: tone === tonePositive ? Theme.highlightColor
                                   : tone === toneNegative ? Theme.primaryColor
                                   : tone === toneCaution ? Theme.highlightColor
                                   : Theme.secondaryColor

    width: panel.width
    height: panel.height

    Rectangle {
        id: panel

        width: content.width + 2 * Theme.paddingSmall
        height: content.height + Theme.paddingSmall
        radius: Theme.paddingSmall
        color: root.tone === root.tonePositive
               ? Theme.rgba(Theme.highlightBackgroundColor, Theme.highlightBackgroundOpacity)
               : "transparent"
        border.width: root.tone === root.tonePositive ? 0 : 1
        border.color: root.tone === root.toneUnknown
                      ? Theme.rgba(Theme.secondaryColor, 0.4)
                      : Theme.rgba(root._accent, 0.6)
        opacity: root.tone === root.toneUnknown ? 0.7 : 1.0

        Row {
            id: content
            anchors.centerIn: parent
            spacing: Theme.paddingSmall / 2

            Label {
                textFormat: Text.PlainText
                font.pixelSize: root.fontSize
                color: root._accent
                text: root.glyph
            }

            Label {
                textFormat: Text.PlainText
                font.pixelSize: root.fontSize
                color: root.tone === root.toneUnknown ? Theme.secondaryColor : Theme.primaryColor
                text: root.label
            }
        }
    }
}
