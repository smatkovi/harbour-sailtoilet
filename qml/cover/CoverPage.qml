import QtQuick 2.0
import Sailfish.Silica 1.0
import harbour.sailtoilet 1.0

import "../components"

// The cover reads models and nothing else.
//
// The positioning singleton is never named in qml/cover/ (a gate greps for
// it), and CoverController holds no positioning or network reference, so the
// cover cannot start a fix or a request. That is also why there is no
// refresh cover action: the foreground network gate would refuse it.
//
// ToiletSearch is read for state/offlineResults only; no method on it is
// called from here.
//
// The distance must stay readable at cover size, so it uses
// UnitFormatter.compactDistance() (at most seven characters) and is never
// elided; the name above it is truncated instead.
CoverBackground {
    id: cover

    readonly property int coverRow: CoverController.coverRow
    readonly property int visibleCount: ToiletModel.count
    readonly property int cycleCount: Math.min(5, visibleCount)

    property var record: null

    readonly property bool haveRecord: record !== null

    // Facts row drop order: higher rank survives longer.
    readonly property int _feeRank:          cover.haveRecord && cover.record.feeState !== ToiletModel.FeeUnknown ? 3 : 1
    readonly property int _wheelchairRank:   cover.haveRecord && cover.record.wheelchairState !== ToiletModel.WheelchairUnknown ? 4 : 2
    readonly property int _hoursUnknownRank: 0
    readonly property int _openAlwaysRank:   5
    // A candidate is eligible only if it has something true to say. The two
    // open variants are mutually exclusive (always-open implies parsed
    // hours), so at most three candidates exist for any record.
    readonly property bool _hoursUnknownEligible: cover.haveRecord && cover.record.openState === ToiletModel.OpenUnknown
    // Reads the invariant flag and nothing else. The strict comparison makes
    // a missing key read as absent, never shown.
    readonly property bool _openAlwaysEligible: cover.haveRecord && cover.record.alwaysOpen === true

    // Vertical budget: the top column minus the facts row, plus the facts
    // row, must fit above the bottom column. Only heights that do not depend
    // on _shown are read, so there is no binding loop.
    readonly property real _factsRowHeight: Math.max(feeBadge.height, wheelchairBadge.height,
                                                     hoursUnknownBadge.height, openAlwaysBadge.height)
    // content.anchors.topMargin returns the effective margin (it equals
    // anchors.margins here) and is read rather than a literal so the budget
    // tracks any change to the Column's margins.
    readonly property bool _factsRowFits:
        content.anchors.topMargin + nameLabel.height + distanceLabel.height + bearingRow.height
        + 3 * content.spacing + _factsRowHeight
        <= cover.height - bottomColumn.height - 2 * Theme.paddingMedium

    // Horizontal budget: content.width, badge widths, Row spacing — none depends on _shown.
    readonly property var _shown: {
        var none = { "fee": false, "wheelchair": false, "hoursUnknown": false, "openAlways": false }
        if (!cover.haveRecord || !_factsRowFits)
            return none
        var cands = [ { "key": "fee",        "rank": _feeRank,        "w": feeBadge.width },
                      { "key": "wheelchair", "rank": _wheelchairRank, "w": wheelchairBadge.width } ]
        if (_hoursUnknownEligible)
            cands.push({ "key": "hoursUnknown", "rank": _hoursUnknownRank, "w": hoursUnknownBadge.width })
        if (_openAlwaysEligible)
            cands.push({ "key": "openAlways",   "rank": _openAlwaysRank,   "w": openAlwaysBadge.width })
        cands.sort(function (a, b) { return b.rank - a.rank })      // highest rank first
        var budget = content.width, used = 0
        var kept = { "fee": false, "wheelchair": false, "hoursUnknown": false, "openAlways": false }
        for (var i = 0; i < cands.length; ++i) {
            var need = cands[i].w + (i > 0 ? factsRow.spacing : 0)
            if (used + need > budget) break                          // prefix rule: stop at the first that does not fit
            used += need
            kept[cands[i].key] = true
        }
        return kept
    }

    function reload() {
        var rec = (visibleCount > 0 && coverRow >= 0 && coverRow < visibleCount)
                  ? ToiletModel.get(coverRow)
                  : null
        record = (rec && rec.valid) ? rec : null
    }

    Component.onCompleted: reload()

    Connections {
        target: CoverController
        onCoverRowChanged: cover.reload()
    }

    Connections {
        target: ToiletModel
        onCountChanged: cover.reload()
        onDataChanged: cover.reload()
        onModelReset: cover.reload()
    }

    Connections {
        target: ToiletSearch
        onResultsChanged: cover.reload()
    }

    Column {
        id: content

        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
            margins: Theme.paddingMedium
        }
        spacing: Theme.paddingSmall
        visible: cover.haveRecord

        // Two lines, then faded. OSM tag data, so plain text, and a Label
        // rather than CoverPlaceholder.text, which has no textFormat.
        Label {
            id: nameLabel
            width: parent.width
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            truncationMode: TruncationMode.Fade
            font.pixelSize: Theme.fontSizeSmall
            color: Theme.primaryColor
            text: cover.haveRecord ? cover.record.label : ""
        }

        // Large, and never elided.
        Label {
            id: distanceLabel
            width: parent.width
            textFormat: Text.PlainText
            font.pixelSize: Theme.fontSizeLarge
            color: Theme.highlightColor
            // The same coarse-fix prefix the list and detail page show.
            text: cover.haveRecord
                  ? (UnitFormatter.formatVersion,
                     (cover.record.isCoarseDistance
                      ? qsTr("≈%1", "approximate distance from a coarse position fix")
                            .arg(UnitFormatter.compactDistance(cover.record.distanceM))
                      : UnitFormatter.compactDistance(cover.record.distanceM)))
                  : ""
        }

        Row {
            id: bearingRow
            spacing: Theme.paddingSmall

            // North-referenced: there is no compass, so this points relative
            // to north, not to the way the phone is held.
            Label {
                anchors.verticalCenter: parent.verticalCenter
                textFormat: Text.PlainText
                font.pixelSize: Theme.fontSizeSmall
                color: Theme.secondaryColor
                text: "↑"
                rotation: cover.haveRecord ? cover.record.bearingDeg : 0
            }

            Label {
                anchors.verticalCenter: parent.verticalCenter
                textFormat: Text.PlainText
                font.pixelSize: Theme.fontSizeSmall
                color: Theme.secondaryColor
                text: cover.haveRecord ? UnitFormatter.cardinal(cover.record.bearingDeg) : ""
            }
        }

        // The facts row: at most three badges, with the list's wording and
        // glyph+word rule. Four are declared because the open slot has two
        // mutually exclusive variants. cover._shown decides which are shown,
        // so the drop order is in code rather than left to layout.
        //
        // The qml/cover/ gate greps raw text, comments included: do not name
        // the clock service, its time property or clock-dependent open states
        // anywhere in this file.
        Row {
            id: factsRow
            spacing: Theme.paddingSmall
            visible: cover.haveRecord && (cover._shown.fee || cover._shown.wheelchair
                                          || cover._shown.hoursUnknown || cover._shown.openAlways)

            FactBadge {
                id: feeBadge
                anchors.verticalCenter: parent.verticalCenter
                visible: cover._shown.fee
                // Guarded on haveRecord: `record` is null in every placeholder
                // state. The literals and their disambiguation comments match
                // ToiletDelegate.qml exactly, so no new messages are created.
                tone: !cover.haveRecord ? toneUnknown
                    : cover.record.feeState === ToiletModel.FeeFree ? tonePositive
                    : cover.record.feeState === ToiletModel.FeeCharged ? toneNegative
                    : toneUnknown
                label: !cover.haveRecord ? ""
                     : cover.record.feeState === ToiletModel.FeeFree ? qsTr("Free")
                     : cover.record.feeState === ToiletModel.FeeCharged ? qsTr("Charged")
                     : qsTr("Fee", "list badge: fee is unknown")
            }
            FactBadge {
                id: wheelchairBadge
                anchors.verticalCenter: parent.verticalCenter
                visible: cover._shown.wheelchair
                // Guarded for the same reason as the fee badge above.
                tone: !cover.haveRecord ? toneUnknown
                    : cover.record.wheelchairState === ToiletModel.WheelchairYes ? tonePositive
                    : cover.record.wheelchairState === ToiletModel.WheelchairLimited ? toneCaution
                    : cover.record.wheelchairState === ToiletModel.WheelchairNo ? toneNegative
                    : toneUnknown
                label: !cover.haveRecord ? ""
                     : cover.record.wheelchairState === ToiletModel.WheelchairYes ? qsTr("Step-free")
                     : cover.record.wheelchairState === ToiletModel.WheelchairLimited ? qsTr("Limited")
                     : cover.record.wheelchairState === ToiletModel.WheelchairNo ? qsTr("Steps")
                     : qsTr("Access", "list badge: step-free access is unknown")
            }
            // Open slot, variant 1: hours unknown. A parse-time fact, so
            // independent of the clock.
            FactBadge {
                id: hoursUnknownBadge
                anchors.verticalCenter: parent.verticalCenter
                visible: cover._shown.hoursUnknown
                tone: toneUnknown
                label: qsTr("Hours", "list badge: opening hours are unknown")
            }
            // Open slot, variant 2: open at every instant. Reads the invariant
            // flag only. The literal matches ToiletDelegate.qml, which has no
            // disambiguation comment; adding one would create a new message.
            FactBadge {
                id: openAlwaysBadge
                anchors.verticalCenter: parent.verticalCenter
                visible: cover._shown.openAlways
                tone: tonePositive
                label: qsTr("Open")
            }
        }
    }

    Column {
        id: bottomColumn
        anchors {
            left: parent.left
            right: parent.right
            bottom: parent.bottom
            margins: Theme.paddingMedium
        }
        spacing: Theme.paddingSmall / 2

        // Say when what is shown is saved data.
        Label {
            width: parent.width
            visible: cover.haveRecord && ToiletSearch.offlineResults
            textFormat: Text.PlainText
            font.pixelSize: Theme.fontSizeExtraSmall
            color: Theme.secondaryColor
            text: qsTr("saved", "cover tag: results come from the device's saved data")
        }

        Label {
            width: parent.width
            visible: cover.haveRecord && cover.cycleCount > 1
            textFormat: Text.PlainText
            font.pixelSize: Theme.fontSizeExtraSmall
            color: Theme.secondaryColor
            text: qsTr("%1 of %2").arg(cover.coverRow + 1).arg(cover.cycleCount)
        }
    }

    // Placeholder for every state with nothing to show. A Label rather than
    // CoverPlaceholder, so the explicit-textFormat rule holds.
    Label {
        anchors {
            left: parent.left
            right: parent.right
            verticalCenter: parent.verticalCenter
            margins: Theme.paddingMedium
        }
        visible: !cover.haveRecord
        horizontalAlignment: Text.AlignHCenter
        textFormat: Text.PlainText
        wrapMode: Text.WordWrap
        font.pixelSize: Theme.fontSizeSmall
        color: Theme.secondaryColor
        // A total function of ToiletSearch.state. Querying and LoadingCache
        // have their own cases: the Overpass client is idle during a cache
        // read and during ingest, so its `busy` flag must not stand in for
        // a state.
        //
        // Idle, NoPosition and AcquiringPosition answer unconditionally; the
        // rest fall back to "No position yet" without a centre.
        //
        // State names only: the NoPosition reason ("Location is turned off")
        // is MainPage-only, because the cover must not reveal the device's
        // location toggle.
        text: {
            switch (ToiletSearch.state) {
            // Answered regardless of the centre.
            case ToiletSearch.Idle:
                return qsTr("Starting…")
            case ToiletSearch.NoPosition:
                return qsTr("No position")
            case ToiletSearch.AcquiringPosition:
                return qsTr("No position yet")
            // Each checks for a centre first.
            case ToiletSearch.LoadingCache:
                //: Cover status: the app has no location fix yet. Keep it short; the
                //: cover is small.
                return !ToiletSearch.hasCentre ? qsTr("No position yet")
                                               : qsTr("Loading saved results…")
            case ToiletSearch.Querying:
                return !ToiletSearch.hasCentre ? qsTr("No position yet")
                                               : qsTr("Searching…")
            case ToiletSearch.NotSearched:
                return !ToiletSearch.hasCentre ? qsTr("No position yet")
                                               : qsTr("Not searched yet")
            case ToiletSearch.Empty:
                // Empty means the server answered for this centre and radius,
                // so "No toilets found" is a fact here.
                return !ToiletSearch.hasCentre ? qsTr("No position yet")
                                               : qsTr("No toilets found")
            case ToiletSearch.Error:
                return !ToiletSearch.hasCentre ? qsTr("No position yet")
                                               : qsTr("Search failed")
            // Ready has no case: this label shows only without a record, and
            // Ready means at least one result, so it is a contract violation.
            }
            // Ready and any future state land here: a visible but harmless
            // answer that makes no claim about the result set.
            return qsTr("Starting…")
        }
    }

    // Exactly one action. A refresh would need a network request while the
    // app is not active, which the foreground network gate forbids.
    CoverActionList {
        enabled: cover.cycleCount > 1

        CoverAction {
            iconSource: "image://theme/icon-cover-next"
            onTriggered: CoverController.next()
        }
    }
}
