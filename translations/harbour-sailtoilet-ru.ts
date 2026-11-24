<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="ru" sourcelanguage="en">
<context>
    <name>AboutPage</name>
    <message>
        <source>About SailToilet</source>
        <translation>О приложении SailToilet</translation>
    </message>
    <message>
        <source>SailToilet finds public toilets near you using data from OpenStreetMap.</source>
        <translation>SailToilet находит общественные туалеты рядом с вами по данным OpenStreetMap.</translation>
    </message>
    <message>
        <source>Version %1</source>
        <translation>Версия %1</translation>
    </message>
    <message>
        <source>What leaves your device</source>
        <translation>Что покидает ваше устройство</translation>
    </message>
    <message>
        <source>SailToilet contacts exactly two servers, and no others:</source>
        <translation>SailToilet обращается ровно к двум серверам и ни к каким другим:</translation>
    </message>
    <message>
        <source>overpass-api.de — the Overpass API instance that answers the toilet searches.</source>
        <translation>overpass-api.de — сервер Overpass API, который выполняет поиск туалетов.</translation>
    </message>
    <message>
        <source>tile.openstreetmap.org — the OpenStreetMap standard map tiles.</source>
        <translation>tile.openstreetmap.org — стандартные фрагменты карты OpenStreetMap.</translation>
    </message>
    <message>
        <source>Searching</source>
        <translation>Поиск</translation>
    </message>
    <message>
        <source>Each search sends overpass-api.de a rectangle roughly 1 km across around your position — not your exact position. Your position is snapped to a coarse grid first, so the rectangle is the same for everyone in the same neighbourhood, and it is the same rectangle whether your fix is accurate to 5 m or to 500 m.</source>
        <translation>При каждом поиске на overpass-api.de отправляется прямоугольник шириной около 1 км вокруг вашего местоположения — но не само точное местоположение. Сначала местоположение привязывается к крупной сетке, поэтому прямоугольник одинаков для всех в том же районе и не зависит от того, определено ли ваше местоположение с точностью 5 м или 500 м.</translation>
    </message>
    <message>
        <source>Along with that rectangle, the server necessarily sees your IP address and, in the request itself, the name and version of this app, that it runs on Sailfish OS, and the address of the project&apos;s website. It can therefore tell roughly where you are and when you asked. This app cannot prevent that, and does not claim to: asking a remote server what is around you means telling it, approximately, where you are.</source>
        <translation>Вместе с этим прямоугольником сервер неизбежно видит ваш IP-адрес, а в самом запросе — название и версию этого приложения, то, что оно работает в Sailfish OS, и адрес сайта проекта. Поэтому он может примерно определить, где вы находитесь и когда сделали запрос. Это приложение не может этому помешать и не утверждает обратного: спросить удалённый сервер, что находится рядом, — значит сообщить ему, примерно, где вы.</translation>
    </message>
    <message>
        <source>The map</source>
        <translation>Карта</translation>
    </message>
    <message>
        <source>Opening the map sends tile.openstreetmap.org a request for each map tile you look at, as you look at it. Zoomed in, those tiles identify the area you are viewing down to street level — this is more precise than the search rectangle above. Tiles are fetched only for what is on screen; nothing is downloaded ahead of time and there is no offline map.</source>
        <translation>При открытии карты на tile.openstreetmap.org отправляется запрос на каждый фрагмент карты, который вы просматриваете, — в момент просмотра. При увеличении эти фрагменты указывают просматриваемую область с точностью до улицы — это точнее, чем прямоугольник поиска выше. Загружаются только фрагменты, видимые на экране; ничего не загружается заранее, и офлайн-карты нет.</translation>
    </message>
    <message>
        <source>What is not sent</source>
        <translation>Что не отправляется</translation>
    </message>
    <message>
        <source>There is no account, no sign-in, and no identifier of any kind: no device id, no advertising id, no installation id, no cookies. There is no telemetry, no analytics and no crash reporting, and the app bundles no third-party libraries or SDKs. The only code not written for this app is some map-view code reused from the author&apos;s own harbour-sailtide, credited at the end of this page. Nothing is sent anywhere except the two requests described above.</source>
        <translation>Нет ни учётной записи, ни входа, ни каких-либо идентификаторов: ни идентификатора устройства, ни рекламного идентификатора, ни идентификатора установки, ни файлов cookie. Нет телеметрии, аналитики и отчётов о сбоях, а в приложение не входят сторонние библиотеки или SDK. Единственный код, написанный не для этого приложения, — часть кода просмотра карты из harbour-sailtide того же автора; это указано в конце страницы. Никуда ничего не отправляется, кроме двух описанных выше запросов.</translation>
    </message>
    <message>
        <source>What is kept on the device</source>
        <translation>Что хранится на устройстве</translation>
    </message>
    <message>
        <source>Search results are saved on this device for up to 7 days so the app works without a connection, together with the map tiles you have viewed and the last place you searched. Taken together these show where you have been, so they are stored privately to this app and never leave it. &apos;Clear all data&apos; in Settings removes all of it, immediately.</source>
        <translation>Результаты поиска хранятся на этом устройстве до 7 дней, чтобы приложение работало без подключения, вместе с просмотренными фрагментами карты и последним местом поиска. Вместе они показывают, где вы были, поэтому хранятся только в этом приложении и никогда его не покидают. «Удалить все данные» в настройках сразу удаляет всё это.</translation>
    </message>
    <message>
        <source>Positioning</source>
        <translation>Местоположение</translation>
    </message>
    <message>
        <source>Positioning runs only while a screen that needs it is open and in the foreground. Covering the app, switching away, or leaving the page stops it. The app has no background service and never asks for your position when you are not looking at it.</source>
        <translation>Местоположение определяется, только пока открыт и активен экран, которому оно нужно. Сворачивание приложения, переход в другое приложение или уход со страницы останавливают определение. У приложения нет фоновой службы, и оно никогда не запрашивает ваше местоположение, когда вы на него не смотрите.</translation>
    </message>
    <message>
        <source>How accurate is any of this?</source>
        <translation>Насколько всё это точно?</translation>
    </message>
    <message>
        <source>Everything shown about a toilet comes from OpenStreetMap volunteers. It may be incomplete, out of date, or simply wrong, and nobody checks it. Verify anything you depend on — particularly step-free access and opening times.</source>
        <translation>Всё, что показано о туалете, получено от добровольцев OpenStreetMap. Эти данные могут быть неполными, устаревшими или просто неверными, и никто их не проверяет. Перепроверяйте всё, на что полагаетесь, — особенно доступ без ступеней и часы работы.</translation>
    </message>
    <message>
        <source>Opening hours are shown exactly as recorded. The app evaluates only the common patterns of the opening_hours format — 24/7, weekday ranges and lists, and clock-time ranges including ones that run past midnight. Anything else, including public holidays, seasonal rules and sunrise/sunset times, is reported as unknown rather than guessed. The app never claims a toilet is open when it is not certain.</source>
        <translation>Часы работы показываются точно так, как записаны. Приложение разбирает только распространённые шаблоны формата opening_hours — 24/7, диапазоны и списки дней недели, а также интервалы времени, в том числе переходящие через полночь. Всё остальное, включая праздники, сезонные правила и время восхода и заката, считается неизвестным, а не угадывается. Приложение никогда не утверждает, что туалет открыт, если не уверено в этом.</translation>
    </message>
    <message>
        <source>Data and licences</source>
        <translation>Данные и лицензии</translation>
    </message>
    <message>
        <source>Map data © OpenStreetMap contributors, available under the Open Database Licence (ODbL). Toilet data is queried through the public Overpass API instance at overpass-api.de; map tiles are served by the OpenStreetMap Foundation from tile.openstreetmap.org. Neither is affiliated with this app, and both are volunteer-funded services used within their published usage policies.</source>
        <translation>Картографические данные © участники OpenStreetMap, доступны по лицензии Open Database Licence (ODbL). Данные о туалетах запрашиваются через публичный сервер Overpass API на overpass-api.de; фрагменты карты предоставляет OpenStreetMap Foundation с tile.openstreetmap.org. Ни один из них не связан с этим приложением; оба — сервисы, существующие на средства добровольцев, и используются в соответствии с их опубликованными правилами.</translation>
    </message>
    <message>
        <source>openstreetmap.org/copyright — tap to open in your browser</source>
        <translation>openstreetmap.org/copyright — нажмите, чтобы открыть в браузере</translation>
    </message>
    <message>
        <source>This app</source>
        <translation>Это приложение</translation>
    </message>
    <message>
        <source>SailToilet is free software under the GNU General Public Licence, version 3. The source code is at gitea.com/Linuxman/harbour-sailtoilet.</source>
        <translation>SailToilet — свободное программное обеспечение под лицензией GNU General Public License версии 3. Исходный код: gitea.com/Linuxman/harbour-sailtoilet.</translation>
    </message>
    <message>
        <source>The map view is derived from harbour-sailtide by the same author, used under the MIT licence.</source>
        <translation>Просмотр карты основан на harbour-sailtide того же автора и используется по лицензии MIT.</translation>
    </message>
    <message>
        <source>Thanks to %1 for the Swedish translation.</source>
        <extracomment>%1 is the translator&apos;s user name; keep it exactly as it is.</extracomment>
        <translation>Спасибо %1 за перевод на шведский язык.</translation>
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
        <translation>Бесплатно</translation>
    </message>
    <message>
        <source>Charged</source>
        <translation>Платно</translation>
    </message>
    <message>
        <source>Fee</source>
        <comment>list badge: fee is unknown</comment>
        <translation>Плата</translation>
    </message>
    <message>
        <source>Step-free</source>
        <translation>Без ступеней</translation>
    </message>
    <message>
        <source>Limited</source>
        <translation>Ограничено</translation>
    </message>
    <message>
        <source>Steps</source>
        <translation>Ступени</translation>
    </message>
    <message>
        <source>Access</source>
        <comment>list badge: step-free access is unknown</comment>
        <translation>Доступ</translation>
    </message>
    <message>
        <source>Hours</source>
        <comment>list badge: opening hours are unknown</comment>
        <translation>Часы работы</translation>
    </message>
    <message>
        <source>Open</source>
        <translation>Открыто</translation>
    </message>
    <message>
        <source>saved</source>
        <comment>cover tag: results come from the device&apos;s saved data</comment>
        <translation>сохранено</translation>
    </message>
    <message>
        <source>%1 of %2</source>
        <translation>%1 из %2</translation>
    </message>
    <message>
        <source>Starting…</source>
        <translation>Запуск…</translation>
    </message>
    <message>
        <source>No position</source>
        <translation>Нет местоположения</translation>
    </message>
    <message>
        <source>No position yet</source>
        <extracomment>Cover status: the app has no location fix yet. Keep it short; the cover is small.</extracomment>
        <translation>Пока нет позиции</translation>
    </message>
    <message>
        <source>Loading saved results…</source>
        <translation>Загрузка сохранённых результатов…</translation>
    </message>
    <message>
        <source>Searching…</source>
        <translation>Поиск…</translation>
    </message>
    <message>
        <source>Not searched yet</source>
        <translation>Поиск ещё не выполнялся</translation>
    </message>
    <message>
        <source>No toilets found</source>
        <translation>Туалеты не найдены</translation>
    </message>
    <message>
        <source>Search failed</source>
        <translation>Поиск не удался</translation>
    </message>
