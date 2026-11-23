<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="es" sourcelanguage="en">
<context>
    <name>AboutPage</name>
    <message>
        <source>About SailToilet</source>
        <translation>Acerca de SailToilet</translation>
    </message>
    <message>
        <source>SailToilet finds public toilets near you using data from OpenStreetMap.</source>
        <translation>SailToilet encuentra baños públicos cerca de ti con datos de OpenStreetMap.</translation>
    </message>
    <message>
        <source>Version %1</source>
        <translation>Versión %1</translation>
    </message>
    <message>
        <source>What leaves your device</source>
        <translation>Qué sale de tu dispositivo</translation>
    </message>
    <message>
        <source>SailToilet contacts exactly two servers, and no others:</source>
        <translation>SailToilet se conecta exactamente a dos servidores, y a ningún otro:</translation>
    </message>
    <message>
        <source>overpass-api.de — the Overpass API instance that answers the toilet searches.</source>
        <translation>overpass-api.de — la instancia de la API de Overpass que responde a las búsquedas de baños.</translation>
    </message>
    <message>
        <source>tile.openstreetmap.org — the OpenStreetMap standard map tiles.</source>
        <translation>tile.openstreetmap.org — los mosaicos del mapa estándar de OpenStreetMap.</translation>
    </message>
    <message>
        <source>Searching</source>
        <translation>Búsqueda</translation>
    </message>
    <message>
        <source>Each search sends overpass-api.de a rectangle roughly 1 km across around your position — not your exact position. Your position is snapped to a coarse grid first, so the rectangle is the same for everyone in the same neighbourhood, and it is the same rectangle whether your fix is accurate to 5 m or to 500 m.</source>
        <translation>Cada búsqueda envía a overpass-api.de un rectángulo de aproximadamente 1 km de ancho alrededor de tu posición, no tu posición exacta. Antes, tu posición se ajusta a una cuadrícula gruesa, así que el rectángulo es el mismo para todas las personas del mismo barrio, y es el mismo tanto si tu posición tiene una precisión de 5 m como de 500 m.</translation>
    </message>
    <message>
        <source>Along with that rectangle, the server necessarily sees your IP address and, in the request itself, the name and version of this app, that it runs on Sailfish OS, and the address of the project&apos;s website. It can therefore tell roughly where you are and when you asked. This app cannot prevent that, and does not claim to: asking a remote server what is around you means telling it, approximately, where you are.</source>
        <translation>Junto con ese rectángulo, el servidor ve necesariamente tu dirección IP y, en la propia solicitud, el nombre y la versión de esta aplicación, el hecho de que funciona en Sailfish OS y la dirección del sitio web del proyecto. Por tanto, puede saber aproximadamente dónde estás y cuándo preguntaste. Esta aplicación no puede evitarlo, ni pretende hacerlo: preguntar a un servidor remoto qué hay a tu alrededor implica decirle, aproximadamente, dónde estás.</translation>
    </message>
    <message>
        <source>The map</source>
        <translation>El mapa</translation>
    </message>
    <message>
        <source>Opening the map sends tile.openstreetmap.org a request for each map tile you look at, as you look at it. Zoomed in, those tiles identify the area you are viewing down to street level — this is more precise than the search rectangle above. Tiles are fetched only for what is on screen; nothing is downloaded ahead of time and there is no offline map.</source>
        <translation>Al abrir el mapa se envía a tile.openstreetmap.org una solicitud por cada mosaico del mapa que miras, en el momento en que lo miras. Con zoom, esos mosaicos identifican la zona que estás viendo hasta el nivel de calle, lo que es más preciso que el rectángulo de búsqueda anterior. Solo se descargan los mosaicos de lo que hay en pantalla; no se descarga nada por adelantado y no hay mapa sin conexión.</translation>
    </message>
    <message>
        <source>What is not sent</source>
        <translation>Qué no se envía</translation>
    </message>
    <message>
        <source>There is no account, no sign-in, and no identifier of any kind: no device id, no advertising id, no installation id, no cookies. There is no telemetry, no analytics and no crash reporting, and the app bundles no third-party libraries or SDKs. The only code not written for this app is some map-view code reused from the author&apos;s own harbour-sailtide, credited at the end of this page. Nothing is sent anywhere except the two requests described above.</source>
        <translation>No hay cuenta, ni inicio de sesión, ni identificador de ningún tipo: ni identificador del dispositivo, ni de publicidad, ni de instalación, ni cookies. No hay telemetría, ni analíticas, ni informes de fallos, y la aplicación no incluye bibliotecas ni SDK de terceros. El único código que no se escribió para esta aplicación es parte del código de la vista del mapa, reutilizado de harbour-sailtide, del mismo autor, y acreditado al final de esta página. No se envía nada a ningún sitio, salvo las dos solicitudes descritas arriba.</translation>
    </message>
    <message>
        <source>What is kept on the device</source>
        <translation>Qué se guarda en el dispositivo</translation>
    </message>
    <message>
        <source>Search results are saved on this device for up to 7 days so the app works without a connection, together with the map tiles you have viewed and the last place you searched. Taken together these show where you have been, so they are stored privately to this app and never leave it. &apos;Clear all data&apos; in Settings removes all of it, immediately.</source>
        <translation>Los resultados de búsqueda se guardan en este dispositivo hasta 7 días para que la aplicación funcione sin conexión, junto con los mosaicos del mapa que has visto y el último lugar donde buscaste. En conjunto muestran dónde has estado, así que se guardan de forma privada para esta aplicación y nunca salen de ella. «Borrar todos los datos», en Ajustes, lo elimina todo de inmediato.</translation>
    </message>
    <message>
        <source>Positioning</source>
        <translation>Ubicación</translation>
    </message>
    <message>
        <source>Positioning runs only while a screen that needs it is open and in the foreground. Covering the app, switching away, or leaving the page stops it. The app has no background service and never asks for your position when you are not looking at it.</source>
        <translation>La ubicación solo se usa mientras está abierta y en primer plano una pantalla que la necesita. Minimizar la aplicación, cambiar a otra o salir de la página la detiene. La aplicación no tiene ningún servicio en segundo plano y nunca pide tu posición cuando no la estás mirando.</translation>
    </message>
    <message>
        <source>How accurate is any of this?</source>
        <translation>¿Qué fiabilidad tiene todo esto?</translation>
    </message>
    <message>
        <source>Everything shown about a toilet comes from OpenStreetMap volunteers. It may be incomplete, out of date, or simply wrong, and nobody checks it. Verify anything you depend on — particularly step-free access and opening times.</source>
        <translation>Todo lo que se muestra sobre un baño procede de voluntarios de OpenStreetMap. Puede estar incompleto, desactualizado o simplemente ser incorrecto, y nadie lo comprueba. Verifica todo aquello de lo que dependas, sobre todo el acceso sin escalones y el horario.</translation>
    </message>
    <message>
        <source>Opening hours are shown exactly as recorded. The app evaluates only the common patterns of the opening_hours format — 24/7, weekday ranges and lists, and clock-time ranges including ones that run past midnight. Anything else, including public holidays, seasonal rules and sunrise/sunset times, is reported as unknown rather than guessed. The app never claims a toilet is open when it is not certain.</source>
        <translation>El horario se muestra exactamente como está registrado. La aplicación solo interpreta los patrones habituales del formato opening_hours: 24/7, rangos y listas de días de la semana, y rangos horarios, incluidos los que pasan de medianoche. Todo lo demás, incluidos festivos, reglas de temporada y horas de amanecer y atardecer, se indica como desconocido en lugar de suponerlo. La aplicación nunca afirma que un baño está abierto si no está segura.</translation>
    </message>
    <message>
        <source>Data and licences</source>
        <translation>Datos y licencias</translation>
    </message>
    <message>
        <source>Map data © OpenStreetMap contributors, available under the Open Database Licence (ODbL). Toilet data is queried through the public Overpass API instance at overpass-api.de; map tiles are served by the OpenStreetMap Foundation from tile.openstreetmap.org. Neither is affiliated with this app, and both are volunteer-funded services used within their published usage policies.</source>
        <translation>Datos del mapa © colaboradores de OpenStreetMap, disponibles bajo la Open Database Licence (ODbL). Los datos de baños se consultan a través de la instancia pública de la API de Overpass en overpass-api.de; los mosaicos del mapa los sirve la OpenStreetMap Foundation desde tile.openstreetmap.org. Ninguno de los dos está afiliado a esta aplicación, y ambos son servicios financiados por voluntarios que se usan dentro de sus políticas de uso publicadas.</translation>
    </message>
    <message>
        <source>openstreetmap.org/copyright — tap to open in your browser</source>
        <translation>openstreetmap.org/copyright — toca para abrirlo en el navegador</translation>
    </message>
    <message>
        <source>This app</source>
        <translation>Esta aplicación</translation>
    </message>
    <message>
        <source>SailToilet is free software under the GNU General Public Licence, version 3. The source code is at gitea.com/Linuxman/harbour-sailtoilet.</source>
        <translation>SailToilet es software libre bajo la Licencia Pública General de GNU, versión 3. El código fuente está en gitea.com/Linuxman/harbour-sailtoilet.</translation>
    </message>
    <message>
        <source>The map view is derived from harbour-sailtide by the same author, used under the MIT licence.</source>
        <translation>La vista del mapa deriva de harbour-sailtide, del mismo autor, y se usa bajo la licencia MIT.</translation>
    </message>
    <message>
        <source>Thanks to %1 for the Swedish translation.</source>
        <extracomment>%1 is the translator&apos;s user name; keep it exactly as it is.</extracomment>
        <translation>Gracias a %1 por la traducción al sueco.</translation>
    </message>
