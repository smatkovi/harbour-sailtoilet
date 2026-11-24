<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="sv" sourcelanguage="en">
<context>
    <name>AboutPage</name>
    <message>
        <source>About SailToilet</source>
        <translation>Om SailToilet</translation>
    </message>
    <message>
        <source>SailToilet finds public toilets near you using data from OpenStreetMap.</source>
        <translation>SailToilet hittar offentliga toaletter i din närhet med hjälp av data från OpenStreetMap.</translation>
    </message>
    <message>
        <source>Version %1</source>
        <translation>Version %1</translation>
    </message>
    <message>
        <source>What leaves your device</source>
        <translation>Vad som lämnar din enhet</translation>
    </message>
    <message>
        <source>SailToilet contacts exactly two servers, and no others:</source>
        <translation>SailToilet ansluter till exakt två servrar, och inga andra:</translation>
    </message>
    <message>
        <source>overpass-api.de — the Overpass API instance that answers the toilet searches.</source>
        <translation>overpass-api.de — den Overpass API-instans som svarar på sökningarna efter toaletter.</translation>
    </message>
    <message>
        <source>tile.openstreetmap.org — the OpenStreetMap standard map tiles.</source>
        <translation>tile.openstreetmap.org — OpenStreetMaps standardkartor.</translation>
    </message>
    <message>
        <source>Searching</source>
        <translation>Sökning</translation>
    </message>
    <message>
        <source>Each search sends overpass-api.de a rectangle roughly 1 km across around your position — not your exact position. Your position is snapped to a coarse grid first, so the rectangle is the same for everyone in the same neighbourhood, and it is the same rectangle whether your fix is accurate to 5 m or to 500 m.</source>
        <translation>Vid varje sökning skickas en rektangel med en bredd på ungefär 1 km runt din position till overpass-api.de – inte din exakta position. Din position anpassas först till ett grovt rutnät, vilket innebär att rektangeln är densamma för alla i samma område, och den är densamma oavsett om din positionsbestämning har en noggrannhet på 5 m eller 500 m.</translation>
    </message>
    <message>
        <source>The map</source>
        <translation>Kartan</translation>
    </message>
    <message>
        <source>Opening the map sends tile.openstreetmap.org a request for each map tile you look at, as you look at it. Zoomed in, those tiles identify the area you are viewing down to street level — this is more precise than the search rectangle above. Tiles are fetched only for what is on screen; nothing is downloaded ahead of time and there is no offline map.</source>
        <translation>När du öppnar kartan skickas en begäran till tile.openstreetmap.org för varje kartruta du tittar på, i samma ögonblick som du tittar på den. När du zoomar in visar dessa rutor det område du tittar på, ned till gatunivå – detta är mer exakt än sökrektangeln ovan. Kartrutor hämtas endast för det som syns på skärmen; ingenting laddas ner i förväg och det finns ingen offlinekarta.</translation>
    </message>
    <message>
        <source>What is not sent</source>
        <translation>Vad som inte skickas</translation>
    </message>
    <message>
        <source>There is no account, no sign-in, and no identifier of any kind: no device id, no advertising id, no installation id, no cookies. There is no telemetry, no analytics and no crash reporting, and the app bundles no third-party libraries or SDKs. The only code not written for this app is some map-view code reused from the author&apos;s own harbour-sailtide, credited at the end of this page. Nothing is sent anywhere except the two requests described above.</source>
        <translation>Det finns inget konto, ingen inloggning och ingen identifierare av något slag. Inget enhets-ID, inget annons-ID, inget installations-ID, inga cookies. Det finns ingen telemetri, ingen analys och ingen kraschrapportering och appen innehåller inga bibliotek eller SDK:er från tredje part. Den enda kod som inte är skriven för denna app är viss kod för kartvisning som återanvänds från utvecklarens eget projekt ”harbour-sailtide”, vilket anges i slutet av denna sida. Ingenting skickas någonstans förutom de två förfrågningarna som beskrivs ovan.</translation>
    </message>
    <message>
        <source>What is kept on the device</source>
        <translation>Vad som lagras på enheten</translation>
    </message>
    <message>
        <source>Search results are saved on this device for up to 7 days so the app works without a connection, together with the map tiles you have viewed and the last place you searched. Taken together these show where you have been, so they are stored privately to this app and never leave it. &apos;Clear all data&apos; in Settings removes all of it, immediately.</source>
        <translation>Sökresultaten sparas på den här enheten i upp till 7 dagar så att appen fungerar även utan internetuppkoppling, tillsammans med de kartrutor du har visat och den senaste platsen du sökte på. Tillsammans visar dessa var du har varit, så de lagras enbart i den här appen och lämnar den aldrig. Om du väljer ”Rensa all data” i Inställningar raderas allt omedelbart.</translation>
    </message>
    <message>
        <source>Positioning</source>
        <translation>Positionering</translation>
    </message>
    <message>
        <source>Positioning runs only while a screen that needs it is open and in the foreground. Covering the app, switching away, or leaving the page stops it. The app has no background service and never asks for your position when you are not looking at it.</source>
        <translation>Positionsbestämningen pågår endast så länge en skärm som kräver detta är öppen och ligger i förgrunden. Om du minimerar appen, byter till en annan app eller lämnar sidan avbryts den. Appen har ingen bakgrundstjänst och begär aldrig din position när du inte tittar på den.</translation>
    </message>
    <message>
        <source>How accurate is any of this?</source>
        <translation>Hur tillförlitligt är det här egentligen?</translation>
    </message>
    <message>
        <source>Everything shown about a toilet comes from OpenStreetMap volunteers. It may be incomplete, out of date, or simply wrong, and nobody checks it. Verify anything you depend on — particularly step-free access and opening times.</source>
        <translation>All information om toaletterna kommer från frivilliga på OpenStreetMap. Den kan vara ofullständig, inaktuell eller helt enkelt felaktig, och ingen kontrollerar den. Kontrollera alltid de uppgifter du förlitar dig på – särskilt när det gäller tröskelfri tillgång och öppettider.</translation>
    </message>
    <message>
        <source>Opening hours are shown exactly as recorded. The app evaluates only the common patterns of the opening_hours format — 24/7, weekday ranges and lists, and clock-time ranges including ones that run past midnight. Anything else, including public holidays, seasonal rules and sunrise/sunset times, is reported as unknown rather than guessed. The app never claims a toilet is open when it is not certain.</source>
        <translation>Öppettiderna visas exakt så som de har registrerats. Appen tolkar endast de vanliga mönstren i formatet ”opening_hours” – 24/7, intervall och listor för vardagar samt tidsintervall som inkluderar tider efter midnatt. Allt annat, inklusive helgdagar, säsongsregler och tider för soluppgång och solnedgång, rapporteras som okänt istället för att gissas. Appen anger aldrig att en toalett är öppen om det inte är säkert.</translation>
    </message>
    <message>
        <source>Data and licences</source>
        <translation>Data och licenser</translation>
    </message>
    <message>
        <source>Map data © OpenStreetMap contributors, available under the Open Database Licence (ODbL). Toilet data is queried through the public Overpass API instance at overpass-api.de; map tiles are served by the OpenStreetMap Foundation from tile.openstreetmap.org. Neither is affiliated with this app, and both are volunteer-funded services used within their published usage policies.</source>
        <translation>Kartdata © OpenStreetMap-bidragare, tillgängliga under Open Database Licence (ODbL). Data om toaletter hämtas via den offentliga Overpass API-instansen på overpass-api.de; kartrutor tillhandahålls av OpenStreetMap Foundation från tile.openstreetmap.org. Ingen av dessa är knuten till denna app, och båda är volontärfinansierade tjänster som används i enlighet med deras publicerade användarvillkor.</translation>
    </message>
    <message>
        <source>openstreetmap.org/copyright — tap to open in your browser</source>
        <translation>openstreetmap.org/copyright — tryck för att öppna i webbläsaren</translation>
    </message>
    <message>
        <source>This app</source>
        <translation>Denna app</translation>
    </message>
    <message>
        <source>SailToilet is free software under the GNU General Public Licence, version 3. The source code is at gitea.com/Linuxman/harbour-sailtoilet.</source>
        <translation>SailToilet är fri programvara som omfattas av GNU General Public License, version 3. Källkoden finns på gitea.com/Linuxman/harbour-sailtoilet.</translation>
    </message>
    <message>
        <source>The map view is derived from harbour-sailtide by the same author, used under the MIT licence.</source>
        <translation>Kartvyn är hämtad från ”harbour-sailtide” av samma utvecklare och används enligt MIT-licensen.</translation>
    </message>
    <message>
        <source>Along with that rectangle, the server necessarily sees your IP address and, in the request itself, the name and version of this app, that it runs on Sailfish OS, and the address of the project&apos;s website. It can therefore tell roughly where you are and when you asked. This app cannot prevent that, and does not claim to: asking a remote server what is around you means telling it, approximately, where you are.</source>
        <translation>Utöver rektangeln ser servern din IP-adress och, i själva förfrågan, namnet och versionen på den här appen, att den körs på Sailfish OS samt adressen till projektets webbplats. Den kan därför ungefär avgöra var du befinner dig och när du skickade förfrågan. Den här appen kan inte förhindra detta och gör inte heller anspråk på att kunna göra det. Att fråga en fjärrserver vad som finns i din omgivning innebär att man uppger ungefärligt var man befinner sig.</translation>
    </message>
    <message>
        <source>Thanks to %1 for the Swedish translation.</source>
        <extracomment>%1 is the translator&apos;s user name; keep it exactly as it is.</extracomment>
        <translation>Tack till %1 för den svenska översättningen.</translation>
    </message>