</context>
<context>
    <name>DetailPage</name>
    <message>
        <source>No map app can open locations — coordinates copied</source>
        <translation>Ни одно картографическое приложение не может открыть местоположение — координаты скопированы</translation>
    </message>
    <message>
        <source>Open in map app</source>
        <translation>Открыть в приложении карт</translation>
    </message>
    <message>
        <source>Copy coordinates</source>
        <translation>Копировать координаты</translation>
    </message>
    <message>
        <source>Toilet</source>
        <translation>Туалет</translation>
    </message>
    <message>
        <source>This entry is no longer available. It may have been removed from OpenStreetMap, or the saved results were cleared.</source>
        <translation>Эта запись больше недоступна. Возможно, её удалили из OpenStreetMap или сохранённые результаты были удалены.</translation>
    </message>
    <message>
        <source>≈%1</source>
        <comment>approximate distance from a coarse position fix</comment>
        <translation>≈%1</translation>
    </message>
    <message>
        <source>%1 of you (north-referenced)</source>
        <translation>%1 от вас (относительно севера)</translation>
    </message>
    <message>
        <source>%1 of the map centre (north-referenced)</source>
        <translation>%1 от центра карты (относительно севера)</translation>
    </message>
    <message>
        <source>Distance and direction are from the map centre you searched, not from your position.</source>
        <translation>Расстояние и направление указаны от центра карты, где вы искали, а не от вашего местоположения.</translation>
    </message>
    <message>
        <source>Distance from you is from the last known position.</source>
        <translation>Расстояние от вас указано от последнего известного местоположения.</translation>
    </message>
    <message>
        <source>Distance and direction are from the last known position.</source>
        <translation>Расстояние и направление указаны от последнего известного местоположения.</translation>
    </message>
    <message>
        <source>Opening hours</source>
        <translation>Часы работы</translation>
    </message>
    <message>
        <source>Facilities and access</source>
        <translation>Удобства и доступность</translation>
    </message>
    <message>
        <source>Verify before relying on this. These details come from OpenStreetMap volunteers, may be out of date or wrong, and are not checked by anyone. Where step-free access or opening times matter to you, confirm them another way.</source>
        <translation>Проверьте, прежде чем полагаться на эти сведения. Они получены от добровольцев OpenStreetMap, могут быть устаревшими или неверными, и никто их не проверяет. Если для вас важны доступ без ступеней или часы работы, уточните их другим способом.</translation>
    </message>
    <message>
        <source>Fee unknown</source>
        <translation>Плата неизвестна</translation>
    </message>
    <message>
        <source>Free to use</source>
        <translation>Бесплатно</translation>
    </message>
    <message>
        <source>Charged</source>
        <translation>Платно</translation>
    </message>
    <message>
        <source>Step-free access unknown</source>
        <translation>Доступ без ступеней неизвестен</translation>
    </message>
    <message>
        <source>Step-free access</source>
        <translation>Доступ без ступеней</translation>
    </message>
    <message>
        <source>Limited step-free access</source>
        <translation>Ограниченный доступ без ступеней</translation>
    </message>
    <message>
        <source>No step-free access</source>
        <translation>Нет доступа без ступеней</translation>
    </message>
    <message>
        <source>Changing table unknown</source>
        <translation>Пеленальный столик: неизвестно</translation>
    </message>
    <message>
        <source>Changing table</source>
        <translation>Пеленальный столик</translation>
    </message>
    <message>
        <source>No changing table</source>
        <translation>Нет пеленального столика</translation>
    </message>
    <message>
        <source>Unisex unknown</source>
        <translation>Унисекс: неизвестно</translation>
    </message>
    <message>
        <source>Unisex</source>
        <translation>Унисекс</translation>
    </message>
    <message>
        <source>Not unisex</source>
        <translation>Не унисекс</translation>
    </message>
    <message>
        <source>Charge</source>
        <translation>Плата</translation>
    </message>
    <message>
        <source>Access</source>
        <translation>Доступ</translation>
    </message>
    <message>
        <source>Men</source>
        <translation>Мужчины</translation>
    </message>
    <message>
        <source>Women</source>
        <translation>Женщины</translation>
    </message>
    <message>
        <source>Waste disposal</source>
        <translation>Утилизация отходов</translation>
    </message>
    <message>
        <source>Level in the building</source>
        <translation>Этаж в здании</translation>
    </message>
    <message>
        <source>Operated by</source>
        <translation>Оператор</translation>
    </message>
    <message>
        <source>Description</source>
        <translation>Описание</translation>
    </message>
    <message>
        <source>Last checked by a mapper</source>
        <translation>Последняя проверка картографом</translation>
    </message>
    <message>
        <source>Source</source>
        <translation>Источник</translation>
    </message>
    <message>
        <source>OSM %1</source>
        <comment>OSM element type and id, e.g. node/123456</comment>
        <translation>OSM %1</translation>
    </message>
    <message>
        <source>Saved on this device %1</source>
        <translation>Сохранено на этом устройстве %1</translation>
    </message>
    <message>
        <source>Saved results are kept for up to 7 days and can be cleared in Settings.</source>
        <translation>Сохранённые результаты хранятся до 7 дней, их можно удалить в настройках.</translation>
    </message>
    <message>
        <source>Map data © OpenStreetMap contributors, licensed under the ODbL.</source>
        <translation>Картографические данные © участники OpenStreetMap, лицензия ODbL.</translation>
    </message>
