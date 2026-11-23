<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="en" sourcelanguage="en">
<context>
    <name>AboutPage</name>
    <message>
        <source>About SailToilet</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>SailToilet finds public toilets near you using data from OpenStreetMap.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Version %1</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>What leaves your device</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>SailToilet contacts exactly two servers, and no others:</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>overpass-api.de — the Overpass API instance that answers the toilet searches.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>tile.openstreetmap.org — the OpenStreetMap standard map tiles.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Searching</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Each search sends overpass-api.de a rectangle roughly 1 km across around your position — not your exact position. Your position is snapped to a coarse grid first, so the rectangle is the same for everyone in the same neighbourhood, and it is the same rectangle whether your fix is accurate to 5 m or to 500 m.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>The map</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Opening the map sends tile.openstreetmap.org a request for each map tile you look at, as you look at it. Zoomed in, those tiles identify the area you are viewing down to street level — this is more precise than the search rectangle above. Tiles are fetched only for what is on screen; nothing is downloaded ahead of time and there is no offline map.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>What is not sent</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>There is no account, no sign-in, and no identifier of any kind: no device id, no advertising id, no installation id, no cookies. There is no telemetry, no analytics and no crash reporting, and the app bundles no third-party libraries or SDKs. The only code not written for this app is some map-view code reused from the author&apos;s own harbour-sailtide, credited at the end of this page. Nothing is sent anywhere except the two requests described above.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>What is kept on the device</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Search results are saved on this device for up to 7 days so the app works without a connection, together with the map tiles you have viewed and the last place you searched. Taken together these show where you have been, so they are stored privately to this app and never leave it. &apos;Clear all data&apos; in Settings removes all of it, immediately.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Positioning</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Positioning runs only while a screen that needs it is open and in the foreground. Covering the app, switching away, or leaving the page stops it. The app has no background service and never asks for your position when you are not looking at it.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>How accurate is any of this?</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Everything shown about a toilet comes from OpenStreetMap volunteers. It may be incomplete, out of date, or simply wrong, and nobody checks it. Verify anything you depend on — particularly step-free access and opening times.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Opening hours are shown exactly as recorded. The app evaluates only the common patterns of the opening_hours format — 24/7, weekday ranges and lists, and clock-time ranges including ones that run past midnight. Anything else, including public holidays, seasonal rules and sunrise/sunset times, is reported as unknown rather than guessed. The app never claims a toilet is open when it is not certain.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Data and licences</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Map data © OpenStreetMap contributors, available under the Open Database Licence (ODbL). Toilet data is queried through the public Overpass API instance at overpass-api.de; map tiles are served by the OpenStreetMap Foundation from tile.openstreetmap.org. Neither is affiliated with this app, and both are volunteer-funded services used within their published usage policies.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>openstreetmap.org/copyright — tap to open in your browser</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>This app</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>SailToilet is free software under the GNU General Public Licence, version 3. The source code is at gitea.com/Linuxman/harbour-sailtoilet.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>The map view is derived from harbour-sailtide by the same author, used under the MIT licence.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Along with that rectangle, the server necessarily sees your IP address and, in the request itself, the name and version of this app, that it runs on Sailfish OS, and the address of the project&apos;s website. It can therefore tell roughly where you are and when you asked. This app cannot prevent that, and does not claim to: asking a remote server what is around you means telling it, approximately, where you are.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Thanks to %1 for the Swedish translation.</source>
        <extracomment>%1 is the translator&apos;s user name; keep it exactly as it is.</extracomment>
        <translation type="unfinished"></translation>
    </message>
</context>
<context>
    <name>CoverPage</name>
    <message>
        <source>saved</source>
        <comment>cover tag: results come from the device&apos;s saved data</comment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>%1 of %2</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>No position yet</source>
        <extracomment>Cover status: the app has no location fix yet. Keep it short; the cover is small.</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Search failed</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Searching…</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>No toilets found</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Starting…</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>No position</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Not searched yet</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Loading saved results…</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>≈%1</source>
        <comment>approximate distance from a coarse position fix</comment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Free</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Charged</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Fee</source>
        <comment>list badge: fee is unknown</comment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Step-free</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Limited</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Steps</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Access</source>
        <comment>list badge: step-free access is unknown</comment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Hours</source>
        <comment>list badge: opening hours are unknown</comment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Open</source>
        <translation type="unfinished"></translation>
    </message>
