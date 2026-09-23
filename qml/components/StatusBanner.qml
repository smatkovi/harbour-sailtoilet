import QtQuick 2.0
import Sailfish.Silica 1.0

// Non-modal, dismissible strip above the content: offline / cache age /
// error / backoff countdown, and the "coordinates copied" fallback message.
//
// Never a Dialog or Notification: it must not steal focus, must not leave
// the app, and must be dismissible without taking any action. Any string a
// caller passes is rendered as plain text.
Item {
    id: root

    // The hosting Page, for the display-cutout inset. Null yields no inset.
    property Item page: null

    property string message: ""
    // A secondary line qualifying `message` (e.g. that saved results are
    // shown). It does not affect `visible` or `height`: callers only set it
    // while `message` is non-empty.
    property string subMessage: ""
    property string actionText: ""
    property bool actionEnabled: true
    property bool dismissible: true

    signal actionTriggered()
    signal dismissed()

    TopCutoutInset { id: topInset; page: root.page }

    visible: message !== ""
    height: visible ? layout.height + 2 * Theme.paddingMedium + topInset.height : 0

    Rectangle {
        anchors.fill: parent
        color: Theme.rgba(Theme.highlightBackgroundColor, Theme.highlightBackgroundOpacity)
    }

    Column {
        id: layout

        anchors {
            left: parent.left
            right: parent.right
            verticalCenter: parent.verticalCenter
            verticalCenterOffset: topInset.height / 2
            leftMargin: Theme.horizontalPageMargin
            rightMargin: Theme.horizontalPageMargin
        }
        spacing: Theme.paddingSmall

        Label {
            width: parent.width
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.fontSizeSmall
            color: Theme.primaryColor
            text: root.message
        }

        // The qualifier: smaller and secondary because it explains the line
        // above. The Column grows the banner through layout.height.
        Label {
            width: parent.width
            visible: root.subMessage !== ""
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.fontSizeExtraSmall
            color: Theme.secondaryColor
            text: root.subMessage
        }

        Row {
            spacing: Theme.paddingLarge

            Button {
                visible: root.actionText !== ""
                enabled: root.actionEnabled
                preferredWidth: Theme.buttonWidthExtraSmall
                text: root.actionText
                onClicked: root.actionTriggered()
            }

            Button {
                visible: root.dismissible
                preferredWidth: Theme.buttonWidthExtraSmall
                text: qsTr("Dismiss")
                onClicked: root.dismissed()
            }
        }
    }
}