</context>
<context>
    <name>MainPage</name>
    <message>
        <source>Saved results were reset</source>
        <translation>Сохранённые результаты сброшены</translation>
    </message>
    <message>
        <source>Showing saved results, updated %1</source>
        <translation>Показаны сохранённые результаты, обновлено %1</translation>
    </message>
    <message>
        <source>Retry</source>
        <translation>Повторить</translation>
    </message>
    <message>
        <source>About</source>
        <translation>О приложении</translation>
    </message>
    <message>
        <source>Settings</source>
        <translation>Настройки</translation>
    </message>
    <message>
        <source>Map</source>
        <translation>Карта</translation>
    </message>
    <message>
        <source>Cancel</source>
        <translation>Отмена</translation>
    </message>
    <message>
        <source>Refresh</source>
        <translation>Обновить</translation>
    </message>
    <message>
        <source>Toilets nearby</source>
        <translation>Туалеты рядом</translation>
    </message>
    <message>
        <source>Starting…</source>
        <translation>Запуск…</translation>
    </message>
    <message>
        <source>Acquiring position…</source>
        <translation>Определение местоположения…</translation>
    </message>
    <message>
        <source>No position? Open the map and search there.</source>
        <translation>Нет местоположения? Откройте карту и ищите там.</translation>
    </message>
    <message>
        <source>Open map</source>
        <translation>Открыть карту</translation>
    </message>
    <message>
        <source>No position</source>
        <translation>Нет местоположения</translation>
    </message>
    <message>
        <source>Location is turned off. Turn it on, or open the map and search there.</source>
        <translation>Определение местоположения выключено. Включите его или откройте карту и ищите там.</translation>
    </message>
    <message>
        <source>Location is unavailable right now. Open the map and search there.</source>
        <translation>Местоположение сейчас недоступно. Откройте карту и ищите там.</translation>
    </message>
    <message>
        <source>Searching within %1…</source>
        <translation>Поиск в радиусе %1…</translation>
    </message>
    <message>
        <source>Showing anything already saved on this device first.</source>
        <translation>Сначала показано то, что уже сохранено на устройстве.</translation>
    </message>
    <message>
        <source>Nothing matches: %1</source>
        <translation>Ничего не подходит: %1</translation>
    </message>
    <message numerus="yes">
        <source>%n saved result(s) in range were filtered out.</source>
        <translation>
            <numerusform>Фильтры скрыли %n сохранённый результат в радиусе.</numerusform>
            <numerusform>Фильтры скрыли %n сохранённых результата в радиусе.</numerusform>
            <numerusform>Фильтры скрыли %n сохранённых результатов в радиусе.</numerusform>
        </translation>
    </message>
    <message>
        <source>Clear filters</source>
        <translation>Сбросить фильтры</translation>
    </message>
    <message>
        <source>No toilets within %1</source>
        <translation>Нет туалетов в радиусе %1</translation>
    </message>
    <message>
        <source>OpenStreetMap may simply have none mapped here yet.</source>
        <translation>Возможно, здесь в OpenStreetMap их ещё просто не отметили.</translation>
    </message>
    <message>
        <source>Widen to %1</source>
        <translation>Расширить до %1</translation>
    </message>
    <message>
        <source>Not searched yet</source>
        <translation>Поиск ещё не выполнялся</translation>
    </message>
    <message>
        <source>Nothing is saved for this area and the server has not been asked.</source>
        <translation>Для этой области ничего не сохранено, и сервер ещё не запрашивался.</translation>
    </message>
    <message>
        <source>Search now</source>
        <translation>Искать сейчас</translation>
    </message>
    <message>
        <source>Could not search</source>
        <translation>Не удалось выполнить поиск</translation>
    </message>
    <message>
        <source>Unmapped state</source>
        <translation>Неизвестное состояние</translation>
    </message>