</context>
<context>
    <name>CoverPage</name>
    <message>
        <source>saved</source>
        <comment>cover tag: results come from the device&apos;s saved data</comment>
        <translation>Sparat</translation>
    </message>
    <message>
        <source>%1 of %2</source>
        <translation>%1 av %2</translation>
    </message>
    <message>
        <source>No position yet</source>
        <extracomment>Cover status: the app has no location fix yet. Keep it short; the cover is small.</extracomment>
        <translation>Ingen position ännu</translation>
    </message>
    <message>
        <source>Search failed</source>
        <translation>Sökning misslyckades</translation>
    </message>
    <message>
        <source>Searching…</source>
        <translation>Söker…</translation>
    </message>
    <message>
        <source>No toilets found</source>
        <translation>Inga toaletter hittades</translation>
    </message>
    <message>
        <source>Starting…</source>
        <translation>Startar…</translation>
    </message>
    <message>
        <source>No position</source>
        <translation>Ingen position</translation>
    </message>
    <message>
        <source>Not searched yet</source>
        <translation>Ingen sökning ännu</translation>
    </message>
    <message>
        <source>Loading saved results…</source>
        <translation>Läser in sparade resultat…</translation>
    </message>
    <message>
        <source>≈%1</source>
        <comment>approximate distance from a coarse position fix</comment>
        <translation>≈%1</translation>
    </message>
    <message>
        <source>Free</source>
        <translation>Gratis</translation>
    </message>
    <message>
        <source>Charged</source>
        <translation>Kostar</translation>
    </message>
    <message>
        <source>Fee</source>
        <comment>list badge: fee is unknown</comment>
        <translation>Avgift</translation>
    </message>
    <message>
        <source>Step-free</source>
        <translation>Trappfri</translation>
    </message>
    <message>
        <source>Limited</source>
        <translation>Begränsad</translation>
    </message>
    <message>
        <source>Steps</source>
        <translation>Trappor</translation>
    </message>
    <message>
        <source>Access</source>
        <comment>list badge: step-free access is unknown</comment>
        <translation>Tillgänglighet</translation>
    </message>
    <message>
        <source>Hours</source>
        <comment>list badge: opening hours are unknown</comment>
        <translation>Öppettider</translation>
    </message>
    <message>
        <source>Open</source>
        <translation>Öppen</translation>
    </message>