</context>
<context>
    <name>CoverPage</name>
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
        <translation>De pago</translation>
    </message>
    <message>
        <source>Fee</source>
        <comment>list badge: fee is unknown</comment>
        <translation>Precio</translation>
    </message>
    <message>
        <source>Step-free</source>
        <translation>Sin escalones</translation>
    </message>
    <message>
        <source>Limited</source>
        <translation>Limitado</translation>
    </message>
    <message>
        <source>Steps</source>
        <translation>Escalones</translation>
    </message>
    <message>
        <source>Access</source>
        <comment>list badge: step-free access is unknown</comment>
        <translation>Acceso</translation>
    </message>
    <message>
        <source>Hours</source>
        <comment>list badge: opening hours are unknown</comment>
        <translation>Horario</translation>
    </message>
    <message>
        <source>Open</source>
        <translation>Abierto</translation>
    </message>
    <message>
        <source>saved</source>
        <comment>cover tag: results come from the device&apos;s saved data</comment>
        <translation>guardado</translation>
    </message>
    <message>
        <source>%1 of %2</source>
        <translation>%1 de %2</translation>
    </message>
    <message>
        <source>Starting…</source>
        <translation>Iniciando…</translation>
    </message>
    <message>
        <source>No position</source>
        <translation>Sin posición</translation>
    </message>
    <message>
        <source>No position yet</source>
        <extracomment>Cover status: the app has no location fix yet. Keep it short; the cover is small.</extracomment>
        <translation>Aún sin posición</translation>
    </message>
    <message>
        <source>Loading saved results…</source>
        <translation>Cargando resultados guardados…</translation>
    </message>
    <message>
        <source>Searching…</source>
        <translation>Buscando…</translation>
    </message>
    <message>
        <source>Not searched yet</source>
        <translation>Aún no se ha buscado</translation>
    </message>
    <message>
        <source>No toilets found</source>
        <translation>No se encontraron baños</translation>
    </message>
    <message>
        <source>Search failed</source>
        <translation>Búsqueda fallida</translation>
    </message>