</context>
<context>
    <name>DetailPage</name>
    <message>
        <source>No map app can open locations — coordinates copied</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Copy coordinates</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Toilet</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>This entry is no longer available. It may have been removed from OpenStreetMap, or the saved results were cleared.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>≈%1</source>
        <comment>approximate distance from a coarse position fix</comment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>%1 of you (north-referenced)</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>%1 of the map centre (north-referenced)</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Distance and direction are from the last known position.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Distance and direction are from the map centre you searched, not from your position.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Opening hours</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Facilities and access</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Verify before relying on this. These details come from OpenStreetMap volunteers, may be out of date or wrong, and are not checked by anyone. Where step-free access or opening times matter to you, confirm them another way.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Fee unknown</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Free to use</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Charged</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Step-free access unknown</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Step-free access</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Limited step-free access</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>No step-free access</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Changing table unknown</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Changing table</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>No changing table</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Unisex unknown</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Unisex</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Not unisex</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Charge</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Access</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Men</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Women</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Waste disposal</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Level in the building</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Operated by</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Description</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Last checked by a mapper</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Source</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>OSM %1</source>
        <comment>OSM element type and id, e.g. node/123456</comment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Saved on this device %1</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Saved results are kept for up to 7 days and can be cleared in Settings.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Map data © OpenStreetMap contributors, licensed under the ODbL.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Distance from you is from the last known position.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Open in map app</source>
        <translation type="unfinished"></translation>
    </message>
</context>
<context>
    <name>MainPage</name>
    <message>
        <source>Saved results were reset</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Showing saved results, updated %1</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Retry</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>About</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Settings</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Map</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Cancel</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Refresh</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Toilets nearby</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Acquiring position…</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>No position? Open the map and search there.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Open map</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Searching within %1…</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Showing anything already saved on this device first.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>No toilets within %1</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>OpenStreetMap may simply have none mapped here yet.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Widen to %1</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Nothing matches: %1</source>
        <translation type="unfinished"></translation>
    </message>
    <message numerus="yes">
        <source>%n saved result(s) in range were filtered out.</source>
        <translation>
            <numerusform>%n saved result in range was filtered out.</numerusform>
            <numerusform>%n saved results in range were filtered out.</numerusform>
        </translation>
    </message>
    <message>
        <source>Clear filters</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Could not search</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Starting…</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>No position</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Location is turned off. Turn it on, or open the map and search there.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Location is unavailable right now. Open the map and search there.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Not searched yet</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Nothing is saved for this area and the server has not been asked.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Search now</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Unmapped state</source>
        <translation type="unfinished"></translation>
    </message>
</context>
<context>
    <name>MapPage</name>
    <message>
        <source>Search here</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Use my position</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Refresh</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Map tiles temporarily unavailable. Markers and saved results still work.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Map tiles unavailable offline. Markers and saved results still work.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>No toilets in the current results.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Map centre search</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Not searched yet</source>
        <extracomment>Map status: no search has been made here yet. Same wording as on the main page and the cover.</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Starting…</source>
        <extracomment>Map status while the app is starting up. Same wording as on the main page and the cover.</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Acquiring position…</source>
        <extracomment>Map status while waiting for a location fix. Same wording as on the main page.</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>No position</source>
        <extracomment>Map status: the device&apos;s location is not available. Same wording as on the main page and the cover.</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Loading saved results…</source>
        <extracomment>Map status while previously saved search results are read from the device. Same wording as on the cover.</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Showing saved results</source>
        <extracomment>Map note while the markers come from saved (offline) results rather than a fresh search.</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Searching…</source>
        <extracomment>Map status while a search is running. Same wording as on the cover.</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>No new search was made. The app waits a few seconds between searches.</source>
        <extracomment>Shown on the map when the user asked for a search that the app skipped because the previous one was only seconds ago. Nothing was sent, so do not suggest a network, server or connection problem.</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>No new search was made. Recent results for this area are already saved. Pull down and tap Refresh to search again.</source>
        <extracomment>Shown on the map when a requested search was skipped because results for this area were saved recently. &quot;Refresh&quot; is the pull-down menu item; use the same translation as that item.</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>No new search was made.</source>
        <extracomment>Shown on the map when a requested search was not made. States only that fact, with no reason.</extracomment>
        <translation type="unfinished"></translation>
    </message>
</context>
<context>
    <name>OpeningHoursRow</name>
    <message>
        <source>Open now</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Closed now</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Opening hours unknown</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>SailToilet understands only common opening-hours patterns. This one it could not evaluate, so the hours are shown exactly as they appear in OpenStreetMap.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>No opening hours recorded in OpenStreetMap.</source>
        <translation type="unfinished"></translation>
    </message>
</context>
<context>
    <name>RadiusHeader</name>
    <message>
        <source>Within %1</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Map centre search</source>
        <translation type="unfinished"></translation>
    </message>
    <message numerus="yes">
        <source>%n filter(s) active</source>
        <translation>
            <numerusform>%n filter active</numerusform>
            <numerusform>%n filters active</numerusform>
        </translation>
    </message>
    <message>
        <source>No filters — tap to filter</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Use my position</source>
        <translation type="unfinished"></translation>
    </message>