</context>
<context>
    <name>MapPage</name>
    <message>
        <source>Map centre search</source>
        <translation>Поиск от центра карты</translation>
    </message>
    <message>
        <source>Search here</source>
        <translation>Искать здесь</translation>
    </message>
    <message>
        <source>Use my position</source>
        <translation>Моё местоположение</translation>
    </message>
    <message>
        <source>Refresh</source>
        <translation>Обновить</translation>
    </message>
    <message>
        <source>Starting…</source>
        <extracomment>Map status while the app is starting up. Same wording as on the main page and the cover.</extracomment>
        <translation>Запуск…</translation>
    </message>
    <message>
        <source>Acquiring position…</source>
        <extracomment>Map status while waiting for a location fix. Same wording as on the main page.</extracomment>
        <translation>Определение местоположения…</translation>
    </message>
    <message>
        <source>No position</source>
        <extracomment>Map status: the device&apos;s location is not available. Same wording as on the main page and the cover.</extracomment>
        <translation>Нет местоположения</translation>
    </message>
    <message>
        <source>Loading saved results…</source>
        <extracomment>Map status while previously saved search results are read from the device. Same wording as on the cover.</extracomment>
        <translation>Загрузка сохранённых результатов…</translation>
    </message>
    <message>
        <source>Not searched yet</source>
        <extracomment>Map status: no search has been made here yet. Same wording as on the main page and the cover.</extracomment>
        <translation>Поиск ещё не выполнялся</translation>
    </message>
    <message>
        <source>Searching…</source>
        <extracomment>Map status while a search is running. Same wording as on the cover.</extracomment>
        <translation>Поиск…</translation>
    </message>
    <message>
        <source>No new search was made. The app waits a few seconds between searches.</source>
        <extracomment>Shown on the map when the user asked for a search that the app skipped because the previous one was only seconds ago. Nothing was sent, so do not suggest a network, server or connection problem.</extracomment>
        <translation>Новый поиск не выполнен. Приложение делает паузу в несколько секунд между поисками.</translation>
    </message>
    <message>
        <source>No new search was made. Recent results for this area are already saved. Pull down and tap Refresh to search again.</source>
        <extracomment>Shown on the map when a requested search was skipped because results for this area were saved recently. &quot;Refresh&quot; is the pull-down menu item; use the same translation as that item.</extracomment>
        <translation>Новый поиск не выполнен. Свежие результаты для этой области уже сохранены. Потяните вниз и нажмите «Обновить», чтобы искать снова.</translation>
    </message>
    <message>
        <source>No new search was made.</source>
        <extracomment>Shown on the map when a requested search was not made. States only that fact, with no reason.</extracomment>
        <translation>Новый поиск не выполнен.</translation>
    </message>
    <message>
        <source>Showing saved results</source>
        <extracomment>Map note while the markers come from saved (offline) results rather than a fresh search.</extracomment>
        <translation>Показаны сохранённые результаты</translation>
    </message>
    <message>
        <source>No toilets in the current results.</source>
        <translation>В текущих результатах нет туалетов.</translation>
    </message>
    <message>
        <source>Map tiles temporarily unavailable. Markers and saved results still work.</source>
        <translation>Фрагменты карты временно недоступны. Метки и сохранённые результаты работают.</translation>
    </message>
    <message>
        <source>Map tiles unavailable offline. Markers and saved results still work.</source>
        <translation>Без подключения фрагменты карты недоступны. Метки и сохранённые результаты работают.</translation>
    </message>