</context>
<context>
    <name>DetailPage</name>
    <message>
        <source>No map app can open locations — coordinates copied</source>
        <translation>Ninguna aplicación de mapas puede abrir ubicaciones; se han copiado las coordenadas</translation>
    </message>
    <message>
        <source>Open in map app</source>
        <translation>Abrir en la aplicación de mapas</translation>
    </message>
    <message>
        <source>Copy coordinates</source>
        <translation>Copiar coordenadas</translation>
    </message>
    <message>
        <source>Toilet</source>
        <translation>Baño</translation>
    </message>
    <message>
        <source>This entry is no longer available. It may have been removed from OpenStreetMap, or the saved results were cleared.</source>
        <translation>Esta entrada ya no está disponible. Puede que se haya eliminado de OpenStreetMap o que se hayan borrado los resultados guardados.</translation>
    </message>
    <message>
        <source>≈%1</source>
        <comment>approximate distance from a coarse position fix</comment>
        <translation>≈%1</translation>
    </message>
    <message>
        <source>%1 of you (north-referenced)</source>
        <translation>Al %1 de ti (respecto al norte)</translation>
    </message>
    <message>
        <source>%1 of the map centre (north-referenced)</source>
        <translation>Al %1 del centro del mapa (respecto al norte)</translation>
    </message>
    <message>
        <source>Distance and direction are from the map centre you searched, not from your position.</source>
        <translation>La distancia y la dirección se calculan desde el centro del mapa donde buscaste, no desde tu posición.</translation>
    </message>
    <message>
        <source>Distance from you is from the last known position.</source>
        <translation>La distancia hasta ti se calcula desde la última posición conocida.</translation>
    </message>
    <message>
        <source>Distance and direction are from the last known position.</source>
        <translation>La distancia y la dirección se calculan desde la última posición conocida.</translation>
    </message>
    <message>
        <source>Opening hours</source>
        <translation>Horario</translation>
    </message>
    <message>
        <source>Facilities and access</source>
        <translation>Instalaciones y acceso</translation>
    </message>
    <message>
        <source>Verify before relying on this. These details come from OpenStreetMap volunteers, may be out of date or wrong, and are not checked by anyone. Where step-free access or opening times matter to you, confirm them another way.</source>
        <translation>Compruébalo antes de confiar en ello. Estos datos proceden de voluntarios de OpenStreetMap, pueden estar desactualizados o ser incorrectos, y nadie los revisa. Si te importan el acceso sin escalones o el horario, confírmalos por otra vía.</translation>
    </message>
    <message>
        <source>Fee unknown</source>
        <translation>Precio desconocido</translation>
    </message>
    <message>
        <source>Free to use</source>
        <translation>Gratuito</translation>
    </message>
    <message>
        <source>Charged</source>
        <translation>De pago</translation>
    </message>
    <message>
        <source>Step-free access unknown</source>
        <translation>Acceso sin escalones: desconocido</translation>
    </message>
    <message>
        <source>Step-free access</source>
        <translation>Acceso sin escalones</translation>
    </message>
    <message>
        <source>Limited step-free access</source>
        <translation>Acceso sin escalones limitado</translation>
    </message>
    <message>
        <source>No step-free access</source>
        <translation>Acceso con escalones</translation>
    </message>
    <message>
        <source>Changing table unknown</source>
        <translation>Cambiador: desconocido</translation>
    </message>
    <message>
        <source>Changing table</source>
        <translation>Cambiador</translation>
    </message>
    <message>
        <source>No changing table</source>
        <translation>Sin cambiador</translation>
    </message>
    <message>
        <source>Unisex unknown</source>
        <translation>Unisex: desconocido</translation>
    </message>
    <message>
        <source>Unisex</source>
        <translation>Unisex</translation>
    </message>
    <message>
        <source>Not unisex</source>
        <translation>No unisex</translation>
    </message>
    <message>
        <source>Charge</source>
        <translation>Precio</translation>
    </message>
    <message>
        <source>Access</source>
        <translation>Acceso</translation>
    </message>
    <message>
        <source>Men</source>
        <translation>Hombres</translation>
    </message>
    <message>
        <source>Women</source>
        <translation>Mujeres</translation>
    </message>
    <message>
        <source>Waste disposal</source>
        <translation>Eliminación de residuos</translation>
    </message>
    <message>
        <source>Level in the building</source>
        <translation>Planta del edificio</translation>
    </message>
    <message>
        <source>Operated by</source>
        <translation>Gestionado por</translation>
    </message>
    <message>
        <source>Description</source>
        <translation>Descripción</translation>
    </message>
    <message>
        <source>Last checked by a mapper</source>
        <translation>Última comprobación de un mapeador</translation>
    </message>
    <message>
        <source>Source</source>
        <translation>Fuente</translation>
    </message>
    <message>
        <source>OSM %1</source>
        <comment>OSM element type and id, e.g. node/123456</comment>
        <translation>OSM %1</translation>
    </message>
    <message>
        <source>Saved on this device %1</source>
        <translation>Guardado en este dispositivo %1</translation>
    </message>
    <message>
        <source>Saved results are kept for up to 7 days and can be cleared in Settings.</source>
        <translation>Los resultados guardados se conservan hasta 7 días y se pueden borrar en Ajustes.</translation>
    </message>
    <message>
        <source>Map data © OpenStreetMap contributors, licensed under the ODbL.</source>
        <translation>Datos del mapa © colaboradores de OpenStreetMap, con licencia ODbL.</translation>
    </message>