</context>
<context>
    <name>DetailPage</name>
    <message>
        <source>No map app can open locations — coordinates copied</source>
        <translation>Ingen kartapp kan öppna platser — koordinaterna har kopierats</translation>
    </message>
    <message>
        <source>Copy coordinates</source>
        <translation>Kopiera koordinater</translation>
    </message>
    <message>
        <source>Toilet</source>
        <translation>Toalett</translation>
    </message>
    <message>
        <source>This entry is no longer available. It may have been removed from OpenStreetMap, or the saved results were cleared.</source>
        <translation>Den här posten är inte längre tillgänglig. Den kan ha tagits bort från OpenStreetMap, eller så rensades de sparade resultaten.</translation>
    </message>
    <message>
        <source>≈%1</source>
        <comment>approximate distance from a coarse position fix</comment>
        <translation>≈%1</translation>
    </message>
    <message>
        <source>%1 of you (north-referenced)</source>
        <translation>%1 om dig (nordrefererad)</translation>
    </message>
    <message>
        <source>%1 of the map centre (north-referenced)</source>
        <translation>%1 om kartans mitt (nordrefererad)</translation>
    </message>
    <message>
        <source>Distance and direction are from the last known position.</source>
        <translation>Avstånd och riktning är från senast kända position.</translation>
    </message>
    <message>
        <source>Distance and direction are from the map centre you searched, not from your position.</source>
        <translation>Avstånd och riktning räknas från kartans mitt där du sökte, inte från din position.</translation>
    </message>
    <message>
        <source>Opening hours</source>
        <translation>Öppettider</translation>
    </message>
    <message>
        <source>Facilities and access</source>
        <translation>Faciliteter och tillgänglighet</translation>
    </message>
    <message>
        <source>Verify before relying on this. These details come from OpenStreetMap volunteers, may be out of date or wrong, and are not checked by anyone. Where step-free access or opening times matter to you, confirm them another way.</source>
        <translation>Verifiera innan du litar på detta. Uppgifterna kommer från OpenStreetMap-volontärer, kan vara inaktuella eller felaktiga och kontrolleras inte av någon. Om tillgänglighet utan trappor eller öppettider är viktiga för dig, bekräfta dem på annat sätt.</translation>
    </message>
    <message>
        <source>Fee unknown</source>
        <translation>Avgift okänd</translation>
    </message>
    <message>
        <source>Free to use</source>
        <translation>Gratis att använda</translation>
    </message>
    <message>
        <source>Charged</source>
        <translation>Avgiftsbelagd</translation>
    </message>
    <message>
        <source>Step-free access unknown</source>
        <translation>Trappfri tillgänglighet okänd</translation>
    </message>
    <message>
        <source>Step-free access</source>
        <translation>Trappfri tillgänglighet</translation>
    </message>
    <message>
        <source>Limited step-free access</source>
        <translation>Begränsad trappfri tillgänglighet</translation>
    </message>
    <message>
        <source>No step-free access</source>
        <translation>Ingen trappfri tillgänglighet</translation>
    </message>
    <message>
        <source>Changing table unknown</source>
        <translation>Skötbord okänt</translation>
    </message>
    <message>
        <source>Changing table</source>
        <translation>Skötbord</translation>
    </message>
    <message>
        <source>No changing table</source>
        <translation>Inget skötbord</translation>
    </message>
    <message>
        <source>Unisex unknown</source>
        <translation>Unisex okänt</translation>
    </message>
    <message>
        <source>Unisex</source>
        <translation>Unisex</translation>
    </message>
    <message>
        <source>Not unisex</source>
        <translation>Ej unisex</translation>
    </message>
    <message>
        <source>Charge</source>
        <translation>Avgift</translation>
    </message>
    <message>
        <source>Access</source>
        <translation>Tillträde</translation>
    </message>
    <message>
        <source>Men</source>
        <translation>Män</translation>
    </message>
    <message>
        <source>Women</source>
        <translation>Kvinnor</translation>
    </message>
    <message>
        <source>Waste disposal</source>
        <translation>Avfallshantering</translation>
    </message>
    <message>
        <source>Level in the building</source>
        <translation>Våning i byggnaden</translation>
    </message>
    <message>
        <source>Operated by</source>
        <translation>Drivs av</translation>
    </message>
    <message>
        <source>Description</source>
        <translation>Beskrivning</translation>
    </message>
    <message>
        <source>Last checked by a mapper</source>
        <translation>Senast kontrollerad av en kartläggare</translation>
    </message>
    <message>
        <source>Source</source>
        <translation>Källa</translation>
    </message>
    <message>
        <source>OSM %1</source>
        <comment>OSM element type and id, e.g. node/123456</comment>
        <translation>OSM %1</translation>
    </message>
    <message>
        <source>Saved on this device %1</source>
        <translation>Sparat på denna enhet %1</translation>
    </message>
    <message>
        <source>Saved results are kept for up to 7 days and can be cleared in Settings.</source>
        <translation>Resultat sparas i upp till 7 dagar och kan rensas i Inställningar.</translation>
    </message>
    <message>
        <source>Map data © OpenStreetMap contributors, licensed under the ODbL.</source>
        <translation>Kartdata © OpenStreetMap-bidragare, licensierade under ODbL.</translation>
    </message>
    <message>
        <source>Distance from you is from the last known position.</source>
        <translation>Avstånd från dig är från senast kända position.</translation>
    </message>
    <message>
        <source>Open in map app</source>
        <translation>Öppna i kartapp</translation>
    </message>
