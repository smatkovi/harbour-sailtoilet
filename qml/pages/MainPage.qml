import QtQuick 2.0
import Sailfish.Silica 1.0
import harbour.sailtoilet 1.0

import "../components"

// The primary surface: the app must be fully usable without the map.
//
// States:
//   Loading  — acquiring a position (the page stays interactive), or a
//              cache read/query with no rows yet
//   Empty    — nothing in the radius, or nothing matching the filters; two
//              different states with two different actions
//   Error    — a dismissible StatusBanner above the list, plus a placeholder
//              when there is also nothing to show
//   Populated— ToiletDelegate rows, with the "saved results" banner when the
//              data is cache-only
Page {
    id: page

    // Silica does not inherit this from ApplicationWindow: the per-page
    // value is what reaches the window manager.
    allowedOrientations: Orientation.All

    // The coordinates-copied fallback and any locally raised note. Backend
    // errors come from ToiletSearch.lastErrorText instead.
    property string localMessage: ""

    readonly property int rowCount: ToiletModel.count
    readonly property bool hasRows: rowCount > 0

    // Backoff: the remaining time comes only from ToiletSearch.retryWaitText,
    // rendered verbatim; this page derives nothing from a deadline.

    readonly property int nextRadius: ToiletSearch.radiusMetres < 1000 ? 1000
                                    : ToiletSearch.radiusMetres < 2000 ? 2000
                                    : 5000
    readonly property bool canWiden: ToiletSearch.radiusMetres < 5000

    // Exactly one placeholder per state. Silica draws every enabled
    // ViewPlaceholder, so two enabled at once would stack; each EmptyState
    // below is enabled by a single comparison against this value. An
    // unhandled future state maps to kUnmapped, which is drawn rather than
    // leaving a blank screen.
    readonly property int kNone: 0
    readonly property int kStarting: 1
    readonly property int kAcquiring: 2
    readonly property int kNoPosition: 3
    readonly property int kSearching: 4
    readonly property int kEmptyRadius: 5
    readonly property int kEmptyFilters: 6
    readonly property int kNotSearched: 7
    readonly property int kError: 8
    readonly property int kUnmapped: 9

    readonly property int placeholderKind: {
        // Rows on screen: the list is the content, whatever the state; an
        // error with rows is the banner's job.
        if (hasRows)
            return kNone
        switch (ToiletSearch.state) {
        case ToiletSearch.Idle:
            return kStarting
        case ToiletSearch.AcquiringPosition:
            return kAcquiring
        case ToiletSearch.NoPosition:
            return kNoPosition
        case ToiletSearch.LoadingCache:
        case ToiletSearch.Querying:
            return kSearching
        case ToiletSearch.Ready:
            // Candidates exist but the filters removed them all. Ready with
            // zero candidates breaks the backend's contract, so it goes to
            // the visible kUnmapped instead of a blank list.
            return ToiletModel.candidateCount > 0 ? kEmptyFilters : kUnmapped
        case ToiletSearch.Empty:
            // The server has answered for this centre and radius, so
            // "No toilets within X" is a fact, not a guess.
            return kEmptyRadius
        case ToiletSearch.NotSearched:
            return kNotSearched
        case ToiletSearch.Error:
            return kError
        default:
            return kUnmapped
        }
    }

    // Position demand while this page is active or activating.
    PositionDemand {
        who: "main"
        active: page.status === PageStatus.Active || page.status === PageStatus.Activating
    }

    // Priority order and dismissal live in BannerNotes; this page only binds
    // the sources.
    BannerNotes {
        id: notes
        localText:         page.localMessage
        errorText:         ToiletSearch.lastErrorText
        resetCount:        ToiletSearch.storageResetCount
        resetText:         qsTr("Saved results were reset")
        savedActive:       ToiletSearch.offlineResults && ToiletSearch.dataFetchedAtUtc > 0
        savedFetchedAtUtc: ToiletSearch.dataFetchedAtUtc
        savedText:         qsTr("Showing saved results, updated %1")
                               .arg(UnitFormatter.age(ToiletSearch.dataFetchedAtUtc, ClockService.nowUtc))
    }

    StatusBanner {
        id: banner

        page: page
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
        }
        message: notes.text
        // The saved-results qualifier under an error, only while rows are on
        // screen. The "error" guard keeps it exclusive with the saved note
        // itself, so the sentence never appears twice; dismissing the error
        // lets BannerNotes fall through to the full saved note.
        subMessage: notes.currentKind === "error" && page.hasRows
                    && ToiletSearch.offlineResults && ToiletSearch.dataFetchedAtUtc > 0
                    ? notes.savedText : ""
        // The wait is the controller's string, rendered verbatim.
        actionText: page.localMessage !== "" ? ""
                  : ToiletSearch.retryWaitText !== "" ? ToiletSearch.retryWaitText
                  : qsTr("Retry")
        actionEnabled: !ToiletSearch.retryPending && !ToiletSearch.busy
        onActionTriggered: ToiletSearch.refresh()
        onDismissed: {
            var kind = notes.dismissCurrent()
            if (kind === "local")
                page.localMessage = ""          // clear the source
            else if (kind === "error")
                ToiletSearch.dismissError()     // clear the source
        }
    }

    SilicaListView {
        id: listView

        anchors {
            top: banner.bottom
            left: parent.left
            right: parent.right
            bottom: parent.bottom
        }
        clip: true
        model: ToiletModel

        PullDownMenu {
            // Available even with no position at all.
            MenuItem {
                text: qsTr("About")
                onClicked: pageStack.push(Qt.resolvedUrl("AboutPage.qml"))
            }
            MenuItem {
                text: qsTr("Settings")
                onClicked: pageStack.push(Qt.resolvedUrl("SettingsPage.qml"))
            }
            // The map is one step from here.
            MenuItem {
                text: qsTr("Map")
                onClicked: pageStack.push(Qt.resolvedUrl("MapPage.qml"))
            }
            // Refresh, Cancel while a query is in flight, or a disabled
            // countdown during backoff.
            MenuItem {
                enabled: ToiletSearch.busy || !ToiletSearch.retryPending
                text: ToiletSearch.busy ? qsTr("Cancel")
                    : (ToiletSearch.retryWaitText !== "" ? ToiletSearch.retryWaitText
                                                         : qsTr("Refresh"))
                onClicked: {
                    page.localMessage = ""
                    if (ToiletSearch.busy)
                        ToiletSearch.cancel()
                    else
                        ToiletSearch.refresh()
                }
            }
        }

        // Header block: page title plus the radius/filters summary, so the
        // summary scrolls with the list instead of permanently shortening it.
        header: Column {
            width: listView.width

            PageHeader {
                // A constant; no record string ever reaches a PageHeader.
                title: qsTr("Toilets nearby")
            }

            RadiusHeader {
                // SettingsPage is the single home of radius and filters.
                onFiltersRequested: pageStack.push(Qt.resolvedUrl("SettingsPage.qml"))
                // Manual centre mode is persisted, so its exit must be
                // reachable from the launch screen.
                onFollowDeviceRequested: ToiletSearch.followDevice()
            }
        }

        // A re-sort must never move a row under the user's finger.
        // SearchController owns the deferral; this only reports flicking.
        onMovingChanged: ToiletSearch.setListFlicking(moving)

        delegate: ToiletDelegate {
            onToiletClicked: pageStack.push(Qt.resolvedUrl("DetailPage.qml"), { "row": row })
        }

        VerticalScrollDecorator { }

        // One EmptyState per placeholder state. Every text below is a qsTr()
        // literal or a backend-formatted phrase.

        // Idle: before SearchController::start() has run.
        EmptyState {
            enabled: page.placeholderKind === page.kStarting
            text: qsTr("Starting…")
        }

        // Loading: position still being acquired. The page stays fully
        // interactive.
        EmptyState {
            enabled: page.placeholderKind === page.kAcquiring
            text: qsTr("Acquiring position…")
            hintText: qsTr("No position? Open the map and search there.")
            actionText: qsTr("Open map")
            onActionTriggered: pageStack.push(Qt.resolvedUrl("MapPage.qml"))
        }

        // No position and no centre. The reason line names the device's
        // location toggle; it is MainPage-only and must never reach the cover.
        EmptyState {
            enabled: page.placeholderKind === page.kNoPosition
            text: qsTr("No position")
            hintText: PositionService.state === PositionService.Disabled
                      ? qsTr("Location is turned off. Turn it on, or open the map and search there.")
                      : qsTr("Location is unavailable right now. Open the map and search there.")
            actionText: qsTr("Open map")
            onActionTriggered: pageStack.push(Qt.resolvedUrl("MapPage.qml"))
        }

        // Loading: cache read or query with nothing on screen yet. Names the
        // radius so the wait is accounted for.
        EmptyState {
            enabled: page.placeholderKind === page.kSearching
            text: (UnitFormatter.formatVersion,
                   qsTr("Searching within %1…").arg(UnitFormatter.distance(ToiletSearch.radiusMetres)))
            hintText: qsTr("Showing anything already saved on this device first.")
        }

        // Empty: the filters removed everything. Names them.
        EmptyState {
            enabled: page.placeholderKind === page.kEmptyFilters
            text: qsTr("Nothing matches: %1").arg(ToiletModel.activeFilterNames.join(", "))
            hintText: qsTr("%n saved result(s) in range were filtered out.", "", ToiletModel.candidateCount)
            actionText: qsTr("Clear filters")
            onActionTriggered: ToiletModel.clearFilters()
        }

        // Empty: the server answered and there is nothing in the radius.
        EmptyState {
            enabled: page.placeholderKind === page.kEmptyRadius
            text: (UnitFormatter.formatVersion,
                   qsTr("No toilets within %1").arg(UnitFormatter.distance(ToiletSearch.radiusMetres)))
            hintText: qsTr("OpenStreetMap may simply have none mapped here yet.")
            actionVisible: page.canWiden
            actionText: (UnitFormatter.formatVersion,
                         qsTr("Widen to %1").arg(UnitFormatter.distance(page.nextRadius)))
            onActionTriggered: ToiletSearch.widenRadius()
        }

        // Not searched: a centre exists, nothing is saved for it, and the
        // server has not been asked. Distinct from Empty.
        EmptyState {
            enabled: page.placeholderKind === page.kNotSearched
            text: qsTr("Not searched yet")
            hintText: qsTr("Nothing is saved for this area and the server has not been asked.")
            actionText: qsTr("Search now")
            onActionTriggered: ToiletSearch.refresh()
        }

        // Error with nothing to fall back on. The hint is the same localised
        // text as the banner: a C++ tr() literal, never server or record text.
        EmptyState {
            enabled: page.placeholderKind === page.kError
            text: qsTr("Could not search")
            hintText: ToiletSearch.lastErrorText
            actionText: qsTr("Retry")
            actionVisible: !ToiletSearch.retryPending
            onActionTriggered: ToiletSearch.refresh()
        }

        // A state this page does not know about. Drawn on purpose so a new
        // enum value is visible on the device instead of a blank list.
        EmptyState {
            enabled: page.placeholderKind === page.kUnmapped
            text: qsTr("Unmapped state")
        }
    }
}