</context>
<context>
    <name>MainPage</name>
    <message>
        <source>Saved results were reset</source>
        <translation>Se restablecieron los resultados guardados</translation>
    </message>
    <message>
        <source>Showing saved results, updated %1</source>
        <translation>Mostrando resultados guardados, actualizados %1</translation>
    </message>
    <message>
        <source>Retry</source>
        <translation>Reintentar</translation>
    </message>
    <message>
        <source>About</source>
        <translation>Acerca de</translation>
    </message>
    <message>
        <source>Settings</source>
        <translation>Ajustes</translation>
    </message>
    <message>
        <source>Map</source>
        <translation>Mapa</translation>
    </message>
    <message>
        <source>Cancel</source>
        <translation>Cancelar</translation>
    </message>
    <message>
        <source>Refresh</source>
        <translation>Actualizar</translation>
    </message>
    <message>
        <source>Toilets nearby</source>
        <translation>Baños cercanos</translation>
    </message>
    <message>
        <source>Starting…</source>
        <translation>Iniciando…</translation>
    </message>
    <message>
        <source>Acquiring position…</source>
        <translation>Obteniendo posición…</translation>
    </message>
    <message>
        <source>No position? Open the map and search there.</source>
        <translation>¿Sin posición? Abre el mapa y busca allí.</translation>
    </message>
    <message>
        <source>Open map</source>
        <translation>Abrir mapa</translation>
    </message>
    <message>
        <source>No position</source>
        <translation>Sin posición</translation>
    </message>
    <message>
        <source>Location is turned off. Turn it on, or open the map and search there.</source>
        <translation>La ubicación está desactivada. Actívala o abre el mapa y busca allí.</translation>
    </message>
    <message>
        <source>Location is unavailable right now. Open the map and search there.</source>
        <translation>La ubicación no está disponible ahora. Abre el mapa y busca allí.</translation>
    </message>
    <message>
        <source>Searching within %1…</source>
        <translation>Buscando a menos de %1…</translation>
    </message>
    <message>
        <source>Showing anything already saved on this device first.</source>
        <translation>Primero se muestra lo que ya está guardado en este dispositivo.</translation>
    </message>
    <message>
        <source>Nothing matches: %1</source>
        <translation>Nada coincide: %1</translation>
    </message>
    <message numerus="yes">
        <source>%n saved result(s) in range were filtered out.</source>
        <translation>
            <numerusform>Los filtros ocultan %n resultado guardado dentro del radio.</numerusform>
            <numerusform>Los filtros ocultan %n resultados guardados dentro del radio.</numerusform>
        </translation>
    </message>
    <message>
        <source>Clear filters</source>
        <translation>Quitar filtros</translation>
    </message>
    <message>
        <source>No toilets within %1</source>
        <translation>No hay baños a menos de %1</translation>
    </message>
    <message>
        <source>OpenStreetMap may simply have none mapped here yet.</source>
        <translation>Puede que OpenStreetMap aún no tenga ninguno registrado aquí.</translation>
    </message>
    <message>
        <source>Widen to %1</source>
        <translation>Ampliar a %1</translation>
    </message>
    <message>
        <source>Not searched yet</source>
        <translation>Aún no se ha buscado</translation>
    </message>
    <message>
        <source>Nothing is saved for this area and the server has not been asked.</source>
        <translation>No hay nada guardado para esta zona y no se ha consultado al servidor.</translation>
    </message>
    <message>
        <source>Search now</source>
        <translation>Buscar ahora</translation>
    </message>
    <message>
        <source>Could not search</source>
        <translation>No se pudo buscar</translation>
    </message>
    <message>
        <source>Unmapped state</source>
        <translation>Estado desconocido</translation>
    </message>
