import QtQuick 2.0
import Sailfish.Silica 1.0
import harbour.sailtoilet 1.0

import "../components"

// The single home for the search radius and the four persisted filters,
// then units and the two destructive actions (each through a ListItem
// remorse countdown rather than a confirmation dialog). The search block is
// at the top so the tap from RadiusHeader lands on it without scrolling.
//
// Every switch says in its description what it does with unknown data: a
// filter keeps a row only when the fact is positively confirmed.
//
// Nothing here is bound to record text: the remorse text, TextSwitch and
// ComboBox have no textFormat, so every string is a qsTr() literal or a
// number. The one exception is the language names in the Language menu:
// they are constant endonyms from C++ (AppSettings.languageOptions()),
// never translated and never record data, and tst_applanguage pins them
// (MIT-QML-21(a), OQ-88).
Page {
    id: page

    allowedOrientations: Orientation.All

    // "Clear saved results" names what will be removed. The counts come from
    // the storage worker asynchronously and start as unknown.
    property int cacheRecordCount: -1
    property double cacheBytes: -1

    // Read once: the table is constant for the life of the app.
    readonly property var languageOptions: AppSettings.languageOptions()

    // ComboBox index for a language code: 0 is "System default", then the
    // table order. An unknown code falls back to 0. The code is passed in
    // so the binding re-evaluates when AppSettings.language changes.
    function languageIndex(code) {
        for (var i = 0; i < languageOptions.length; i++) {
            if (languageOptions[i].code === code)
                return i + 1
        }
        return 0
    }

    onStatusChanged: {
        if (status === PageStatus.Active)
            ToiletSearch.requestStats()
    }

    Connections {
        target: ToiletSearch
        onStatsReady: {
            page.cacheRecordCount = recordCount
            page.cacheBytes = dbBytes
        }
    }

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height + Theme.paddingLarge

        VerticalScrollDecorator { }

        Column {
            id: column

            width: page.width

            PageHeader {
                title: qsTr("Settings")
            }

            SectionHeader {
                text: qsTr("Search")
            }

            ComboBox {
                label: qsTr("Search within")
                description: qsTr("A larger radius asks the server for a larger area and takes longer.")
                currentIndex: AppSettings.radiusOptions().indexOf(String(AppSettings.radiusMetres))

                menu: ContextMenu {
                    Repeater {
                        // Raw metre values, formatted here so the unit
                        // follows the metric/imperial setting.
                        model: AppSettings.radiusOptions()

                        MenuItem {
                            text: (UnitFormatter.formatVersion,
                                   UnitFormatter.distance(parseInt(modelData, 10)))
                            onClicked: AppSettings.radiusMetres = parseInt(modelData, 10)
                        }
                    }
                }
            }

            ComboBox {
                label: qsTr("Search server")
                description: qsTr("The public Overpass instance that answers the searches. Switch to another one when the default says it is at capacity.")
                currentIndex: AppSettings.overpassServer

                menu: ContextMenu {
                    Repeater {
                        // Constant host names from C++, never translated and
                        // never record data.
                        model: AppSettings.overpassServerOptions()

                        MenuItem {
                            text: modelData
                            onClicked: AppSettings.overpassServer = index
                        }
                    }
                }
            }

            // Changing the radius can start a network query, so errors and
            // backoff are shown here too. Collapses to height 0 when there
            // is nothing to say. Unlike MapPage, it stays empty in
            // NotSearched: this page shows no result set.
            // A plain Item does not inset itself, so the page margin is set
            // here.
            SearchOutcomeNote {
                x: Theme.horizontalPageMargin
                width: page.width - 2 * Theme.horizontalPageMargin
                message: ToiletSearch.lastErrorText
                waitText: ToiletSearch.retryWaitText
            }

            SectionHeader {
                text: qsTr("Filters")
            }

            TextSwitch {
                checked: AppSettings.filterWheelchair
                text: qsTr("Wheelchair accessible")
                description: qsTr("Only confirmed accessible. Toilets tagged 'limited', and those where nobody has recorded step-free access, are hidden.")
                onClicked: AppSettings.filterWheelchair = checked
            }

            TextSwitch {
                checked: AppSettings.filterChangingTable
                text: qsTr("Baby changing table")
                description: qsTr("Only confirmed. Toilets where nobody has recorded a changing table are hidden.")
                onClicked: AppSettings.filterChangingTable = checked
            }

            TextSwitch {
                checked: AppSettings.filterFree
                text: qsTr("Free to use")
                description: qsTr("Only confirmed free. Toilets where nobody has recorded whether there is a charge are hidden.")
                onClicked: AppSettings.filterFree = checked
            }

            TextSwitch {
                checked: AppSettings.filterOpenNow
                text: qsTr("Open now")
                description: qsTr("Only confirmed open, judged from the opening hours recorded in OpenStreetMap. Toilets with no hours, or hours this app cannot read, are hidden.")
                onClicked: AppSettings.filterOpenNow = checked
            }

            Item {
                width: 1
                height: Theme.paddingMedium
            }

            Button {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: ToiletModel.activeFilterCount > 0
                text: qsTr("Clear filters")
                onClicked: ToiletModel.clearFilters()
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryColor
                text: qsTr("Matching these filters: %1 of %2 saved results in range.")
                      .arg(ToiletModel.count).arg(ToiletModel.candidateCount)
            }

            SectionHeader {
                text: qsTr("Display")
            }

            ComboBox {
                label: qsTr("Units")
                currentIndex: AppSettings.units === AppSettings.Imperial ? 1 : 0

                menu: ContextMenu {
                    MenuItem {
                        text: qsTr("Metric (m, km)")
                        onClicked: AppSettings.units = AppSettings.Metric
                    }
                    MenuItem {
                        text: qsTr("Imperial (ft, mi)")
                        onClicked: AppSettings.units = AppSettings.Imperial
                    }
                }
            }

            // Takes effect at the next start; picking one does nothing else.
            // Silica's ComboBox assigns currentIndex itself when an item is
            // picked, which breaks a declarative binding; the Connections
            // below re-applies the index whenever the setting changes, so
            // "Clear all data" (resetAll() -> "system") shows here too.
            ComboBox {
                id: languageCombo

                label: qsTr("Language")
                currentIndex: page.languageIndex(AppSettings.language)

                Connections {
                    target: AppSettings
                    onLanguageChanged: languageCombo.currentIndex = page.languageIndex(AppSettings.language)
                }

                menu: ContextMenu {
                    MenuItem {
                        text: qsTr("System default")
                        onClicked: AppSettings.language = "system"
                    }
                    Repeater {
                        model: page.languageOptions
                        MenuItem {
                            // MenuItem is a Silica Label: render the endonym
                            // as plain text, never as markup.
                            textFormat: Text.PlainText
                            text: modelData.name
                            onClicked: AppSettings.language = modelData.code
                        }
                    }
                }
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                visible: AppSettings.language !== AppSettings.runningLanguage
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryColor
                text: qsTr("The new language is used after you close and reopen the app.")
            }

            SectionHeader {
                text: qsTr("Saved data")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryColor
                text: qsTr("Results are saved on this device so the app works without a connection. They are kept for up to 7 days and then discarded. Map tiles you have looked at are cached separately and are cleared with them.")
            }

            // ListItem, not a RemorseItem beside a BackgroundItem: execute()
            // re-parents the RemorseItem to the target's parent and fills it,
            // and inside this Column that anchor stops the Column laying out,
            // which left the countdown off-screen. remorseAction() hosts it
            // in the ListItem's own content item.
            ListItem {
                id: clearCacheItem

                width: parent.width
                // Grows with the description: translations wrap it to two or
                // three lines, and a fixed height let it spill over the
                // neighbouring row.
                contentHeight: Math.max(Theme.itemSizeMedium,
                                        clearCacheColumn.height + 2 * Theme.paddingMedium)

                onClicked: remorseAction(qsTr("Clearing saved results"),
                                         function() { ToiletSearch.clearCache() })

                Column {
                    id: clearCacheColumn

                    anchors {
                        left: parent.left
                        right: parent.right
                        verticalCenter: parent.verticalCenter
                        leftMargin: Theme.horizontalPageMargin
                        rightMargin: Theme.horizontalPageMargin
                    }

                    Label {
                        width: parent.width
                        textFormat: Text.PlainText
                        truncationMode: TruncationMode.Fade
                        color: clearCacheItem.highlighted ? Theme.highlightColor : Theme.primaryColor
                        text: qsTr("Clear saved results")
                    }

                    Label {
                        width: parent.width
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        font.pixelSize: Theme.fontSizeExtraSmall
                        color: clearCacheItem.highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
                        text: page.cacheRecordCount < 0
                              ? qsTr("Saved results and the cached map tiles.")
                              : qsTr("%n saved result(s), about %1 kB, plus the cached map tiles.", "",
                                     page.cacheRecordCount)
                                .arg(Math.max(1, Math.round(page.cacheBytes / 1024)))
                    }
                }
            }

            ListItem {
                id: clearAllItem

                width: parent.width
                // Grows with the description: translations wrap it to two or
                // three lines, and a fixed height let it spill over the
                // neighbouring row.
                contentHeight: Math.max(Theme.itemSizeMedium,
                                        clearAllColumn.height + 2 * Theme.paddingMedium)

                onClicked: remorseAction(qsTr("Clearing everything"),
                                         function() { ToiletSearch.clearAllData() })

                Column {
                    id: clearAllColumn

                    anchors {
                        left: parent.left
                        right: parent.right
                        verticalCenter: parent.verticalCenter
                        leftMargin: Theme.horizontalPageMargin
                        rightMargin: Theme.horizontalPageMargin
                    }

                    Label {
                        width: parent.width
                        textFormat: Text.PlainText
                        truncationMode: TruncationMode.Fade
                        color: clearAllItem.highlighted ? Theme.highlightColor : Theme.primaryColor
                        text: qsTr("Clear all data")
                    }

                    Label {
                        width: parent.width
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        font.pixelSize: Theme.fontSizeExtraSmall
                        color: clearAllItem.highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
                        text: qsTr("Saved results, cached map tiles, and every setting on this page, including the last place you searched.")
                    }
                }
            }

            Item {
                width: 1
                height: Theme.paddingLarge
            }

            BackgroundItem {
                width: parent.width
                height: Theme.itemSizeSmall
                onClicked: pageStack.push(Qt.resolvedUrl("AboutPage.qml"))

                Label {
                    x: Theme.horizontalPageMargin
                    width: parent.width - 2 * Theme.horizontalPageMargin
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    truncationMode: TruncationMode.Fade
                    color: parent.highlighted ? Theme.highlightColor : Theme.primaryColor
                    text: qsTr("About and privacy")
                }
            }
        }
    }
}
