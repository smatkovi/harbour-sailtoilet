import QtQuick 2.0
import Sailfish.Silica 1.0
import harbour.sailtoilet 1.0

// The evaluated open/closed status plus the raw opening_hours string.
// The raw string is untrusted OSM data, so it is rendered as plain text. It
// is shown even when it could not be parsed, so the user can read it.
Column {
    id: root

    // ToiletModel.OpenUnknown | OpenNow | ClosedNow
    property int openState: ToiletModel.OpenUnknown
    property bool hasOpeningHours: false
    // Raw tag value. Record data.
    property string rawText: ""

    spacing: Theme.paddingSmall

    Row {
        spacing: Theme.paddingSmall

        FactBadge {
            anchors.verticalCenter: parent.verticalCenter
            fontSize: Theme.fontSizeSmall
            tone: root.openState === ToiletModel.OpenNow ? tonePositive
                : root.openState === ToiletModel.ClosedNow ? toneNegative
                : toneUnknown
            label: root.openState === ToiletModel.OpenNow ? qsTr("Open now")
                 : root.openState === ToiletModel.ClosedNow ? qsTr("Closed now")
                 : qsTr("Opening hours unknown")
        }
    }

    Label {
        width: parent.width
        visible: root.hasOpeningHours && root.rawText !== ""
        // Untrusted OSM tag value.
        textFormat: Text.PlainText
        wrapMode: Text.WordWrap
        font.pixelSize: Theme.fontSizeSmall
        color: Theme.secondaryColor
        text: root.rawText
    }

    Label {
        width: parent.width
        visible: root.hasOpeningHours && root.openState === ToiletModel.OpenUnknown
        textFormat: Text.PlainText
        wrapMode: Text.WordWrap
        font.pixelSize: Theme.fontSizeExtraSmall
        color: Theme.secondaryColor
        text: qsTr("SailToilet understands only common opening-hours patterns. This one it could not evaluate, so the hours are shown exactly as they appear in OpenStreetMap.")
    }

    Label {
        width: parent.width
        visible: !root.hasOpeningHours
        textFormat: Text.PlainText
        wrapMode: Text.WordWrap
        font.pixelSize: Theme.fontSizeSmall
        color: Theme.secondaryColor
        text: qsTr("No opening hours recorded in OpenStreetMap.")
    }
}