</context>
<context>
    <name>MapPage</name>
    <message>
        <source>Map centre search</source>
        <translation>Búsqueda desde el centro del mapa</translation>
    </message>
    <message>
        <source>Search here</source>
        <translation>Buscar aquí</translation>
    </message>
    <message>
        <source>Use my position</source>
        <translation>Usar mi posición</translation>
    </message>
    <message>
        <source>Refresh</source>
        <translation>Actualizar</translation>
    </message>
    <message>
        <source>Starting…</source>
        <extracomment>Map status while the app is starting up. Same wording as on the main page and the cover.</extracomment>
        <translation>Iniciando…</translation>
    </message>
    <message>
        <source>Acquiring position…</source>
        <extracomment>Map status while waiting for a location fix. Same wording as on the main page.</extracomment>
        <translation>Obteniendo posición…</translation>
    </message>
    <message>
        <source>No position</source>
        <extracomment>Map status: the device&apos;s location is not available. Same wording as on the main page and the cover.</extracomment>
        <translation>Sin posición</translation>
    </message>
    <message>
        <source>Loading saved results…</source>
        <extracomment>Map status while previously saved search results are read from the device. Same wording as on the cover.</extracomment>
        <translation>Cargando resultados guardados…</translation>
    </message>
    <message>
        <source>Not searched yet</source>
        <extracomment>Map status: no search has been made here yet. Same wording as on the main page and the cover.</extracomment>
        <translation>Aún no se ha buscado</translation>
    </message>
    <message>
        <source>Searching…</source>
        <extracomment>Map status while a search is running. Same wording as on the cover.</extracomment>
        <translation>Buscando…</translation>
    </message>
    <message>
        <source>No new search was made. The app waits a few seconds between searches.</source>
        <extracomment>Shown on the map when the user asked for a search that the app skipped because the previous one was only seconds ago. Nothing was sent, so do not suggest a network, server or connection problem.</extracomment>
        <translation>No se hizo una búsqueda nueva. La aplicación espera unos segundos entre búsquedas.</translation>
    </message>
    <message>
        <source>No new search was made. Recent results for this area are already saved. Pull down and tap Refresh to search again.</source>
        <extracomment>Shown on the map when a requested search was skipped because results for this area were saved recently. &quot;Refresh&quot; is the pull-down menu item; use the same translation as that item.</extracomment>
        <translation>No se hizo una búsqueda nueva. Ya hay resultados recientes guardados para esta zona. Desliza hacia abajo y toca Actualizar para buscar de nuevo.</translation>
    </message>
    <message>
        <source>No new search was made.</source>
        <extracomment>Shown on the map when a requested search was not made. States only that fact, with no reason.</extracomment>
        <translation>No se hizo una búsqueda nueva.</translation>
    </message>
    <message>
        <source>Showing saved results</source>
        <extracomment>Map note while the markers come from saved (offline) results rather than a fresh search.</extracomment>
        <translation>Mostrando resultados guardados</translation>
    </message>
    <message>
        <source>No toilets in the current results.</source>
        <translation>No hay baños en los resultados actuales.</translation>
    </message>
    <message>
        <source>Map tiles temporarily unavailable. Markers and saved results still work.</source>
        <translation>Los mosaicos del mapa no están disponibles temporalmente. Los marcadores y los resultados guardados siguen funcionando.</translation>
    </message>
    <message>
        <source>Map tiles unavailable offline. Markers and saved results still work.</source>
        <translation>Los mosaicos del mapa no están disponibles sin conexión. Los marcadores y los resultados guardados siguen funcionando.</translation>
    </message>