</context>
<context>
    <name>MainPage</name>
    <message>
        <source>Saved results were reset</source>
        <translation>Sparade resultat har återställts</translation>
    </message>
    <message>
        <source>Showing saved results, updated %1</source>
        <translation>Visar sparade resultat, uppdaterat %1</translation>
    </message>
    <message>
        <source>Retry</source>
        <translation>Försök igen</translation>
    </message>
    <message>
        <source>About</source>
        <translation>Om</translation>
    </message>
    <message>
        <source>Settings</source>
        <translation>Inställningar</translation>
    </message>
    <message>
        <source>Map</source>
        <translation>Karta</translation>
    </message>
    <message>
        <source>Cancel</source>
        <translation>Avbryt</translation>
    </message>
    <message>
        <source>Refresh</source>
        <translation>Uppdatera</translation>
    </message>
    <message>
        <source>Toilets nearby</source>
        <translation>Toaletter i närheten</translation>
    </message>
    <message>
        <source>Acquiring position…</source>
        <translation>Hämtar position…</translation>
    </message>
    <message>
        <source>No position? Open the map and search there.</source>
        <translation>Ingen position? Öppna kartan och sök där.</translation>
    </message>
    <message>
        <source>Open map</source>
        <translation>Öppna karta</translation>
    </message>
    <message>
        <source>Searching within %1…</source>
        <translation>Söker inom %1…</translation>
    </message>
    <message>
        <source>Showing anything already saved on this device first.</source>
        <translation>Visar först allt som redan är sparat på den här enheten.</translation>
    </message>
    <message>
        <source>No toilets within %1</source>
        <translation>Inga toaletter inom %1</translation>
    </message>
    <message>
        <source>OpenStreetMap may simply have none mapped here yet.</source>
        <translation>OpenStreetMap kanske helt enkelt inte har någon registrerad här än.</translation>
    </message>
    <message>
        <source>Widen to %1</source>
        <translation>Utvidga till %1</translation>
    </message>
    <message>
        <source>Nothing matches: %1</source>
        <translation>Inga träffar: %1</translation>
    </message>
    <message numerus="yes">
        <source>%n saved result(s) in range were filtered out.</source>
        <translation>
            <numerusform>%n sparat resultat inom sökradien filtrerades bort.</numerusform>
            <numerusform>%n sparade resultat inom sökradien filtrerades bort.</numerusform>
        </translation>
    </message>
    <message>
        <source>Clear filters</source>
        <translation>Rensa filter</translation>
    </message>
    <message>
        <source>Could not search</source>
        <translation>Kunde inte söka</translation>
    </message>
    <message>
        <source>Starting…</source>
        <translation>Startar…</translation>
    </message>
    <message>
        <source>No position</source>
        <translation>Ingen position</translation>
    </message>
    <message>
        <source>Location is turned off. Turn it on, or open the map and search there.</source>
        <translation>Platstjänsten är avstängd. Slå på den, eller öppna kartan och sök där.</translation>
    </message>
    <message>
        <source>Location is unavailable right now. Open the map and search there.</source>
        <translation>Platstjänsten är inte tillgänglig just nu. Öppna kartan och sök där.</translation>
    </message>
    <message>
        <source>Not searched yet</source>
        <translation>Ingen sökning ännu</translation>
    </message>
    <message>
        <source>Nothing is saved for this area and the server has not been asked.</source>
        <translation>Inget har sparats för det här området och servern har inte blivit tillfrågad.</translation>
    </message>
    <message>
        <source>Search now</source>
        <translation>Sök nu</translation>
    </message>
    <message>
        <source>Unmapped state</source>
        <translation>Okänt tillstånd</translation>
    </message>
