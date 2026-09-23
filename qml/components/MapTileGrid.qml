import QtQuick 2.0
import harbour.sailtoilet 1.0

// Ported from harbour-sailtide (qml/components/{MapTileGrid,TileImage}.qml),
// MIT licensed, (c) 2025 the harbour-sailtide authors — CON-05 / MIT-PKG-02.
// The two files are merged here.
//
// level:  0 → the real tiles, straight from the visible-set model.
// level: -1 → a z−1 ancestor layer drawn underneath while tiles load. It
//             adds no rows: it re-reads the same visible set and halves each
//             address, drawing one enlarged parent per 2×2 child block. These
//             are ordinary tile requests. There is nothing to draw at
//             zoomMin, or when the parents are not cached either.
//
// `source` is a literal prefix plus three integer model roles; the model's
// sourceUrl role is intentionally not used, so no C++ string reaches
// Image.source.
//
// No Image.mipmap / sourceClipRect / autoTransform: they are post-Qt 5.6 and
// the device would fail to create the type.
Item {
    id: root

    property int level: 0

    // False while the hosting page is covered by another page; retry bumps
    // are not acted on until it is on screen again.
    property bool pageActive: true

    readonly property int _tileSize: MapController.tileSize
    readonly property int _factor: root.level === 0 ? 1 : 2

    Repeater {
        model: MapController.tileGrid

        delegate: Image {
            id: tile

            readonly property int tileZ: model.tileZ + root.level
            readonly property int tileX: root.level === 0 ? model.tileX : Math.floor(model.tileX / 2)
            readonly property int tileY: root.level === 0 ? model.tileY : Math.floor(model.tileY / 2)
            readonly property bool addressable: tileZ >= MapController.zoomMin && tileZ <= MapController.zoomMax

            // Bumped by the controller when failed tiles should be
            // re-requested. An Image in Image.Error has no other way back: the
            // delegate is not recreated while the cell stays visible.
            property int retryGeneration: MapController.tileRetryGeneration
            property int retriesLeft: 1   // one retry per viewport

            x: root.level === 0
               ? model.pixelX
               : Math.floor(model.pixelX / (2 * root._tileSize)) * 2 * root._tileSize
            y: root.level === 0
               ? model.pixelY
               : Math.floor(model.pixelY / (2 * root._tileSize)) * 2 * root._tileSize
            width: root._tileSize * root._factor
            height: root._tileSize * root._factor

            asynchronous: true
            // Every zoom change replaces the delegate set; the cache avoids
            // re-decoding PNGs that were just displayed.
            cache: true
            // Tiles are drawn scaled during a pinch.
            smooth: true
            // A separate property so reload(), which assigns `source` and
            // breaks the binding, has something to restore from.
            property string tileSource: addressable
                                        ? "image://sailtoilet-tiles/" + tileZ + "/" + tileX + "/" + tileY
                                        : ""

            source: tileSource

            function reload() {
                source = ""
                source = tileSource
            }

            onTileSourceChanged: {
                retriesLeft = 1
                source = tileSource
            }

            onRetryGenerationChanged: {
                if (root.pageActive && status === Image.Error && tileSource !== "") {
                    retriesLeft = 1
                    reload()
                }
            }

            // Re-activation reloads tiles left in Image.Error (usually by
            // MapPage cancelling loads while inactive). This does not reset
            // retriesLeft: page activation is not a new viewport. The budget
            // is restored only by a new tile source or a retry-generation bump.
            readonly property bool _pageActive: root.pageActive
            on_PageActiveChanged: {
                if (_pageActive && status === Image.Error && tileSource !== "")
                    reload()
            }

            onStatusChanged: {
                if (status === Image.Error && tileSource !== "" && retriesLeft > 0)
                    retryTimer.start()
            }

            // At most one retry per tile per viewport; the budget is restored
            // only when tileRetryGeneration bumps.
            Timer {
                id: retryTimer

                interval: 4000
                onTriggered: {
                    if (tile.status === Image.Error && tile.tileSource !== "" && tile.retriesLeft > 0) {
                        tile.retriesLeft -= 1
                        tile.reload()
                    }
                }
            }
        }
    }
}