</context>
<context>
    <name>OpeningHoursRow</name>
    <message>
        <source>Open now</source>
        <translation>Abierto ahora</translation>
    </message>
    <message>
        <source>Closed now</source>
        <translation>Cerrado ahora</translation>
    </message>
    <message>
        <source>Opening hours unknown</source>
        <translation>Horario desconocido</translation>
    </message>
    <message>
        <source>SailToilet understands only common opening-hours patterns. This one it could not evaluate, so the hours are shown exactly as they appear in OpenStreetMap.</source>
        <translation>SailToilet solo entiende los patrones de horario habituales. Este no lo ha podido interpretar, así que el horario se muestra tal como aparece en OpenStreetMap.</translation>
    </message>
    <message>
        <source>No opening hours recorded in OpenStreetMap.</source>
        <translation>No hay horario registrado en OpenStreetMap.</translation>
    </message>
</context>
<context>
    <name>RadiusHeader</name>
    <message>
        <source>Within %1</source>
        <translation>A menos de %1</translation>
    </message>
    <message numerus="yes">
        <source>%n filter(s) active</source>
        <translation>
            <numerusform>%n filtro activo</numerusform>
            <numerusform>%n filtros activos</numerusform>
        </translation>
    </message>
    <message>
        <source>No filters — tap to filter</source>
        <translation>Sin filtros — toca para filtrar</translation>
    </message>
    <message>
        <source>Map centre search</source>
        <translation>Búsqueda desde el centro del mapa</translation>
    </message>
    <message>
        <source>Use my position</source>
        <translation>Usar mi posición</translation>
    </message>
</context>
<context>
    <name>SearchController</name>
    <message>
        <source>Retry in under a minute</source>
        <translation>Reintentar en menos de un minuto</translation>
    </message>
    <message numerus="yes">
        <source>Retry in %n minute(s)</source>
        <translation>
            <numerusform>Reintentar en %n minuto</numerusform>
            <numerusform>Reintentar en %n minutos</numerusform>
        </translation>
    </message>
    <message>
        <source>No connection</source>
        <translation>Sin conexión</translation>
    </message>
    <message>
        <source>Secure connection failed — check the device date and time</source>
        <translation>Falló la conexión segura — comprueba la fecha y la hora del dispositivo</translation>
    </message>
    <message>
        <source>The map data server is busy — try again in a moment</source>
        <translation>El servidor de datos del mapa está ocupado — inténtalo de nuevo en un momento</translation>
    </message>
    <message>
        <source>Too many requests — the server asked us to wait</source>
        <translation>Demasiadas solicitudes — el servidor ha pedido esperar</translation>
    </message>
    <message>
        <source>The server returned unusable data</source>
        <translation>El servidor devolvió datos inservibles</translation>
    </message>
    <message>
        <source>Could not search — the app has no foreground network access</source>
        <translation>No se pudo buscar — la aplicación solo usa la red en primer plano</translation>
    </message>
    <message>
        <source>Another search is still finishing — try again in a moment</source>
        <translation>Aún está terminando otra búsqueda — inténtalo de nuevo en un momento</translation>
    </message>
    <message>
        <source>Could not search (internal error)</source>
        <translation>No se pudo buscar (error interno)</translation>
    </message>
    <message>
        <source>Could not save results — device storage is not available</source>
        <translation>No se pudieron guardar los resultados — el almacenamiento del dispositivo no está disponible</translation>
    </message>