</context>
<context>
    <name>MapPage</name>
    <message>
        <source>Search here</source>
        <translation>Sök här</translation>
    </message>
    <message>
        <source>Use my position</source>
        <translation>Använd min position</translation>
    </message>
    <message>
        <source>Refresh</source>
        <translation>Uppdatera</translation>
    </message>
    <message>
        <source>Map tiles temporarily unavailable. Markers and saved results still work.</source>
        <translation>Kartrutor tillfälligt otillgängliga. Markörer och sparade resultat fungerar fortfarande.</translation>
    </message>
    <message>
        <source>Map tiles unavailable offline. Markers and saved results still work.</source>
        <translation>Kartrutor är inte tillgängliga offline. Markörer och sparade resultat fungerar fortfarande.</translation>
    </message>
    <message>
        <source>No toilets in the current results.</source>
        <translation>Inga toaletter i aktuellt resultat.</translation>
    </message>
    <message>
        <source>Map centre search</source>
        <translation>Kartcentrumsök</translation>
    </message>
    <message>
        <source>Not searched yet</source>
        <extracomment>Map status: no search has been made here yet. Same wording as on the main page and the cover.</extracomment>
        <translation>Ingen sökning ännu</translation>
    </message>
    <message>
        <source>Starting…</source>
        <extracomment>Map status while the app is starting up. Same wording as on the main page and the cover.</extracomment>
        <translation>Startar…</translation>
    </message>
    <message>
        <source>Acquiring position…</source>
        <extracomment>Map status while waiting for a location fix. Same wording as on the main page.</extracomment>
        <translation>Hämtar position…</translation>
    </message>
    <message>
        <source>No position</source>
        <extracomment>Map status: the device&apos;s location is not available. Same wording as on the main page and the cover.</extracomment>
        <translation>Ingen position</translation>
    </message>
    <message>
        <source>Loading saved results…</source>
        <extracomment>Map status while previously saved search results are read from the device. Same wording as on the cover.</extracomment>
        <translation>Läser in sparade resultat…</translation>
    </message>
    <message>
        <source>Showing saved results</source>
        <extracomment>Map note while the markers come from saved (offline) results rather than a fresh search.</extracomment>
        <translation>Visar sparade resultat</translation>
    </message>
    <message>
        <source>Searching…</source>
        <extracomment>Map status while a search is running. Same wording as on the cover.</extracomment>
        <translation>Söker…</translation>
    </message>
    <message>
        <source>No new search was made. The app waits a few seconds between searches.</source>
        <extracomment>Shown on the map when the user asked for a search that the app skipped because the previous one was only seconds ago. Nothing was sent, so do not suggest a network, server or connection problem.</extracomment>
        <translation>Ingen ny sökning gjordes. Appen väntar några sekunder mellan sökningarna.</translation>
    </message>
    <message>
        <source>No new search was made. Recent results for this area are already saved. Pull down and tap Refresh to search again.</source>
        <extracomment>Shown on the map when a requested search was skipped because results for this area were saved recently. &quot;Refresh&quot; is the pull-down menu item; use the same translation as that item.</extracomment>
        <translation>Ingen ny sökning gjordes. De senaste resultaten för detta område är redan sparade. Dra neråt och tryck på Uppdatera för att söka igen.</translation>
    </message>
    <message>
        <source>No new search was made.</source>
        <extracomment>Shown on the map when a requested search was not made. States only that fact, with no reason.</extracomment>
        <translation>Ingen ny sökning gjordes.</translation>
    </message>