</context>
<context>
    <name>OpeningHoursRow</name>
    <message>
        <source>Open now</source>
        <translation>Открыто сейчас</translation>
    </message>
    <message>
        <source>Closed now</source>
        <translation>Закрыто сейчас</translation>
    </message>
    <message>
        <source>Opening hours unknown</source>
        <translation>Часы работы неизвестны</translation>
    </message>
    <message>
        <source>SailToilet understands only common opening-hours patterns. This one it could not evaluate, so the hours are shown exactly as they appear in OpenStreetMap.</source>
        <translation>SailToilet понимает только распространённые шаблоны часов работы. Этот разобрать не удалось, поэтому часы показаны точно так, как в OpenStreetMap.</translation>
    </message>
    <message>
        <source>No opening hours recorded in OpenStreetMap.</source>
        <translation>В OpenStreetMap часы работы не указаны.</translation>
    </message>
</context>
<context>
    <name>RadiusHeader</name>
    <message>
        <source>Within %1</source>
        <translation>В радиусе %1</translation>
    </message>
    <message numerus="yes">
        <source>%n filter(s) active</source>
        <translation>
            <numerusform>Активен %n фильтр</numerusform>
            <numerusform>Активно %n фильтра</numerusform>
            <numerusform>Активно %n фильтров</numerusform>
        </translation>
    </message>
    <message>
        <source>No filters — tap to filter</source>
        <translation>Без фильтров — нажмите, чтобы выбрать</translation>
    </message>
    <message>
        <source>Map centre search</source>
        <translation>Поиск от центра карты</translation>
    </message>
    <message>
        <source>Use my position</source>
        <translation>Моё местоположение</translation>
    </message>