</context>
<context>
    <name>SettingsPage</name>
    <message>
        <source>Settings</source>
        <translation>Ajustes</translation>
    </message>
    <message>
        <source>Search</source>
        <translation>Búsqueda</translation>
    </message>
    <message>
        <source>Search within</source>
        <translation>Buscar a menos de</translation>
    </message>
    <message>
        <source>A larger radius asks the server for a larger area and takes longer.</source>
        <translation>Un radio mayor pide al servidor una zona más grande y tarda más.</translation>
    </message>
    <message>
        <source>Filters</source>
        <translation>Filtros</translation>
    </message>
    <message>
        <source>Wheelchair accessible</source>
        <translation>Accesible en silla de ruedas</translation>
    </message>
    <message>
        <source>Only confirmed accessible. Toilets tagged &apos;limited&apos;, and those where nobody has recorded step-free access, are hidden.</source>
        <translation>Solo accesibles confirmados. Se ocultan los baños marcados como «limitado» y aquellos en los que nadie ha registrado si hay acceso sin escalones.</translation>
    </message>
    <message>
        <source>Baby changing table</source>
        <translation>Cambiador para bebés</translation>
    </message>
    <message>
        <source>Only confirmed. Toilets where nobody has recorded a changing table are hidden.</source>
        <translation>Solo confirmados. Se ocultan los baños en los que nadie ha registrado un cambiador.</translation>
    </message>
    <message>
        <source>Free to use</source>
        <translation>Gratuito</translation>
    </message>
    <message>
        <source>Only confirmed free. Toilets where nobody has recorded whether there is a charge are hidden.</source>
        <translation>Solo gratuitos confirmados. Se ocultan los baños en los que nadie ha registrado si son de pago.</translation>
    </message>
    <message>
        <source>Open now</source>
        <translation>Abierto ahora</translation>
    </message>
    <message>
        <source>Only confirmed open, judged from the opening hours recorded in OpenStreetMap. Toilets with no hours, or hours this app cannot read, are hidden.</source>
        <translation>Solo abiertos confirmados, según el horario registrado en OpenStreetMap. Se ocultan los baños sin horario o con un horario que esta aplicación no sabe interpretar.</translation>
    </message>
    <message>
        <source>Clear filters</source>
        <translation>Quitar filtros</translation>
    </message>
    <message>
        <source>Matching these filters: %1 of %2 saved results in range.</source>
        <translation>Coinciden con estos filtros: %1 de %2 resultados guardados dentro del radio.</translation>
    </message>
    <message>
        <source>Display</source>
        <translation>Visualización</translation>
    </message>
    <message>
        <source>Units</source>
        <translation>Unidades</translation>
    </message>
    <message>
        <source>Metric (m, km)</source>
        <translation>Métrico (m, km)</translation>
    </message>
    <message>
        <source>Imperial (ft, mi)</source>
        <translation>Imperial (ft, mi)</translation>
    </message>
    <message>
        <source>Saved data</source>
        <translation>Datos guardados</translation>
    </message>
    <message>
        <source>Results are saved on this device so the app works without a connection. They are kept for up to 7 days and then discarded. Map tiles you have looked at are cached separately and are cleared with them.</source>
        <translation>Los resultados se guardan en este dispositivo para que la aplicación funcione sin conexión. Se conservan hasta 7 días y después se descartan. Los mosaicos del mapa que has visto se guardan en caché por separado y se borran con ellos.</translation>
    </message>
    <message>
        <source>Clearing saved results</source>
        <translation>Borrando resultados guardados</translation>
    </message>
    <message>
        <source>Clear saved results</source>
        <translation>Borrar resultados guardados</translation>
    </message>
    <message>
        <source>Saved results and the cached map tiles.</source>
        <translation>Resultados guardados y mosaicos del mapa en caché.</translation>
    </message>
    <message numerus="yes">
        <source>%n saved result(s), about %1 kB, plus the cached map tiles.</source>
        <translation>
            <numerusform>%n resultado guardado, unos %1 kB, más los mosaicos del mapa en caché.</numerusform>
            <numerusform>%n resultados guardados, unos %1 kB, más los mosaicos del mapa en caché.</numerusform>
        </translation>
    </message>
    <message>
        <source>Clearing everything</source>
        <translation>Borrando todo</translation>
    </message>
    <message>
        <source>Clear all data</source>
        <translation>Borrar todos los datos</translation>
    </message>
    <message>
        <source>Saved results, cached map tiles, and every setting on this page, including the last place you searched.</source>
        <translation>Resultados guardados, mosaicos del mapa en caché y todos los ajustes de esta página, incluido el último lugar donde buscaste.</translation>
    </message>
    <message>
        <source>About and privacy</source>
        <translation>Acerca de y privacidad</translation>
    </message>
    <message>
        <source>Language</source>
        <translation>Idioma</translation>
    </message>
    <message>
        <source>System default</source>
        <translation>Predeterminado del sistema</translation>
    </message>
    <message>
        <source>The new language is used after you close and reopen the app.</source>
        <translation>El nuevo idioma se usará cuando cierres y vuelvas a abrir la aplicación.</translation>
    </message>