</context>
<context>
    <name>OpeningHoursRow</name>
    <message>
        <source>Open now</source>
        <translation>Öppen nu</translation>
    </message>
    <message>
        <source>Closed now</source>
        <translation>Stängd nu</translation>
    </message>
    <message>
        <source>Opening hours unknown</source>
        <translation>Öppettider okända</translation>
    </message>
    <message>
        <source>SailToilet understands only common opening-hours patterns. This one it could not evaluate, so the hours are shown exactly as they appear in OpenStreetMap.</source>
        <translation>SailToilet förstår bara vanliga mönster för öppettider. Det här kunde den inte bedöma, så öppettiderna visas exakt som de står i OpenStreetMap.</translation>
    </message>
    <message>
        <source>No opening hours recorded in OpenStreetMap.</source>
        <translation>Inga öppettider registrerade i OpenStreetMap.</translation>
    </message>
</context>
<context>
    <name>RadiusHeader</name>
    <message>
        <source>Within %1</source>
        <translation>Inom %1</translation>
    </message>
    <message>
        <source>Map centre search</source>
        <translation>Kartcentrumsök</translation>
    </message>
    <message numerus="yes">
        <source>%n filter(s) active</source>
        <translation>
            <numerusform>%n filter aktivt</numerusform>
            <numerusform>%n filter aktiva</numerusform>
        </translation>
    </message>
    <message>
        <source>No filters — tap to filter</source>
        <translation>Inga filter — tryck för att filtrera</translation>
    </message>
    <message>
        <source>Use my position</source>
        <translation>Använd min position</translation>
    </message>
</context>
<context>
    <name>SearchController</name>
    <message>
        <source>No connection</source>
        <translation>Ingen anslutning</translation>
    </message>
    <message>
        <source>Secure connection failed — check the device date and time</source>
        <translation>Säker anslutning misslyckades — kontrollera enhetens datum och tid</translation>
    </message>
    <message>
        <source>The map data server is busy — try again in a moment</source>
        <translation>Kartdataservern är upptagen — försök igen om en stund</translation>
    </message>
    <message>
        <source>Too many requests — the server asked us to wait</source>
        <translation>För många förfrågningar — servern bad oss vänta</translation>
    </message>
    <message>
        <source>Retry in under a minute</source>
        <translation>Försök igen om under en minut</translation>
    </message>
    <message numerus="yes">
        <source>Retry in %n minute(s)</source>
        <translation>
            <numerusform>Försök igen om %n minut</numerusform>
            <numerusform>Försök igen om %n minuter</numerusform>
        </translation>
    </message>
    <message>
        <source>The server returned unusable data</source>
        <translation>Servern returnerade oanvändbar data</translation>
    </message>
    <message>
        <source>Could not search — the app has no foreground network access</source>
        <translation>Kunde inte söka — appen har ingen nätverksåtkomst i bakgrunden</translation>
    </message>
    <message>
        <source>Another search is still finishing — try again in a moment</source>
        <translation>En annan sökning håller fortfarande på att slutföras — försök igen om en stund</translation>
    </message>
    <message>
        <source>Could not search (internal error)</source>
        <translation>Kunde inte söka (internt fel)</translation>
    </message>
    <message>
        <source>Could not save results — device storage is not available</source>
        <translation>Kunde inte spara resultaten — enhetens lagring är inte tillgänglig</translation>
    </message>
