import QtQuick 2.0
import Sailfish.Silica 1.0

// The portrait display-cutout inset. Consumers add `height` to their own
// height and push their content down by it. Keep all Screen.topCutout
// reads here.
QtObject {
    // The Page whose orientation gates the inset; null yields 0.
    property Item page: null

    // Screen.topCutout.height in upright portrait, else 0. In
    // PortraitInverted the cutout is at the bottom edge; Silica's PageHeader
    // and PullDownMenu use the same predicate.
    readonly property real height: (page && page.orientation === Orientation.Portrait)
                                   ? Screen.topCutout.height : 0
}
