import QtQuick 2.0
import Sailfish.Silica 1.0

// Bootstrap only: the window, the initial page, the cover. No logic.
ApplicationWindow {
    id: appWindow

    // Silica does not propagate this to pages; each page sets its own
    // allowedOrientations, and that is the value the window manager sees.
    allowedOrientations: Orientation.All

    initialPage: Qt.resolvedUrl("pages/MainPage.qml")
    cover: Qt.resolvedUrl("cover/CoverPage.qml")

    // Blacks out the landscape display-cutout strip (the page is inset by
    // Screen.topCutout.height there) so it reads as bezel, not a cut-short
    // page. The window content item is not rotated, so the strip is always
    // along the top edge here; z: -1 keeps it behind the page stack.
    Rectangle {
        z: -1
        color: "black"
        width: parent ? parent.width : 0
        height: Screen.topCutout.height
        visible: Screen.topCutout.height > 0
                 && pageStack.currentPage
                 && pageStack.currentPage.isLandscape
    }
}