</context>
<context>
    <name>SearchController</name>
    <message>
        <source>No connection</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Secure connection failed — check the device date and time</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>The map data server is busy — try again in a moment</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Too many requests — the server asked us to wait</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Retry in under a minute</source>
        <translation type="unfinished"></translation>
    </message>
    <message numerus="yes">
        <source>Retry in %n minute(s)</source>
        <translation>
            <numerusform>Retry in %n minute</numerusform>
            <numerusform>Retry in %n minutes</numerusform>
        </translation>
    </message>
    <message>
        <source>The server returned unusable data</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Could not search — the app has no foreground network access</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Another search is still finishing — try again in a moment</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Could not search (internal error)</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Could not save results — device storage is not available</source>
        <translation type="unfinished"></translation>
    </message>
</context>
<context>
    <name>SettingsPage</name>
    <message>
        <source>Settings</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Search within</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Units</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Metric (m, km)</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Imperial (ft, mi)</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Filters</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Wheelchair accessible</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Only confirmed accessible. Toilets tagged &apos;limited&apos;, and those where nobody has recorded step-free access, are hidden.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Baby changing table</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Only confirmed. Toilets where nobody has recorded a changing table are hidden.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Free to use</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Only confirmed free. Toilets where nobody has recorded whether there is a charge are hidden.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Open now</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Only confirmed open, judged from the opening hours recorded in OpenStreetMap. Toilets with no hours, or hours this app cannot read, are hidden.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Saved data</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Results are saved on this device so the app works without a connection. They are kept for up to 7 days and then discarded. Map tiles you have looked at are cached separately and are cleared with them.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Clearing saved results</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Clear saved results</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Saved results and the cached map tiles.</source>
        <translation type="unfinished"></translation>
    </message>
    <message numerus="yes">
        <source>%n saved result(s), about %1 kB, plus the cached map tiles.</source>
        <translation>
            <numerusform>%n saved result, about %1 kB, plus the cached map tiles.</numerusform>
            <numerusform>%n saved results, about %1 kB, plus the cached map tiles.</numerusform>
        </translation>
    </message>
    <message>
        <source>Clearing everything</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Clear all data</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Saved results, cached map tiles, and every setting on this page, including the last place you searched.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>About and privacy</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Search</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>A larger radius asks the server for a larger area and takes longer.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Clear filters</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Matching these filters: %1 of %2 saved results in range.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Display</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Language</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>System default</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>The new language is used after you close and reopen the app.</source>
        <translation type="unfinished"></translation>
    </message>
</context>
<context>
    <name>StatusBanner</name>
    <message>
        <source>Dismiss</source>
        <translation type="unfinished"></translation>
    </message>
</context>
<context>
    <name>ToiletDelegate</name>
    <message>
        <source>≈%1</source>
        <comment>approximate distance from a coarse position fix</comment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Free</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Charged</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Fee</source>
        <comment>list badge: fee is unknown</comment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Step-free</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Limited</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Steps</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Access</source>
        <comment>list badge: step-free access is unknown</comment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Open</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Closed</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Hours</source>
        <comment>list badge: opening hours are unknown</comment>
        <translation type="unfinished"></translation>
    </message>
</context>
<context>
    <name>ToiletListModel</name>
    <message>
        <source>Public toilet</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Wheelchair</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Changing table</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Free</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Open now</source>
        <translation type="unfinished"></translation>
    </message>
</context>
<context>
    <name>UnitFormatter</name>
    <message>
        <source>%1 ft</source>
        <extracomment>Distance in feet, e.g. &quot;800 ft&quot;</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>%1 mi</source>
        <extracomment>Distance in miles, one decimal, e.g. &quot;0.7 mi&quot;</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>%1 m</source>
        <extracomment>Distance in metres, e.g. &quot;350 m&quot;</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>%1 km</source>
        <extracomment>Distance in kilometres, one decimal, e.g. &quot;1.2 km&quot;</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>N</source>
        <extracomment>Compass point: north</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>NE</source>
        <extracomment>Compass point: north-east</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>E</source>
        <extracomment>Compass point: east</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>SE</source>
        <extracomment>Compass point: south-east</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>S</source>
        <extracomment>Compass point: south</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>SW</source>
        <extracomment>Compass point: south-west</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>W</source>
        <extracomment>Compass point: west</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>NW</source>
        <extracomment>Compass point: north-west</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>less than an hour ago</source>
        <extracomment>Cache age. Stored timestamps are only accurate to the hour, so this is the finest age the app can honestly report.</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message numerus="yes">
        <source>%n h ago</source>
        <extracomment>Cache age in whole hours, e.g. &quot;3 h ago&quot;</extracomment>
        <translation>
            <numerusform>%n h ago</numerusform>
            <numerusform>%n h ago</numerusform>
        </translation>
    </message>
    <message>
        <source>1 day ago</source>
        <extracomment>Cache age, exactly one day</extracomment>
        <translation type="unfinished"></translation>
    </message>
    <message numerus="yes">
        <source>%n days ago</source>
        <extracomment>Cache age in whole days, e.g. &quot;5 days ago&quot;</extracomment>
        <translation>
            <numerusform>%n day ago</numerusform>
            <numerusform>%n days ago</numerusform>
        </translation>
    </message>
</context>
</TS>