</context>
<context>
    <name>SettingsPage</name>
    <message>
        <source>Settings</source>
        <translation>Inställningar</translation>
    </message>
    <message>
        <source>Search within</source>
        <translation>Sök inom</translation>
    </message>
    <message>
        <source>Units</source>
        <translation>Enheter</translation>
    </message>
    <message>
        <source>Metric (m, km)</source>
        <translation>Metriska (m, km)</translation>
    </message>
    <message>
        <source>Imperial (ft, mi)</source>
        <translation>Imperiska (ft, mi)</translation>
    </message>
    <message>
        <source>Filters</source>
        <translation>Filter</translation>
    </message>
    <message>
        <source>Wheelchair accessible</source>
        <translation>Rullstolsanpassad</translation>
    </message>
    <message>
        <source>Only confirmed accessible. Toilets tagged &apos;limited&apos;, and those where nobody has recorded step-free access, are hidden.</source>
        <translation>Endast bekräftad tillgänglighet. Toaletter märkta ”Begränsad”, och de där ingen har registrerat trappfri tillgänglighet, är dolda.</translation>
    </message>
    <message>
        <source>Baby changing table</source>
        <translation>Skötbord</translation>
    </message>
    <message>
        <source>Only confirmed. Toilets where nobody has recorded a changing table are hidden.</source>
        <translation>Endast bekräftade. Toaletter där ingen har registrerat ett skötbord är dolda.</translation>
    </message>
    <message>
        <source>Free to use</source>
        <translation>Gratis att använda</translation>
    </message>
    <message>
        <source>Only confirmed free. Toilets where nobody has recorded whether there is a charge are hidden.</source>
        <translation>Endast bekräftat gratis. Toaletter där ingen har noterat om det finns en avgift är dolda.</translation>
    </message>
    <message>
        <source>Open now</source>
        <translation>Öppen nu</translation>
    </message>
    <message>
        <source>Only confirmed open, judged from the opening hours recorded in OpenStreetMap. Toilets with no hours, or hours this app cannot read, are hidden.</source>
        <translation>Endast bekräftat öppet, bedömt utifrån öppettiderna som finns i OpenStreetMap. Toaletter utan tider, eller tider som den här appen inte kan läsa, är dolda.</translation>
    </message>
    <message>
        <source>Saved data</source>
        <translation>Sparad data</translation>
    </message>
    <message>
        <source>Results are saved on this device so the app works without a connection. They are kept for up to 7 days and then discarded. Map tiles you have looked at are cached separately and are cleared with them.</source>
        <translation>Resultaten sparas på den här enheten så appen fungerar utan uppkoppling. De sparas i upp till 7 dagar och tas sedan bort. Kartrutor som du har tittat på cachas separat och tas bort tillsammans med dem.</translation>
    </message>
    <message>
        <source>Clearing saved results</source>
        <translation>Rensar sparade resultat</translation>
    </message>
    <message>
        <source>Clear saved results</source>
        <translation>Rensa sparade resultat</translation>
    </message>
    <message>
        <source>Saved results and the cached map tiles.</source>
        <translation>Sparade resultat och de cachelagrade kartrutorna.</translation>
    </message>
    <message numerus="yes">
        <source>%n saved result(s), about %1 kB, plus the cached map tiles.</source>
        <translation>
            <numerusform>%n sparat resultat, cirka %1 kB, plus de cachelagrade kartrutorna.</numerusform>
            <numerusform>%n sparade resultat, cirka %1 kB, plus de cachelagrade kartrutorna.</numerusform>
        </translation>
    </message>
    <message>
        <source>Clearing everything</source>
        <translation>Rensar allt</translation>
    </message>
    <message>
        <source>Clear all data</source>
        <translation>Rensa all data</translation>
    </message>
    <message>
        <source>Saved results, cached map tiles, and every setting on this page, including the last place you searched.</source>
        <translation>Sparade resultat, cachade kartrutor och alla inställningar på den här sidan, inklusive den senaste platsen du sökte efter.</translation>
    </message>
    <message>
        <source>About and privacy</source>
        <translation>Om och integritet</translation>
    </message>
    <message>
        <source>Search</source>
        <translation>Sök</translation>
    </message>
    <message>
        <source>A larger radius asks the server for a larger area and takes longer.</source>
        <translation>En större radie ber servern om ett större område och tar längre tid.</translation>
    </message>
    <message>
        <source>Clear filters</source>
        <translation>Rensa filter</translation>
    </message>
    <message>
        <source>Matching these filters: %1 of %2 saved results in range.</source>
        <translation>Matchar dessa filter: %1 av %2 sparade resultat inom sökradien.</translation>
    </message>
    <message>
        <source>Display</source>
        <translation>Visning</translation>
    </message>
    <message>
        <source>Language</source>
        <translation>Språk</translation>
    </message>
    <message>
        <source>System default</source>
        <translation>Systemstandard</translation>
    </message>
    <message>
        <source>The new language is used after you close and reopen the app.</source>
        <translation>Det nya språket används när du stänger och öppnar appen igen.</translation>
    </message>
</context>
<context>
    <name>StatusBanner</name>
    <message>
        <source>Dismiss</source>
        <translation>Stäng</translation>
    </message>