</context>
<context>
    <name>SearchController</name>
    <message>
        <source>Retry in under a minute</source>
        <translation>Повтор менее чем через минуту</translation>
    </message>
    <message numerus="yes">
        <source>Retry in %n minute(s)</source>
        <translation>
            <numerusform>Повтор через %n минуту</numerusform>
            <numerusform>Повтор через %n минуты</numerusform>
            <numerusform>Повтор через %n минут</numerusform>
        </translation>
    </message>
    <message>
        <source>No connection</source>
        <translation>Нет подключения</translation>
    </message>
    <message>
        <source>Secure connection failed — check the device date and time</source>
        <translation>Не удалось установить защищённое соединение — проверьте дату и время на устройстве</translation>
    </message>
    <message>
        <source>The map data server is busy — try again in a moment</source>
        <translation>Сервер картографических данных занят — повторите попытку чуть позже</translation>
    </message>
    <message>
        <source>Too many requests — the server asked us to wait</source>
        <translation>Слишком много запросов — сервер попросил подождать</translation>
    </message>
    <message>
        <source>The server returned unusable data</source>
        <translation>Сервер вернул непригодные данные</translation>
    </message>
    <message>
        <source>Could not search — the app has no foreground network access</source>
        <translation>Не удалось выполнить поиск — приложение использует сеть только на переднем плане</translation>
    </message>
    <message>
        <source>Another search is still finishing — try again in a moment</source>
        <translation>Ещё завершается другой поиск — повторите попытку чуть позже</translation>
    </message>
    <message>
        <source>Could not search (internal error)</source>
        <translation>Не удалось выполнить поиск (внутренняя ошибка)</translation>
    </message>
    <message>
        <source>Could not save results — device storage is not available</source>
        <translation>Не удалось сохранить результаты — хранилище устройства недоступно</translation>
    </message>
