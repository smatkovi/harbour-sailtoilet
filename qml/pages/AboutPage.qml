import QtQuick 2.0
import Sailfish.Silica 1.0
import harbour.sailtoilet 1.0

// Privacy and attribution.
//
// Wording rules: never claim the servers cannot tell where you are (they
// can, roughly; that is inherent in asking about your surroundings), and
// state plainly what leaves the device, to whom, and how precisely.
//
// The copyright link below is one of the app's three Qt.openUrlExternally()
// call sites; its argument is a compile-time constant.
Page {
    id: page

    allowedOrientations: Orientation.All

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height + Theme.paddingLarge

        VerticalScrollDecorator { }

        Column {
            id: column

            width: page.width
            spacing: Theme.paddingMedium

            PageHeader {
                title: qsTr("About SailToilet")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                color: Theme.primaryColor
                text: qsTr("SailToilet finds public toilets near you using data from OpenStreetMap.")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontSizeSmall
                color: Theme.secondaryColor
                text: qsTr("Version %1").arg(Qt.application.version)
            }

            // ---- What leaves the device -------------------------------
            SectionHeader {
                text: qsTr("What leaves your device")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                color: Theme.primaryColor
                text: qsTr("SailToilet contacts exactly two servers at a time, and no others:")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                color: Theme.primaryColor
                text: qsTr("overpass-api.de — the Overpass API instance that answers the toilet searches, unless another one is chosen in Settings. The alternatives are overpass.kumi.systems and overpass.private.coffee; no other host can be reached.")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                color: Theme.primaryColor
                text: qsTr("tile.openstreetmap.org — the OpenStreetMap standard map tiles.")
            }

            SectionHeader {
                text: qsTr("Searching")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                color: Theme.primaryColor
                text: qsTr("Each search sends overpass-api.de a rectangle roughly 1 km across around your position — not your exact position. Your position is snapped to a coarse grid first, so the rectangle is the same for everyone in the same neighbourhood, and it is the same rectangle whether your fix is accurate to 5 m or to 500 m.")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                color: Theme.primaryColor
                text: qsTr("Along with that rectangle, the server necessarily sees your IP address and, in the request itself, the name and version of this app, that it runs on Sailfish OS, and the address of the project's website. It can therefore tell roughly where you are and when you asked. This app cannot prevent that, and does not claim to: asking a remote server what is around you means telling it, approximately, where you are.")
            }

            SectionHeader {
                text: qsTr("The map")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                color: Theme.primaryColor
                text: qsTr("Opening the map sends tile.openstreetmap.org a request for each map tile you look at, as you look at it. Zoomed in, those tiles identify the area you are viewing down to street level — this is more precise than the search rectangle above. Tiles are fetched only for what is on screen; nothing is downloaded ahead of time and there is no offline map.")
            }

            SectionHeader {
                text: qsTr("What is not sent")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                color: Theme.primaryColor
                text: qsTr("There is no account, no sign-in, and no identifier of any kind: no device id, no advertising id, no installation id, no cookies. There is no telemetry, no analytics and no crash reporting, and the app bundles no third-party libraries or SDKs. The only code not written for this app is some map-view code reused from the author's own harbour-sailtide, credited at the end of this page. Nothing is sent anywhere except the two requests described above.")
            }

            SectionHeader {
                text: qsTr("What is kept on the device")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                color: Theme.primaryColor
                text: qsTr("Search results are saved on this device for up to 7 days so the app works without a connection, together with the map tiles you have viewed and the last place you searched. Taken together these show where you have been, so they are stored privately to this app and never leave it. 'Clear all data' in Settings removes all of it, immediately.")
            }

            SectionHeader {
                text: qsTr("Positioning")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                color: Theme.primaryColor
                text: qsTr("Positioning runs only while a screen that needs it is open and in the foreground. Covering the app, switching away, or leaving the page stops it. The app has no background service and never asks for your position when you are not looking at it.")
            }

            SectionHeader {
                text: qsTr("How accurate is any of this?")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                color: Theme.primaryColor
                text: qsTr("Everything shown about a toilet comes from OpenStreetMap volunteers. It may be incomplete, out of date, or simply wrong, and nobody checks it. Verify anything you depend on — particularly step-free access and opening times.")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                color: Theme.primaryColor
                text: qsTr("Opening hours are shown exactly as recorded. The app evaluates only the common patterns of the opening_hours format — 24/7, weekday ranges and lists, and clock-time ranges including ones that run past midnight. Anything else, including public holidays, seasonal rules and sunrise/sunset times, is reported as unknown rather than guessed. The app never claims a toilet is open when it is not certain.")
            }

            // ---- Attribution and licences ----------------------------
            SectionHeader {
                text: qsTr("Data and licences")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                color: Theme.primaryColor
                // Attribution, the ODbL, and the Overpass instance named.
                text: qsTr("Map data © OpenStreetMap contributors, available under the Open Database Licence (ODbL). Toilet data is queried through the public Overpass API instance at overpass-api.de; map tiles are served by the OpenStreetMap Foundation from tile.openstreetmap.org. Neither is affiliated with this app, and both are volunteer-funded services used within their published usage policies.")
            }

            BackgroundItem {
                id: copyrightItem

                width: parent.width
                height: Math.max(Theme.itemSizeSmall, copyrightLabel.height + 2 * Theme.paddingMedium)
                // Compile-time constant only.
                onClicked: Qt.openUrlExternally(MapController.attributionUrl)

                Label {
                    id: copyrightLabel

                    x: Theme.horizontalPageMargin
                    y: Theme.paddingMedium
                    width: parent.width - 2 * Theme.horizontalPageMargin
                    textFormat: Text.PlainText
                    wrapMode: Text.WordWrap
                    color: copyrightItem.highlighted ? Theme.highlightColor : Theme.primaryColor
                    text: qsTr("openstreetmap.org/copyright — tap to open in your browser")
                }
            }

            SectionHeader {
                text: qsTr("This app")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                color: Theme.primaryColor
                text: qsTr("SailToilet is free software under the GNU General Public Licence, version 3. The source code is at gitea.com/Linuxman/harbour-sailtoilet.")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryColor
                text: qsTr("The map view is derived from harbour-sailtide by the same author, used under the MIT licence.")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryColor
                //: %1 is the translator's user name; keep it exactly as it is.
                text: qsTr("Thanks to %1 for the Swedish translation.").arg("eson57")
            }
        }
    }
}