</context>
<context>
    <name>ToiletDelegate</name>
    <message>
        <source>≈%1</source>
        <comment>approximate distance from a coarse position fix</comment>
        <translation>≈%1</translation>
    </message>
    <message>
        <source>Free</source>
        <translation>Gratis</translation>
    </message>
    <message>
        <source>Charged</source>
        <translation>Kostar</translation>
    </message>
    <message>
        <source>Fee</source>
        <comment>list badge: fee is unknown</comment>
        <translation>Avgift</translation>
    </message>
    <message>
        <source>Step-free</source>
        <translation>Trappfri</translation>
    </message>
    <message>
        <source>Limited</source>
        <translation>Begränsad</translation>
    </message>
    <message>
        <source>Steps</source>
        <translation>Trappor</translation>
    </message>
    <message>
        <source>Access</source>
        <comment>list badge: step-free access is unknown</comment>
        <translation>Tillgänglighet</translation>
    </message>
    <message>
        <source>Open</source>
        <translation>Öppen</translation>
    </message>
    <message>
        <source>Closed</source>
        <translation>Stängd</translation>
    </message>
    <message>
        <source>Hours</source>
        <comment>list badge: opening hours are unknown</comment>
        <translation>Öppettider</translation>
    </message>
</context>
<context>
    <name>ToiletListModel</name>
    <message>
        <source>Public toilet</source>
        <translation>Offentlig toalett</translation>
    </message>
    <message>
        <source>Wheelchair</source>
        <translation>Rullstol</translation>
    </message>
    <message>
        <source>Changing table</source>
        <translation>Skötbord</translation>
    </message>
    <message>
        <source>Free</source>
        <translation>Gratis</translation>
    </message>
    <message>
        <source>Open now</source>
        <translation>Öppen nu</translation>
    </message>
</context>
<context>
    <name>UnitFormatter</name>
    <message>
        <source>%1 ft</source>
        <extracomment>Distance in feet, e.g. &quot;800 ft&quot;</extracomment>
        <translation>%1 ft</translation>
    </message>
    <message>
        <source>%1 mi</source>
        <extracomment>Distance in miles, one decimal, e.g. &quot;0.7 mi&quot;</extracomment>
        <translation>%1 mi</translation>
    </message>
    <message>
        <source>%1 m</source>
        <extracomment>Distance in metres, e.g. &quot;350 m&quot;</extracomment>
        <translation>%1 m</translation>
    </message>
    <message>
        <source>%1 km</source>
        <extracomment>Distance in kilometres, one decimal, e.g. &quot;1.2 km&quot;</extracomment>
        <translation>%1 km</translation>
    </message>
    <message>
        <source>N</source>
        <extracomment>Compass point: north</extracomment>
        <translation>N</translation>
    </message>
    <message>
        <source>NE</source>
        <extracomment>Compass point: north-east</extracomment>
        <translation>NO</translation>
    </message>
    <message>
        <source>E</source>
        <extracomment>Compass point: east</extracomment>
        <translation>O</translation>
    </message>
    <message>
        <source>SE</source>
        <extracomment>Compass point: south-east</extracomment>
        <translation>SO</translation>
    </message>
    <message>
        <source>S</source>
        <extracomment>Compass point: south</extracomment>
        <translation>S</translation>
    </message>
    <message>
        <source>SW</source>
        <extracomment>Compass point: south-west</extracomment>
        <translation>SV</translation>
    </message>
    <message>
        <source>W</source>
        <extracomment>Compass point: west</extracomment>
        <translation>V</translation>
    </message>
    <message>
        <source>NW</source>
        <extracomment>Compass point: north-west</extracomment>
        <translation>NV</translation>
    </message>
    <message>
        <source>less than an hour ago</source>
        <extracomment>Cache age. Stored timestamps are only accurate to the hour, so this is the finest age the app can honestly report.</extracomment>
        <translation>mindre än en timme sedan</translation>
    </message>
    <message numerus="yes">
        <source>%n h ago</source>
        <extracomment>Cache age in whole hours, e.g. &quot;3 h ago&quot;</extracomment>
        <translation>
            <numerusform>%n t sedan</numerusform>
            <numerusform>%n t sedan</numerusform>
        </translation>
    </message>
    <message>
        <source>1 day ago</source>
        <extracomment>Cache age, exactly one day</extracomment>
        <translation>1 dag sedan</translation>
    </message>
    <message numerus="yes">
        <source>%n days ago</source>
        <extracomment>Cache age in whole days, e.g. &quot;5 days ago&quot;</extracomment>
        <translation>
            <numerusform>%n dag sedan</numerusform>
            <numerusform>%n dagar sedan</numerusform>
        </translation>
    </message>
</context>
</TS>
