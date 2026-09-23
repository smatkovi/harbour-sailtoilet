import QtQuick 2.0
import Sailfish.Silica 1.0
import harbour.sailtoilet 1.0

// One row of the main list.
//
//   row 1: label (elided) ................................ distance
//   row 2: ↑ NE   [✓ Free]  [✓ Step-free]  [? Hours]
//
// `label` is OSM tag data, so it is rendered as plain text. Badge wording is
// terse here and spelled out in full on the detail page.
ListItem {
    id: root

    // Explicit so nothing in the delegate resolves `index` through an
    // ambiguous scope.
    property int row: index

    signal toiletClicked(int row)

    contentHeight: Theme.itemSizeLarge
    width: parent ? parent.width : 0

    onClicked: root.toiletClicked(root.row)

    Column {
        anchors {
            left: parent.left
            right: parent.right
            verticalCenter: parent.verticalCenter
            leftMargin: Theme.horizontalPageMargin
            rightMargin: Theme.horizontalPageMargin
        }
        spacing: Theme.paddingSmall / 2

        Item {
            width: parent.width
            height: nameLabel.height

            Label {
                id: nameLabel

                anchors {
                    left: parent.left
                    right: distanceLabel.left
                    rightMargin: Theme.paddingMedium
                }
                // Untrusted OSM `name`/`operator` fallback chain.
                textFormat: Text.PlainText
                truncationMode: TruncationMode.Fade
                color: root.highlighted ? Theme.highlightColor : Theme.primaryColor
                text: model.label
            }

            Label {
                id: distanceLabel

                anchors.right: parent.right
                // Fixed width, so distances line up down the list and a long
                // name can never push the distance off the row.
                width: Theme.itemSizeSmall
                horizontalAlignment: Text.AlignRight
                textFormat: Text.PlainText
                truncationMode: TruncationMode.Fade
                color: root.highlighted ? Theme.highlightColor : Theme.primaryColor
                // formatVersion is read so every distance re-evaluates when
                // the user switches metric/imperial.
                text: {
                    var d = (UnitFormatter.formatVersion,
                             UnitFormatter.distance(model.distanceM))
                    return model.isCoarseDistance
                           ? qsTr("≈%1", "approximate distance from a coarse position fix").arg(d)
                           : d
                }
            }
        }

        // Clipped: at the largest font setting the bearing plus three badges
        // can exceed a portrait row; the detail page shows the same facts.
        Item {
            width: parent.width
            height: badgeRow.height
            clip: true

            Row {
                id: badgeRow

                spacing: Theme.paddingSmall

                BearingArrow {
                    anchors.verticalCenter: parent.verticalCenter
                    bearingDeg: model.bearingDeg
                    arrowColor: root.highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
                }

                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    font.pixelSize: Theme.fontSizeExtraSmall
                    color: root.highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
                    text: UnitFormatter.cardinal(model.bearingDeg)
                }

                FactBadge {
                    anchors.verticalCenter: parent.verticalCenter
                    tone: model.feeState === ToiletModel.FeeFree ? tonePositive
                        : model.feeState === ToiletModel.FeeCharged ? toneNegative
                        : toneUnknown
                    label: model.feeState === ToiletModel.FeeFree ? qsTr("Free")
                         : model.feeState === ToiletModel.FeeCharged ? qsTr("Charged")
                         : qsTr("Fee", "list badge: fee is unknown")
                }

                FactBadge {
                    anchors.verticalCenter: parent.verticalCenter
                    tone: model.wheelchairState === ToiletModel.WheelchairYes ? tonePositive
                        : model.wheelchairState === ToiletModel.WheelchairLimited ? toneCaution
                        : model.wheelchairState === ToiletModel.WheelchairNo ? toneNegative
                        : toneUnknown
                    label: model.wheelchairState === ToiletModel.WheelchairYes ? qsTr("Step-free")
                         : model.wheelchairState === ToiletModel.WheelchairLimited ? qsTr("Limited")
                         : model.wheelchairState === ToiletModel.WheelchairNo ? qsTr("Steps")
                         : qsTr("Access", "list badge: step-free access is unknown")
                }

                FactBadge {
                    anchors.verticalCenter: parent.verticalCenter
                    tone: model.openState === ToiletModel.OpenNow ? tonePositive
                        : model.openState === ToiletModel.ClosedNow ? toneNegative
                        : toneUnknown
                    label: model.openState === ToiletModel.OpenNow ? qsTr("Open")
                         : model.openState === ToiletModel.ClosedNow ? qsTr("Closed")
                         : qsTr("Hours", "list badge: opening hours are unknown")
                }
            }
        }
    }
}