</context>
<context>
    <name>SettingsPage</name>
    <message>
        <source>Settings</source>
        <translation>Настройки</translation>
    </message>
    <message>
        <source>Search</source>
        <translation>Поиск</translation>
    </message>
    <message>
        <source>Search within</source>
        <translation>Радиус поиска</translation>
    </message>
    <message>
        <source>A larger radius asks the server for a larger area and takes longer.</source>
        <translation>Чем больше радиус, тем больше область запроса к серверу и тем дольше поиск.</translation>
    </message>
    <message>
        <source>Filters</source>
        <translation>Фильтры</translation>
    </message>
    <message>
        <source>Wheelchair accessible</source>
        <translation>Доступно для инвалидных колясок</translation>
    </message>
    <message>
        <source>Only confirmed accessible. Toilets tagged &apos;limited&apos;, and those where nobody has recorded step-free access, are hidden.</source>
        <translation>Только с подтверждённой доступностью. Туалеты с отметкой «ограничено» и те, для которых никто не указал доступ без ступеней, скрываются.</translation>
    </message>
    <message>
        <source>Baby changing table</source>
        <translation>Пеленальный столик</translation>
    </message>
    <message>
        <source>Only confirmed. Toilets where nobody has recorded a changing table are hidden.</source>
        <translation>Только подтверждённые. Туалеты, для которых никто не указал пеленальный столик, скрываются.</translation>
    </message>
    <message>
        <source>Free to use</source>
        <translation>Бесплатно</translation>
    </message>
    <message>
        <source>Only confirmed free. Toilets where nobody has recorded whether there is a charge are hidden.</source>
        <translation>Только если подтверждено, что бесплатно. Туалеты, для которых никто не указал, платные ли они, скрываются.</translation>
    </message>
    <message>
        <source>Open now</source>
        <translation>Открыто сейчас</translation>
    </message>
    <message>
        <source>Only confirmed open, judged from the opening hours recorded in OpenStreetMap. Toilets with no hours, or hours this app cannot read, are hidden.</source>
        <translation>Только если подтверждено, что открыто, — по часам работы, указанным в OpenStreetMap. Туалеты без часов работы или с часами, которые приложение не может разобрать, скрываются.</translation>
    </message>
    <message>
        <source>Clear filters</source>
        <translation>Сбросить фильтры</translation>
    </message>
    <message>
        <source>Matching these filters: %1 of %2 saved results in range.</source>
        <translation>Подходят под фильтры: %1 из %2 сохранённых результатов в радиусе.</translation>
    </message>
    <message>
        <source>Display</source>
        <translation>Отображение</translation>
    </message>
    <message>
        <source>Units</source>
        <translation>Единицы</translation>
    </message>
    <message>
        <source>Metric (m, km)</source>
        <translation>Метрические (м, км)</translation>
    </message>
    <message>
        <source>Imperial (ft, mi)</source>
        <translation>Имперские (ft, mi)</translation>
    </message>
    <message>
        <source>Saved data</source>
        <translation>Сохранённые данные</translation>
    </message>
    <message>
        <source>Results are saved on this device so the app works without a connection. They are kept for up to 7 days and then discarded. Map tiles you have looked at are cached separately and are cleared with them.</source>
        <translation>Результаты сохраняются на этом устройстве, чтобы приложение работало без подключения. Они хранятся до 7 дней, а затем удаляются. Просмотренные фрагменты карты кэшируются отдельно и удаляются вместе с ними.</translation>
    </message>
    <message>
        <source>Clearing saved results</source>
        <translation>Удаление сохранённых результатов</translation>
    </message>
    <message>
        <source>Clear saved results</source>
        <translation>Удалить сохранённые результаты</translation>
    </message>
    <message>
        <source>Saved results and the cached map tiles.</source>
        <translation>Сохранённые результаты и кэш фрагментов карты.</translation>
    </message>
    <message numerus="yes">
        <source>%n saved result(s), about %1 kB, plus the cached map tiles.</source>
        <translation>
            <numerusform>%n сохранённый результат, около %1 КБ, и кэш фрагментов карты.</numerusform>
            <numerusform>%n сохранённых результата, около %1 КБ, и кэш фрагментов карты.</numerusform>
            <numerusform>%n сохранённых результатов, около %1 КБ, и кэш фрагментов карты.</numerusform>
        </translation>
    </message>
    <message>
        <source>Clearing everything</source>
        <translation>Удаление всех данных</translation>
    </message>
    <message>
        <source>Clear all data</source>
        <translation>Удалить все данные</translation>
    </message>
    <message>
        <source>Saved results, cached map tiles, and every setting on this page, including the last place you searched.</source>
        <translation>Сохранённые результаты, кэш фрагментов карты и все настройки на этой странице, включая последнее место поиска.</translation>
    </message>
    <message>
        <source>About and privacy</source>
        <translation>О приложении и конфиденциальность</translation>
    </message>
    <message>
        <source>Language</source>
        <translation>Язык</translation>
    </message>
    <message>
        <source>System default</source>
        <translation>Как в системе</translation>
    </message>
    <message>
        <source>The new language is used after you close and reopen the app.</source>
        <translation>Новый язык будет применён после того, как вы закроете и снова откроете приложение.</translation>
    </message>
