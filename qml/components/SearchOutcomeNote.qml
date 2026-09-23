import QtQuick 2.0
import Sailfish.Silica 1.0

// Renders a search outcome on a surface that is not a list (MapPage and
// SettingsPage). MainPage uses StatusBanner instead.
//
// Non-interactive by construction: Item, Rectangle and Text accept no mouse
// events, so the note cannot capture taps meant for the attribution badge or
// the map underneath. It declares no stacking order and must stay below
// AttributionLabel, which MapPage declares after it.
//
// Imports no harbour.sailtoilet: it binds to no singleton and decides
// nothing. It renders the caller's four strings verbatim, with no
// arithmetic and no timer.
Item {
    id: root

    // The search state or error text. Always a translated literal, never
    // server text.
    property string message: ""
    // What the user's last explicit action did (e.g. a declined search).
    // Separate from `message` because it has its own lifetime: it is cleared
    // only by the next manual action, a new request or a cache clear. Not
    // called `actionText`, which elsewhere means a button caption.
    property string outcomeText: ""
    // A statement about the shown result set (e.g. saved results), with its
    // own lifetime.
    property string savedText: ""
    // ToiletSearch.retryWaitText -- "" when there is no pause to report.
    property string waitText: ""
    property color  background: "transparent"
    property color  textColor: Theme.highlightColor
    // The caller's measured keep-out height. 0 means unbounded.
    property real   maxHeight: 0

    // Visible whenever any slot has text. Each term matters on its own: the
    // wait text can outlive a dismissed error, and the saved and outcome
    // sentences can stand while `message` and `waitText` are empty.
    visible: message !== "" || outcomeText !== "" || savedText !== "" || waitText !== ""

    // The keep-out clamps the height and never makes it negative.
    height: !visible
            ? 0
            : (maxHeight > 0 && content.height + 2 * Theme.paddingSmall > maxHeight
               ? maxHeight
               : content.height + 2 * Theme.paddingSmall)
    clip: true

    Rectangle {
        anchors.fill: parent
        color: root.background
    }

    Column {
        id: content

        // Top-anchored so that clipping under the maxHeight clamp only ever
        // cuts the bottom, and the first line always survives. topMargin
        // restores the top half of the 2 * paddingSmall the height reserves.
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            topMargin: Theme.paddingSmall
        }
        spacing: Theme.paddingSmall / 2

        // Every Label sets an explicit textFormat.
        //
        // Slot order is message, outcomeText, savedText, waitText. Clipping
        // cuts from the bottom, so the order decides what is lost first: the
        // wait countdown, then the saved qualifier, then the outcome, and
        // `message` never. Do not reorder.
        Label {
            width: parent.width
            visible: root.message !== ""
            horizontalAlignment: Text.AlignHCenter
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.fontSizeSmall
            color: root.textColor
            text: root.message
        }

        // A rule between slots 1 and 2, shown only when both have text: with
        // identical typography, a stale network error followed by a decline
        // otherwise reads as one paragraph, as if the network caused the
        // decline. Not a Label (it is not a slot); drawn in the caller's
        // textColor so it works on any background. Takes no space when
        // hidden.
        Rectangle {
            width: parent.width
            // A device-scaled hairline.
            height: Theme.pixelRatio
            color: root.textColor
            opacity: 0.4
            visible: root.message !== "" && root.outcomeText !== ""
        }

        // Slot 2: what the last tap did. Same typography as `message`.
        Label {
            width: parent.width
            visible: root.outcomeText !== ""
            horizontalAlignment: Text.AlignHCenter
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.fontSizeSmall
            color: root.textColor
            text: root.outcomeText
        }

        // Slot 3: the result set. Same typography as `message`.
        Label {
            width: parent.width
            visible: root.savedText !== ""
            horizontalAlignment: Text.AlignHCenter
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.fontSizeSmall
            color: root.textColor
            text: root.savedText
        }

        Label {
            width: parent.width
            visible: root.waitText !== ""
            horizontalAlignment: Text.AlignHCenter
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.fontSizeExtraSmall
            color: root.textColor
            text: root.waitText
        }
    }
}
