import QtQuick 2.0
import Sailfish.Silica 1.0
import harbour.sailtoilet 1.0

// List header, two rows.
//
// Row 1: the search radius, the active-filter count and the busy state when
// rows are already on screen. Tapping it opens SettingsPage.
//
// Row 2: shown in manual centre mode, which is persisted and so outlives the
// session. The row both indicates the mode and exits it.
//
// The component calls no backend method itself: it signals up and the page
// wires the action.
Column {
    id: root

    signal filtersRequested()
    signal followDeviceRequested()

    width: parent ? parent.width : 0

    BackgroundItem {
        id: summaryRow

        width: parent.width
        height: Math.max(Theme.itemSizeMedium, summaryColumn.height + 2 * Theme.paddingMedium)

        onClicked: root.filtersRequested()

        Column {
            id: summaryColumn

            anchors {
                left: parent.left
                right: busy.left
                verticalCenter: parent.verticalCenter
                leftMargin: Theme.horizontalPageMargin
                rightMargin: Theme.paddingMedium
            }
            spacing: Theme.paddingSmall / 2

            Label {
                width: parent.width
                textFormat: Text.PlainText
                truncationMode: TruncationMode.Fade
                color: summaryRow.highlighted ? Theme.highlightColor : Theme.primaryColor
                // Reading formatVersion re-evaluates this when units change.
                text: (UnitFormatter.formatVersion,
                       qsTr("Within %1").arg(UnitFormatter.distance(ToiletSearch.radiusMetres)))
            }

            Label {
                width: parent.width
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: summaryRow.highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
                text: ToiletModel.activeFilterCount > 0
                      ? qsTr("%n filter(s) active", "", ToiletModel.activeFilterCount)
                      : qsTr("No filters — tap to filter")
            }
        }

        BusyIndicator {
            id: busy

            anchors {
                right: parent.right
                rightMargin: Theme.horizontalPageMargin
                verticalCenter: parent.verticalCenter
            }
            size: BusyIndicatorSize.Small
            running: ToiletSearch.busy
        }
    }

    // Shown alongside the filter line, not instead of it. Not gated on busy:
    // followDevice() is idempotent.
    BackgroundItem {
        id: manualRow

        width: parent.width
        visible: ToiletSearch.centreMode === ToiletSearch.Manual
        // A full-row touch target, never text height.
        height: visible ? Math.max(Theme.itemSizeSmall, manualColumn.height + 2 * Theme.paddingSmall) : 0

        onClicked: root.followDeviceRequested()

        Column {
            id: manualColumn

            anchors {
                left: parent.left
                right: locationIcon.left
                verticalCenter: parent.verticalCenter
                leftMargin: Theme.horizontalPageMargin
                rightMargin: Theme.paddingMedium
            }
            spacing: Theme.paddingSmall / 2

            // The indicator names a state, with no verb. qsTr context is the
            // file, so this and the map band's identical text are separate
            // catalogue entries.
            Label {
                // Mode-role marker (a): the mode indicator. The row fuses
                // indicator and exit, so the role is marked explicitly.
                objectName: "manualModeIndicator"
                width: parent.width
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: manualRow.highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
                text: qsTr("Map centre search")
            }

            // The action: the same words as the map band button and the
            // pulley item.
            Label {
                // Mode-role marker (b): the exit.
                objectName: "manualModeExit"
                width: parent.width
                textFormat: Text.PlainText
                truncationMode: TruncationMode.Fade
                font.pixelSize: Theme.fontSizeSmall
                color: manualRow.highlighted ? Theme.highlightColor : Theme.primaryColor
                text: qsTr("Use my position")
            }
        }

        // Same literal theme glyph as MapControls' re-centre. A Silica Icon,
        // so it picks up the row's press highlight.
        Icon {
            id: locationIcon

            source: "image://theme/icon-m-location"
            highlighted: manualRow.highlighted
            anchors {
                right: parent.right
                rightMargin: Theme.horizontalPageMargin
                verticalCenter: parent.verticalCenter
            }
        }
    }
}