</context>
<context>
    <name>StatusBanner</name>
    <message>
        <source>Dismiss</source>
        <translation>Descartar</translation>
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
        <translation>De pago</translation>
    </message>
    <message>
        <source>Fee</source>
        <comment>list badge: fee is unknown</comment>
        <translation>Precio</translation>
    </message>
    <message>
        <source>Step-free</source>
        <translation>Sin escalones</translation>
    </message>
    <message>
        <source>Limited</source>
        <translation>Limitado</translation>
    </message>
    <message>
        <source>Steps</source>
        <translation>Escalones</translation>
    </message>
    <message>
        <source>Access</source>
        <comment>list badge: step-free access is unknown</comment>
        <translation>Acceso</translation>
    </message>
    <message>
        <source>Open</source>
        <translation>Abierto</translation>
    </message>
    <message>
        <source>Closed</source>
        <translation>Cerrado</translation>
    </message>
    <message>
        <source>Hours</source>
        <comment>list badge: opening hours are unknown</comment>
        <translation>Horario</translation>
    </message>
</context>
<context>
    <name>ToiletListModel</name>
    <message>
        <source>Public toilet</source>
        <translation>Baño público</translation>
    </message>
    <message>
        <source>Wheelchair</source>
        <translation>Silla de ruedas</translation>
    </message>
    <message>
        <source>Changing table</source>
        <translation>Cambiador</translation>
    </message>
    <message>
        <source>Free</source>
        <translation>Gratis</translation>
    </message>
    <message>
        <source>Open now</source>
        <translation>Abierto ahora</translation>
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
        <translation>NE</translation>
    </message>
    <message>
        <source>E</source>
        <extracomment>Compass point: east</extracomment>
        <translation>E</translation>
    </message>
    <message>
        <source>SE</source>
        <extracomment>Compass point: south-east</extracomment>
        <translation>SE</translation>
    </message>
    <message>
        <source>S</source>
        <extracomment>Compass point: south</extracomment>
        <translation>S</translation>
    </message>
    <message>
        <source>SW</source>
        <extracomment>Compass point: south-west</extracomment>
        <translation>SO</translation>
    </message>
    <message>
        <source>W</source>
        <extracomment>Compass point: west</extracomment>
        <translation>O</translation>
    </message>
    <message>
        <source>NW</source>
        <extracomment>Compass point: north-west</extracomment>
        <translation>NO</translation>
    </message>
    <message>
        <source>less than an hour ago</source>
        <extracomment>Cache age. Stored timestamps are only accurate to the hour, so this is the finest age the app can honestly report.</extracomment>
        <translation>hace menos de una hora</translation>
    </message>
    <message numerus="yes">
        <source>%n h ago</source>
        <extracomment>Cache age in whole hours, e.g. &quot;3 h ago&quot;</extracomment>
        <translation>
            <numerusform>hace %n h</numerusform>
            <numerusform>hace %n h</numerusform>
        </translation>
    </message>
    <message>
        <source>1 day ago</source>
        <extracomment>Cache age, exactly one day</extracomment>
        <translation>hace 1 día</translation>
    </message>
    <message numerus="yes">
        <source>%n days ago</source>
        <extracomment>Cache age in whole days, e.g. &quot;5 days ago&quot;</extracomment>
        <translation>
            <numerusform>hace %n día</numerusform>
            <numerusform>hace %n días</numerusform>
        </translation>
    </message>
</context>
</TS>
