import QtQuick 2.0
import Sailfish.Silica 1.0
import harbour.sailtoilet 1.0

// Ported from harbour-sailtide (qml/components/MapView.qml), MIT licensed,
// (c) 2025 the harbour-sailtide authors — CON-05 / MIT-PKG-02.
//
// Rendering surface:
//   PinchArea → Flickable (contentWidth/Height = 256·2^z)
//                 Item { scale: MapController.fractionalScale }
//                   MapTileGrid { level: -1 }   z−1 blur fallback
//                   MapTileGrid { level:  0 }   the real tiles
//                   MapMarkerLayer             user dot + one marker per row
//   MapControls / AttributionLabel are screen-fixed chrome and are added by
//   the page, not here, so the page controls their stacking and margins.
//
// Differences from the sailtide original:
//   * No tap-to-coordinate MouseArea: only marker taps do anything.
//   * Integer zoom comes from MapController.zoom, and the zoom buttons go
//     through zoomIn()/zoomOut(), which zoom about the viewport centre.
//   * No PinchHandler/TapHandler: they are Qt 5.12+ and would fail to load
//     on the device.
Item {
    id: root

    // Whether the hosting page is on screen; gates tile retry reloads.
    property bool pageActive: true

    // Map geometry tracing, off by default (one line per frame while panning).
    property bool debugLog: false

    signal toiletClicked(int row)

    function dbg(msg) {
        if (root.debugLog)
            console.debug(msg)
    }

    // True while _pushControllerPosition() assigns contentX/Y. Otherwise
    // setting contentX would call setViewport() with a stale contentY and
    // clobber the controller's new Y.
    property bool _syncing: false

    function _pushControllerPosition() {
        _syncing = true
        flick.contentX = MapController.contentX
        flick.contentY = MapController.contentY
        _syncing = false
        // Send one coherent pair back: the Flickable may have clamped, and
        // the controller must agree with what is shown.
        MapController.setViewport(flick.contentX, flick.contentY, flick.width, flick.height)
    }

    // centreOn()/endPinch() move only the controller's contentX/Y; this
    // resync moves the Flickable to match.
    //
    // It must not run inside the viewportChanged emission, when the
    // Flickable's contentWidth/Height still hold the old world size and it
    // would clamp against stale bounds. A zero-interval Timer defers it
    // (Qt.callLater is not available on Qt 5.6).
    Timer {
        id: resyncTimer

        interval: 0
        onTriggered: {
            if (flick.dragging || flick.flicking)
                return
            var needX = Math.abs(flick.contentX - MapController.contentX) > 0.5
            var needY = Math.abs(flick.contentY - MapController.contentY) > 0.5
            if (needX || needY)
                root._pushControllerPosition()
        }
    }

    Connections {
        target: MapController
        onViewportChanged: resyncTimer.restart()
    }

    PinchArea {
        id: pinchArea

        anchors.fill: parent

        // Wide bounds so PinchArea does not clamp the scale; endPinch()
        // clamps the resulting zoom.
        pinch.minimumScale: 0.02
        pinch.maximumScale: 64

        // The focus is captured once, in content coordinates, at gesture
        // start, so the pinch is a pure zoom about that point and there is
        // no jump at release.
        property real _focusCX: 0
        property real _focusCY: 0

        onPinchStarted: {
            // endPinch()'s viewportChanged() could otherwise arrive while
            // the Flickable is still dragging/flicking (a mid-flick pinch),
            // and the guarded resync would skip it.
            flick.interactive = false
            _focusCX = flick.contentX + pinch.center.x
            _focusCY = flick.contentY + pinch.center.y
            MapController.beginPinch(_focusCX, _focusCY)
        }

        onPinchUpdated: MapController.updatePinchScale(pinch.scale)

        onPinchFinished: {
            MapController.endPinch()
            root._pushControllerPosition()
            flick.interactive = true
            root.dbg("pinch finished, zoom " + MapController.zoom)
        }

        Flickable {
            id: flick

            anchors.fill: parent
            contentWidth: MapController.contentWidth
            contentHeight: MapController.contentHeight

            // While the map moves, new tile network fetches are held (cache
            // hits still render). This is the only writer of the flag.
            onMovingChanged: MapController.flicking = moving

            // The flag is process-wide; if the page is popped mid-momentum,
            // release it here or it stays latched.
            Component.onDestruction: MapController.flicking = false

            onContentXChanged: if (!root._syncing) MapController.setViewport(contentX, contentY, width, height)
            onContentYChanged: if (!root._syncing) MapController.setViewport(contentX, contentY, width, height)
            onWidthChanged: MapController.setViewport(contentX, contentY, width, height)
            onHeightChanged: MapController.setViewport(contentX, contentY, width, height)

            Item {
                id: layers

                width: flick.contentWidth
                height: flick.contentHeight
                // Scale about the top left, translated so the pinch focus
                // stays pinned: rendered(f) = scale·f + x = f → x = (1-scale)·f.
                // The default Center origin sends the tiles off screen.
                transformOrigin: Item.TopLeft
                scale: MapController.fractionalScale
                x: (1 - scale) * pinchArea._focusCX
                y: (1 - scale) * pinchArea._focusCY

                MapTileGrid {
                    anchors.fill: parent
                    level: -1
                    pageActive: root.pageActive
                }

                MapTileGrid {
                    anchors.fill: parent
                    level: 0
                    pageActive: root.pageActive
                }

                MapMarkerLayer {
                    anchors.fill: parent
                    onMarkerClicked: root.toiletClicked(row)
                }
            }
        }
    }
}
