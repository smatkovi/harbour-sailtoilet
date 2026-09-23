import QtQuick 2.0
import Sailfish.Silica 1.0
import harbour.sailtoilet 1.0

import "../components"

// A custom slippy map on the OSM standard tile layer (QtLocation is not
// usable on this platform and is imported nowhere).
//
// Tiles are fetched for the current viewport plus a one-tile ring and
// nothing else: no prefetch, no area download and no "save for offline", as
// the OSMF tile policy requires. The attribution is permanent.
Page {
    id: page

    allowedOrientations: Orientation.All

    readonly property bool manualCentre: ToiletSearch.centreMode === ToiletSearch.Manual

    // Without tiles the map shows what is cached, plus markers, plus a plain
    // statement of what is missing. NoRoute/Dns means offline; Blocked means
    // the tile host is refusing requests for a while.
    readonly property bool tilesOffline: TileLoader.lastFailureClass === TileLoader.NoRoute
                                         || TileLoader.lastFailureClass === TileLoader.Dns
    readonly property bool tilesBlocked: TileLoader.lastFailureClass === TileLoader.Blocked

    // PageStatus.Active fires on every return to this page, so centre only
    // once; otherwise returning from a DetailPage would discard the user's
    // pan, zoom and "Search here".
    property bool _centredOnce: false

    // Position demand while this page is (becoming) active.
    PositionDemand {
        who: "map"
        active: page.status === PageStatus.Active || page.status === PageStatus.Activating
    }

    // The display-cutout inset, used by the band.
    TopCutoutInset { id: topInset; page: page }

    onStatusChanged: {
        if (status === PageStatus.Active) {
            // The initial zoom comes from the controller, never a QML literal.
            if (!_centredOnce && ToiletSearch.hasCentre) {
                MapController.centerOn(ToiletSearch.centreLat, ToiletSearch.centreLon,
                                       MapController.zoomDefault)
                _centredOnce = true
            }
        } else if (status === PageStatus.Inactive) {
            // Nothing outlives the page.
            TileLoader.cancelAll()
        }
    }

    // Full-bleed map. Taps on empty map are inert: only markers respond.
    MapView {
        id: mapView

        anchors.fill: parent
        pageActive: page.status === PageStatus.Active
        onToiletClicked: pageStack.push(Qt.resolvedUrl("DetailPage.qml"), { "row": row })
    }

    // A PullDownMenu must live inside a SilicaFlickable, but a full-screen
    // one would steal every vertical drag from the map. So the pulley owns
    // only a visible band along the top edge, and drags elsewhere pan the map.
    SilicaFlickable {
        id: pulleyHost

        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
        }
        // Portrait: itemSizeLarge plus the display-cutout inset. Landscape:
        // itemSizeSmall, since itemSizeMedium would take too much of a short
        // viewport. The band stays at y = 0 so PullDownMenu's own cutout
        // handling applies exactly once.
        height: (page.isLandscape ? Theme.itemSizeSmall : Theme.itemSizeLarge) + topInset.height
        contentHeight: height
        z: 2
        // No clip: the open pulley menu must stay hit-tested below the band.

        // The map background is not ambience-controlled, so the band paints
        // its own 50 % black, like MapControls and AttributionLabel.
        Rectangle {
            anchors.fill: parent
            color: Qt.rgba(0, 0, 0, 0.5)
        }

        // The indicator that the search is not following the device. A
        // Label, never a control (the exit is the MapControls re-centre
        // button). Bound to centre mode only, never to a control's
        // visibility. One line, faded at the button's edge.
        Label {
            id: manualIndicator
            // Mode-role marker (a): the mode indicator. "manualModeExit"
            // marks (b), the label of a control that leaves manual mode.
            objectName: "manualModeIndicator"
            anchors {
                left: parent.left
                leftMargin: Theme.horizontalPageMargin
                right: buttonRow.left
                rightMargin: Theme.paddingMedium
                verticalCenter: parent.verticalCenter
                verticalCenterOffset: topInset.height / 2
            }
            visible: ToiletSearch.centreMode === ToiletSearch.Manual
            textFormat: Text.PlainText
            truncationMode: TruncationMode.Fade
            font.pixelSize: Theme.fontSizeSmall
            color: "white"
            // Names a state, with no verb. Front-loaded so truncation leaves
            // a true prefix ("Map centre"). qsTr context is the file, so this
            // and RadiusHeader's identical text are separate catalogue
            // entries.
            text: qsTr("Map centre search")
        }

        Row {
            id: buttonRow
            anchors {
                right: parent.right
                rightMargin: Theme.horizontalPageMargin
                verticalCenter: parent.verticalCenter
                verticalCenterOffset: topInset.height / 2
            }
            spacing: Theme.paddingMedium

            // The enabled binding mirrors state; C++ refuses a manual query
            // while busy or in backoff regardless. No Timer, pressAndHold,
            // autoRepeat or JS timeout on this path: a QML-side debounce
            // would be a second decider.
            Button {
                text: qsTr("Search here")
                color: "white"
                // Disabled during backoff too, so a tap is never silently
                // refused. retryPending changes on the existing minute tick.
                enabled: !ToiletSearch.busy && !ToiletSearch.retryPending
                preferredWidth: Math.min(Theme.buttonWidthSmall,
                                         (page.width - 2 * Theme.horizontalPageMargin - Theme.paddingMedium) / 2)
                // preferredWidth is only a hint in Silica, so cap it here. The
                // divisor reserves the other half of the band for the
                // indicator.
                width: Math.min(implicitWidth, preferredWidth)
                onClicked: ToiletSearch.setManualCentre(MapController.centreLat, MapController.centreLon)
            }
        }

        PullDownMenu {
            // "Search here" searches around wherever the user has panned to,
            // using the controller's centre (there is no geocoding). The
            // enabled bindings mirror state, as on the band button.
            MenuItem {
                // Disabled during backoff, as on the band button.
                enabled: !ToiletSearch.busy && !ToiletSearch.retryPending
                text: qsTr("Search here")
                onClicked: ToiletSearch.setManualCentre(MapController.centreLat, MapController.centreLon)
            }
            // Only meaningful once the search has been moved off the device
            // position.
            MenuItem {
                // Mode-role marker (b): the exit.
                objectName: "manualModeExit"
                visible: page.manualCentre
                text: qsTr("Use my position")
                onClicked: {
                    ToiletSearch.followDevice()
                    if (PositionService.hasFix)
                        MapController.centreOn(PositionService.latitude, PositionService.longitude)
                }
            }
            MenuItem {
                // Disabled during backoff, as on the band button.
                enabled: !ToiletSearch.busy && !ToiletSearch.retryPending
                text: qsTr("Refresh")
                onClicked: ToiletSearch.refresh()
            }
        }
    }

    // The outcome of the search the map started. The tile-failure labels
    // below are a separate channel and are not merged into this.
    //
    // Declared here, between pulleyHost and noMarkersLabel, on purpose: with
    // no stacking order of its own it paints and hit-tests below MapControls
    // (z: 1) and AttributionLabel (z: 3). Nothing new is anchored to the
    // page's bottom edge; this hangs off pulleyHost.bottom.
    SearchOutcomeNote {
        id: searchNote

        anchors {
            horizontalCenter: parent.horizontalCenter
            top: pulleyHost.bottom
            topMargin: Theme.paddingMedium
        }
        width: parent.width - 2 * Theme.horizontalPageMargin
        // A measured keep-out: the note can never grow far enough to reach
        // the attribution badge. Clamped at 0.
        maxHeight: Math.max(0, attribution.y - (pulleyHost.height + 2 * Theme.paddingMedium))
        // The same 50 % black as the band, MapControls and AttributionLabel.
        background: Qt.rgba(0, 0, 0, 0.5)
        textColor: "white"
        // One message at a time: a server outcome wins; otherwise the map
        // states the state it is in, rather than a bare map implying "no
        // toilets here". Total over ToiletSearch.state, with a visible
        // fallback.
        //
        // NotSearched also requires an empty result set: where markers are
        // shown, they are the message.
        //
        // MainPage's hint lines are not copied here: they send the user to
        // the map, which is where they already are.
        message: {
            // An outcome the server gave us beats every state cell. In Error
            // this is non-empty, which is why Error's arm below is silent.
            if (ToiletSearch.lastErrorText !== "")
                return ToiletSearch.lastErrorText
            switch (ToiletSearch.state) {
            case ToiletSearch.Idle:
                //: Map status while the app is starting up. Same wording as on the
                //: main page and the cover.
                return qsTr("Starting…")
            case ToiletSearch.AcquiringPosition:
                //: Map status while waiting for a location fix. Same wording as on the
                //: main page.
                return qsTr("Acquiring position…")
            case ToiletSearch.NoPosition:
                //: Map status: the device's location is not available. Same wording as
                //: on the main page and the cover.
                return qsTr("No position")
            case ToiletSearch.LoadingCache:
                //: Map status while previously saved search results are read from the
                //: device. Same wording as on the cover.
                return qsTr("Loading saved results…")
            case ToiletSearch.NotSearched:
                //: Map status: no search has been made here yet. Same wording as on the
                //: main page and the cover.
                return ToiletModel.count === 0 ? qsTr("Not searched yet") : ""
            case ToiletSearch.Querying:
                //: Map status while a search is running. Same wording as on the cover.
                return qsTr("Searching…")
            // Deliberately silent, written out rather than defaulted:
            //   Ready -- the markers are the message;
            //   Empty -- noMarkersLabel below says it;
            //   Error -- lastErrorText was returned above.
            case ToiletSearch.Ready:
            case ToiletSearch.Empty:
            case ToiletSearch.Error:
                return ""
            }
            // Unreachable while every state is enumerated. A future state
            // falls back to the controller's last error text, never a blank.
            return ToiletSearch.lastErrorText
        }
        // What the user's last "Search here" or Refresh did. A declined
        // search (fresh data already covers the area) gets a sentence that
        // persists until the next manual action, a request or a cache clear.
        // This binding reads only lastManualOutcome and decides nothing
        // itself; no timer is involved.
        //
        // These sentences must not blame the network, the server, rate
        // limits or connectivity: nothing reached the network. Refresh is
        // named only for the coverage declines, because it bypasses the
        // coverage check but not the minimum spacing between searches.
        outcomeText: {
            switch (ToiletSearch.lastManualOutcome) {
            case ToiletSearch.NoManualOutcome:
            case ToiletSearch.ManualIssued:
                return ""    // nothing was declined
            case ToiletSearch.ManualDeclinedPause:
            case ToiletSearch.ManualDeclinedBusy:
                return ""    // lastErrorText or the Querying cell already speaks
            case ToiletSearch.ManualDeclinedFloor:
                //: Shown on the map when the user asked for a search that the app skipped
                //: because the previous one was only seconds ago. Nothing was sent, so do
                //: not suggest a network, server or connection problem.
                return qsTr("No new search was made. The app waits a few seconds between searches.")
            // Both coverage reasons collapse to one sentence: the user needs
            // to know what to do, not which predicate fired. The enum keeps
            // the distinction for diagnostics.
            case ToiletSearch.ManualDeclinedCovered:
            case ToiletSearch.ManualDeclinedAnsweredRecently:
                //: Shown on the map when a requested search was skipped because results
                //: for this area were saved recently. "Refresh" is the pull-down menu
                //: item; use the same translation as that item.
                return qsTr("No new search was made. Recent results for this area are already saved. Pull down and tap Refresh to search again.")
            }
            // Unreachable while every outcome is enumerated; a future value
            // gets a sentence that is true of any decline.
            //: Shown on the map when a requested search was not made. States only
            //: that fact, with no reason.
            return qsTr("No new search was made.")
        }
        // The saved-results qualifier: only while rows are shown, and not
        // while loading the cache (which has its own sentence). count > 0
        // also keeps it exclusive with noMarkersLabel.
        savedText: (ToiletSearch.offlineResults && ToiletSearch.dataFetchedAtUtc > 0
                    && ToiletModel.count > 0
                    && ToiletSearch.state !== ToiletSearch.LoadingCache)
                   //: Map note while the markers come from saved (offline) results rather
                   //: than a fresh search.
                   ? qsTr("Showing saved results")
                   : ""
        waitText: ToiletSearch.retryWaitText
    }

    // The chain below the note (noMarkersLabel, then the tile label) has no
    // height clamp and can reach down toward the attribution badge. The badge
    // stays legible because it is declared last with the highest z (3);
    // where they meet, the tile sentence is what gets covered. Declare
    // nothing after AttributionLabel.

    // Empty state: the map is fine, the result set is not.
    Label {
        id: noMarkersLabel

        anchors {
            horizontalCenter: parent.horizontalCenter
            top: searchNote.visible ? searchNote.bottom : pulleyHost.bottom
            topMargin: Theme.paddingMedium
        }
        width: parent.width - 2 * Theme.horizontalPageMargin
        // Only on the earned condition: the server answered Empty, or the
        // filters hid every candidate. Stands down while the note makes a
        // claim (`message`), but coexists with a bare countdown.
        visible: ToiletModel.count === 0
                 && searchNote.message === ""
                 && (ToiletSearch.state === ToiletSearch.Empty
                     || (ToiletSearch.state === ToiletSearch.Ready
                         && ToiletModel.candidateCount > 0))
        horizontalAlignment: Text.AlignHCenter
        textFormat: Text.PlainText
        wrapMode: Text.WordWrap
        font.pixelSize: Theme.fontSizeSmall
        color: Theme.highlightColor
        // No "pan and tap Search here" advice: a covered tap would not
        // search, and the button is always visible anyway.
        text: qsTr("No toilets in the current results.")
    }

    // Tile offline / outage label. Anchored below the search labels so tile
    // and search failures, which can coexist, stack instead of overlapping.
    // One Label with one ternary, so its two sentences never show at once.
    // Kept out of SearchOutcomeNote, whose slots have search-driven
    // lifetimes.
    Label {
        anchors {
            horizontalCenter: parent.horizontalCenter
            top: noMarkersLabel.visible ? noMarkersLabel.bottom
               : searchNote.visible     ? searchNote.bottom
                                        : pulleyHost.bottom
            topMargin: Theme.paddingMedium
        }
        width: parent.width - 2 * Theme.horizontalPageMargin
        visible: page.tilesBlocked || page.tilesOffline
        horizontalAlignment: Text.AlignHCenter
        textFormat: Text.PlainText
        wrapMode: Text.WordWrap
        font.pixelSize: Theme.fontSizeSmall
        color: Theme.highlightColor
        // Host refusal outranks offline.
        text: page.tilesBlocked
              ? qsTr("Map tiles temporarily unavailable. Markers and saved results still work.")
              : qsTr("Map tiles unavailable offline. Markers and saved results still work.")
    }

    // Screen-fixed chrome, declared after the map so it draws on top of it.
    MapControls {
        anchors {
            right: parent.right
            bottom: parent.bottom
            margins: Theme.paddingLarge
        }
        // Literal stacking, stated here only.
        z: 1
        // In manual mode the control leaves manual mode, which needs no fix;
        // in follow mode without a fix there is nothing to do. Gating on
        // hasFix alone would strand a persisted manual mode indoors.
        recentreEnabled: ToiletSearch.centreMode === ToiletSearch.Manual || PositionService.hasFix
        onZoomInRequested: MapController.zoomIn()
        onZoomOutRequested: MapController.zoomOut()
        // One control: return the search to the device, then recentre the
        // view. Not gated on busy. No Timer, pressAndHold, autoRepeat or JS
        // timeout on this path.
        onRecentreRequested: {
            ToiletSearch.followDevice()
            if (PositionService.hasFix)
                MapController.centreOn(PositionService.latitude, PositionService.longitude)
        }
    }

    // Bottom-left, opposite the controls, so nothing covers it in either
    // orientation. Unconditional (no visible/opacity binding) and topmost:
    // declared last, with the highest z. The ODbL attribution is a legal
    // requirement. Declare nothing after this.
    AttributionLabel {
        id: attribution

        anchors {
            left: parent.left
            bottom: parent.bottom
            margins: Theme.paddingSmall
        }
        z: 3
    }
}