</context>
<context>
    <name>StatusBanner</name>
    <message>
        <source>Dismiss</source>
        <translation>Скрыть</translation>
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
        <translation>Бесплатно</translation>
    </message>
    <message>
        <source>Charged</source>
        <translation>Платно</translation>
    </message>
    <message>
        <source>Fee</source>
        <comment>list badge: fee is unknown</comment>
        <translation>Плата</translation>
    </message>
    <message>
        <source>Step-free</source>
        <translation>Без ступеней</translation>
    </message>
    <message>
        <source>Limited</source>
        <translation>Ограничено</translation>
    </message>
    <message>
        <source>Steps</source>
        <translation>Ступени</translation>
    </message>
    <message>
        <source>Access</source>
        <comment>list badge: step-free access is unknown</comment>
        <translation>Доступ</translation>
    </message>
    <message>
        <source>Open</source>
        <translation>Открыто</translation>
    </message>
    <message>
        <source>Closed</source>
        <translation>Закрыто</translation>
    </message>
    <message>
        <source>Hours</source>
        <comment>list badge: opening hours are unknown</comment>
        <translation>Часы работы</translation>
    </message>
</context>
<context>
    <name>ToiletListModel</name>
    <message>
        <source>Public toilet</source>
        <translation>Общественный туалет</translation>
    </message>
    <message>
        <source>Wheelchair</source>
        <translation>Инвалидная коляска</translation>
    </message>
    <message>
        <source>Changing table</source>
        <translation>Пеленальный столик</translation>
    </message>
    <message>
        <source>Free</source>
        <translation>Бесплатно</translation>
    </message>
    <message>
        <source>Open now</source>
        <translation>Открыто сейчас</translation>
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
        <translation>%1 м</translation>
    </message>
    <message>
        <source>%1 km</source>
        <extracomment>Distance in kilometres, one decimal, e.g. &quot;1.2 km&quot;</extracomment>
        <translation>%1 км</translation>
    </message>
    <message>
        <source>N</source>
        <extracomment>Compass point: north</extracomment>
        <translation>С</translation>
    </message>
    <message>
        <source>NE</source>
        <extracomment>Compass point: north-east</extracomment>
        <translation>СВ</translation>
    </message>
    <message>
        <source>E</source>
        <extracomment>Compass point: east</extracomment>
        <translation>В</translation>
    </message>
    <message>
        <source>SE</source>
        <extracomment>Compass point: south-east</extracomment>
        <translation>ЮВ</translation>
    </message>
    <message>
        <source>S</source>
        <extracomment>Compass point: south</extracomment>
        <translation>Ю</translation>
    </message>
    <message>
        <source>SW</source>
        <extracomment>Compass point: south-west</extracomment>
        <translation>ЮЗ</translation>
    </message>
    <message>
        <source>W</source>
        <extracomment>Compass point: west</extracomment>
        <translation>З</translation>
    </message>
    <message>
        <source>NW</source>
        <extracomment>Compass point: north-west</extracomment>
        <translation>СЗ</translation>
    </message>
    <message>
        <source>less than an hour ago</source>
        <extracomment>Cache age. Stored timestamps are only accurate to the hour, so this is the finest age the app can honestly report.</extracomment>
        <translation>менее часа назад</translation>
    </message>
    <message numerus="yes">
        <source>%n h ago</source>
        <extracomment>Cache age in whole hours, e.g. &quot;3 h ago&quot;</extracomment>
        <translation>
            <numerusform>%n ч назад</numerusform>
            <numerusform>%n ч назад</numerusform>
            <numerusform>%n ч назад</numerusform>
        </translation>
    </message>
    <message>
        <source>1 day ago</source>
        <extracomment>Cache age, exactly one day</extracomment>
        <translation>1 день назад</translation>
    </message>
    <message numerus="yes">
        <source>%n days ago</source>
        <extracomment>Cache age in whole days, e.g. &quot;5 days ago&quot;</extracomment>
        <translation>
            <numerusform>%n день назад</numerusform>
            <numerusform>%n дня назад</numerusform>
            <numerusform>%n дней назад</numerusform>
        </translation>
    </message>
</context>
</TS>
