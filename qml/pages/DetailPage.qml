import QtQuick 2.0
import Sailfish.Silica 1.0
import harbour.sailtoilet 1.0

import "../components"

// Everything on this page comes from the local model, so it works with no
// network at all. Nothing here makes a request.
//
// OSM data is untrusted (anyone can edit it), so every OSM-derived string is
// rendered by a Label with textFormat: Text.PlainText. The toilet's name is a
// Label in the body, not PageHeader.title, because PageHeader has no
// textFormat.
Page {
    id: page

    // A map-centre search with a known device position shows TWO distances:
    // from you first, then from the map centre the list is sorted by.
    // Without a device position only the map-centre distance exists.
    readonly property bool showDeviceDistance:
        haveRecord && ToiletSearch.distancesFromMapCentre && record.hasDeviceDistance

    // The first distance line is measured from something other than the
    // device's live position: the map centre (no device position known), or
    // the last known fix when positioning is not Fixed. The caveat below is
    // shown whenever this holds.
    readonly property bool distanceIsNotFromLiveFix:
        (ToiletSearch.distancesFromMapCentre && !showDeviceDistance)
        || PositionService.state !== PositionService.Fixed

    allowedOrientations: Orientation.All

    // Set by the pusher (list row or map marker).
    property int row: -1

    // The row's stable identity. Rows move when the list re-sorts and vanish
    // when the cache is cleared, so the page follows (osmType, osmId) rather
    // than the index it was pushed with.
    property string osmType: ""
    property var osmId: 0

    property var record: null
    readonly property bool haveRecord: record !== null

    // In-app fallback message.
    property string localMessage: ""

    function reload() {
        if (osmType !== "") {
            var found = ToiletModel.rowFor(osmType, osmId)
            if (found >= 0)
                row = found
            else
                row = -1
        }

        var rec = row >= 0 ? ToiletModel.get(row) : null
        if (rec && rec.valid) {
            record = rec
            if (osmType === "") {
                osmType = rec.osmType
                osmId = rec.osmId
            }
        } else {
            record = null
        }
    }

    // The one hand-off point of this page. The only possible argument is
    // UnitFormatter.geoUri() output: numeric-only, empty unless both
    // coordinates are valid. Nothing derived from a tag can reach a URL.
    function openLocation(uri) {
        if (!haveRecord || uri === "")
            return
        if (!Qt.openUrlExternally(uri)) {
            // No handler: copy instead and say so, without leaving the page.
            copyCoordinates()
            page.localMessage = qsTr("No map app can open locations — coordinates copied")
        }
    }

    function copyCoordinates() {
        if (!haveRecord)
            return
        // The clipboard is written only here, only from the record's
        // coordinates and only on an explicit user action. Never the device
        // position.
        Clipboard.text = UnitFormatter.coordinates(record.lat, record.lon)
    }

    Component.onCompleted: reload()

    // Live distance and bearing need a fix; demand is held while this page
    // is (becoming) active.
    PositionDemand {
        who: "detail"
        active: page.status === PageStatus.Active || page.status === PageStatus.Activating
    }

    // The model recomputes distance/bearing on every fix and open/closed on
    // every clock tick; both arrive as dataChanged, keeping this page live.
    Connections {
        target: ToiletModel
        onDataChanged: page.reload()
        onModelReset: page.reload()
        onCountChanged: page.reload()
    }

    Connections {
        target: ClockService
        onNowUtcChanged: page.reload()
    }

    StatusBanner {
        id: banner

        page: page
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
        }
        message: page.localMessage
        onDismissed: page.localMessage = ""
    }

    SilicaFlickable {
        id: flickable

        anchors {
            top: banner.bottom
            left: parent.left
            right: parent.right
            bottom: parent.bottom
        }
        contentHeight: column.height + Theme.paddingLarge
        clip: true

        PullDownMenu {
            // geo: needs an app that registers for it (e.g. Pure Maps from
            // Chum; the Store build does not), and SailfishOS reports a
            // missing handler itself, after openUrlExternally has returned
            // true. Copy coordinates is the item that always works.
            MenuItem {
                enabled: page.haveRecord
                         && UnitFormatter.geoUri(page.record.lat, page.record.lon) !== ""
                text: qsTr("Open in map app")
                onClicked: page.openLocation(UnitFormatter.geoUri(page.record.lat, page.record.lon))
            }
            MenuItem {
                enabled: page.haveRecord
                text: qsTr("Copy coordinates")
                onClicked: page.copyCoordinates()
            }
        }

        VerticalScrollDecorator { }

        Column {
            id: column

            width: page.width
            spacing: Theme.paddingMedium

            PageHeader {
                // Deliberately generic: the toilet's own name is rendered
                // below as plain text.
                title: qsTr("Toilet")
            }

            // The row can disappear while this page is open (cache cleared,
            // results replaced). The page stays navigable.
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                visible: !page.haveRecord
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                color: Theme.secondaryColor
                text: qsTr("This entry is no longer available. It may have been removed from OpenStreetMap, or the saved results were cleared.")
            }

            // ---- Name -------------------------------------------------
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                visible: page.haveRecord
                // Untrusted OSM `name` (or the model's operator/"Public
                // toilet" fallback).
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontSizeLarge
                color: Theme.highlightColor
                text: page.haveRecord ? page.record.label : ""
            }

            // ---- Distance and bearing (live) --------------------------
            Row {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                visible: page.haveRecord
                spacing: Theme.paddingMedium

                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    color: Theme.primaryColor
                    text: {
                        if (!page.haveRecord)
                            return ""
                        var d = (UnitFormatter.formatVersion,
                                 UnitFormatter.distance(page.showDeviceDistance
                                                        ? page.record.deviceDistanceM
                                                        : page.record.distanceM))
                        var coarse = page.showDeviceDistance
                                     ? page.record.isCoarseDeviceDistance
                                     : page.record.isCoarseDistance
                        return coarse
                               ? qsTr("≈%1", "approximate distance from a coarse position fix").arg(d)
                               : d
                    }
                }

                BearingArrow {
                    anchors.verticalCenter: parent.verticalCenter
                    glyphSize: Theme.fontSizeMedium
                    bearingDeg: !page.haveRecord ? 0
                                : page.showDeviceDistance ? page.record.deviceBearingDeg
                                : page.record.bearingDeg
                    arrowColor: Theme.primaryColor
                }

                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    color: Theme.secondaryColor
                    // There is no compass: the direction is measured from
                    // north, not from how the phone is held. In manual centre
                    // mode it is measured from the searched map centre, so
                    // "of you" would be wrong.
                    text: !page.haveRecord
                          ? ""
                          : page.showDeviceDistance
                            ? qsTr("%1 of you (north-referenced)")
                              .arg(UnitFormatter.cardinal(page.record.deviceBearingDeg))
                          : ToiletSearch.distancesFromMapCentre
                            ? qsTr("%1 of the map centre (north-referenced)")
                              .arg(UnitFormatter.cardinal(page.record.bearingDeg))
                            : qsTr("%1 of you (north-referenced)")
                              .arg(UnitFormatter.cardinal(page.record.bearingDeg))
                }
            }

            // Map-centre searches with a device position: the second line is
            // the distance from the map centre, which is what the list is
            // sorted by.
            Row {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                visible: page.showDeviceDistance
                spacing: Theme.paddingMedium

                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    color: Theme.secondaryColor
                    text: page.showDeviceDistance
                          ? (UnitFormatter.formatVersion,
                             UnitFormatter.distance(page.record.distanceM))
                          : ""
                }

                BearingArrow {
                    anchors.verticalCenter: parent.verticalCenter
                    glyphSize: Theme.fontSizeSmall
                    bearingDeg: page.showDeviceDistance ? page.record.bearingDeg : 0
                    arrowColor: Theme.secondaryColor
                }

                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    color: Theme.secondaryColor
                    text: page.showDeviceDistance
                          ? qsTr("%1 of the map centre (north-referenced)")
                            .arg(UnitFormatter.cardinal(page.record.bearingDeg))
                          : ""
                }
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                visible: page.haveRecord && page.distanceIsNotFromLiveFix
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryColor
                text: ToiletSearch.distancesFromMapCentre && !page.showDeviceDistance
                      ? qsTr("Distance and direction are from the map centre you searched, not from your position.")
                      : page.showDeviceDistance
                        ? qsTr("Distance from you is from the last known position.")
                        : qsTr("Distance and direction are from the last known position.")
            }

            // ---- Opening hours -----------------------------------------
            SectionHeader {
                visible: page.haveRecord
                text: qsTr("Opening hours")
            }

            OpeningHoursRow {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                visible: page.haveRecord
                openState: page.haveRecord ? page.record.openState : ToiletModel.OpenUnknown
                hasOpeningHours: page.haveRecord && page.record.hasOpeningHours
                rawText: page.haveRecord && page.record.openingHours ? page.record.openingHours : ""
            }

            // ---- Facts ------------------------------------------------
            SectionHeader {
                visible: page.haveRecord
                text: qsTr("Facilities and access")
            }

            // Sits with the accessibility and opening-hours facts, where the
            // person who depends on them will read it.
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                visible: page.haveRecord
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryColor
                text: qsTr("Verify before relying on this. These details come from OpenStreetMap volunteers, may be out of date or wrong, and are not checked by anyone. Where step-free access or opening times matter to you, confirm them another way.")
            }

            Flow {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                visible: page.haveRecord
                spacing: Theme.paddingSmall

                FactBadge {
                    fontSize: Theme.fontSizeSmall
                    tone: !page.haveRecord ? toneUnknown
                        : page.record.feeState === ToiletModel.FeeFree ? tonePositive
                        : page.record.feeState === ToiletModel.FeeCharged ? toneNegative
                        : toneUnknown
                    label: !page.haveRecord ? qsTr("Fee unknown")
                         : page.record.feeState === ToiletModel.FeeFree ? qsTr("Free to use")
                         : page.record.feeState === ToiletModel.FeeCharged ? qsTr("Charged")
                         : qsTr("Fee unknown")
                }

                FactBadge {
                    fontSize: Theme.fontSizeSmall
                    tone: !page.haveRecord ? toneUnknown
                        : page.record.wheelchairState === ToiletModel.WheelchairYes ? tonePositive
                        : page.record.wheelchairState === ToiletModel.WheelchairLimited ? toneCaution
                        : page.record.wheelchairState === ToiletModel.WheelchairNo ? toneNegative
                        : toneUnknown
                    label: !page.haveRecord ? qsTr("Step-free access unknown")
                         : page.record.wheelchairState === ToiletModel.WheelchairYes ? qsTr("Step-free access")
                         : page.record.wheelchairState === ToiletModel.WheelchairLimited ? qsTr("Limited step-free access")
                         : page.record.wheelchairState === ToiletModel.WheelchairNo ? qsTr("No step-free access")
                         : qsTr("Step-free access unknown")
                }

                FactBadge {
                    fontSize: Theme.fontSizeSmall
                    tone: !page.haveRecord ? toneUnknown
                        : page.record.changingTableState === ToiletModel.TriYes ? tonePositive
                        : page.record.changingTableState === ToiletModel.TriNo ? toneNegative
                        : toneUnknown
                    label: !page.haveRecord ? qsTr("Changing table unknown")
                         : page.record.changingTableState === ToiletModel.TriYes ? qsTr("Changing table")
                         : page.record.changingTableState === ToiletModel.TriNo ? qsTr("No changing table")
                         : qsTr("Changing table unknown")
                }

                FactBadge {
                    fontSize: Theme.fontSizeSmall
                    tone: !page.haveRecord ? toneUnknown
                        : page.record.unisexState === ToiletModel.TriYes ? tonePositive
                        : page.record.unisexState === ToiletModel.TriNo ? toneNegative
                        : toneUnknown
                    label: !page.haveRecord ? qsTr("Unisex unknown")
                         : page.record.unisexState === ToiletModel.TriYes ? qsTr("Unisex")
                         : page.record.unisexState === ToiletModel.TriNo ? qsTr("Not unisex")
                         : qsTr("Unisex unknown")
                }
            }

            // Tag values shown verbatim when present and omitted when absent.
            // The caption is a separate translated Label, so no sentence is
            // assembled from fragments.
            Repeater {
                model: page.haveRecord
                       ? [
                           { "caption": qsTr("Charge"), "value": page.record.charge },
                           { "caption": qsTr("Access"), "value": page.record.access },
                           { "caption": qsTr("Men"), "value": page.record.male },
                           { "caption": qsTr("Women"), "value": page.record.female },
                           { "caption": qsTr("Waste disposal"), "value": page.record.disposal },
                           { "caption": qsTr("Level in the building"), "value": page.record.level },
                           { "caption": qsTr("Operated by"), "value": page.record.operatorName },
                           { "caption": qsTr("Description"), "value": page.record.description },
                           { "caption": qsTr("Last checked by a mapper"), "value": page.record.checkDate }
                         ]
                       : []

                delegate: Column {
                    x: Theme.horizontalPageMargin
                    width: page.width - 2 * Theme.horizontalPageMargin
                    visible: modelData.value !== undefined && modelData.value !== ""
                    spacing: 0

                    Label {
                        width: parent.width
                        textFormat: Text.PlainText
                        font.pixelSize: Theme.fontSizeExtraSmall
                        color: Theme.secondaryColor
                        // A qsTr() literal supplied above.
                        text: modelData.caption
                    }

                    Label {
                        width: parent.width
                        // Untrusted OSM tag value.
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        color: Theme.primaryColor
                        text: modelData.value !== undefined ? modelData.value : ""
                    }
                }
            }

            // ---- Provenance ------------------------------------------
            SectionHeader {
                visible: page.haveRecord
                text: qsTr("Source")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                visible: page.haveRecord
                // Element type and id come from the record. QML's String.arg()
                // takes one argument, so they are joined first and substituted
                // once: no .arg() may follow record text, or a "%1" in it would
                // be filled by the next substitution.
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontSizeSmall
                color: Theme.secondaryColor
                text: page.haveRecord
                      ? qsTr("OSM %1", "OSM element type and id, e.g. node/123456")
                        .arg(page.record.osmType + "/" + page.record.osmId)
                      : ""
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                visible: page.haveRecord && page.record.fetchedAtUtc > 0
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontSizeSmall
                color: Theme.secondaryColor
                text: page.haveRecord && page.record.fetchedAtUtc > 0
                      ? qsTr("Saved on this device %1")
                        .arg(UnitFormatter.age(page.record.fetchedAtUtc, ClockService.nowUtc))
                      : ""
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                visible: page.haveRecord
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryColor
                text: qsTr("Saved results are kept for up to 7 days and can be cleared in Settings.")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                visible: page.haveRecord
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryColor
                text: qsTr("Map data © OpenStreetMap contributors, licensed under the ODbL.")
            }
        }
    }
}
