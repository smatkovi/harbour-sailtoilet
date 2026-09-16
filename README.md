# SailToilet

**Find public toilets nearby, from OpenStreetMap.** A native SailfishOS
(Silica) application. Package name `harbour-sailtoilet`.

Repository: <https://gitea.com/Linuxman/harbour-sailtoilet>

---

## What it does

- A distance-sorted list of public toilets around you, with bearing,
  fee, wheelchair access, changing table and open-now indicators.
- A detail page with the raw `opening_hours` string, the OSM element type
  and id, the cache date, an "open in maps" hand-off (`geo:` URI) and a
  copy-coordinates action.
- Filters: wheelchair, changing table, free, open now. Search radius
  500 m / 1 km / 2 km / 5 km.
- A map, drawn as a custom slippy map over the standard OpenStreetMap
  tile layer.
- An offline cache, so results you have already looked up are there
  without a network, with the age of the data always on screen.
- A cover showing the nearest results. The cover performs **no** network
  requests and starts **no** positioning session.

## Privacy

- **No account, no identifier, no telemetry, no analytics, no third-party
  SDK.** Nothing is ever sent anywhere except the two hosts below.
- A search does **not** send your position. Your position is snapped to
  the centre of a 0.01° grid cell (roughly one kilometre across) and it
  is that cell, expanded by the search radius, that is sent to
  `overpass-api.de`. What the server learns is a box, at cell
  resolution, plus your IP address and the app's name and version.
- Viewing the map sends the tiles you look at to
  `tile.openstreetmap.org`, which does reveal the area you are looking at
  at street level when zoomed in.
- Cached results are kept on the device for **7 days**, in app-private
  storage (mode 0700 directories, 0600 files), with fetch timestamps
  coarsened to the hour. "Clear cache" and "Clear all data" in Settings
  remove them, immediately and completely.
- Positioning runs only while a page has asked for it *and* the app is in
  the foreground.
- The full statement is on the app's About page.

The residual privacy risks that cannot be engineered away are written down
in `docs/pipeline/THREAT_MODEL.md` §8.

## Attribution and licences

- Application code: **GPLv3**. See `LICENSE`.
- Map data and toilet data: © OpenStreetMap contributors, available under
  the [Open Database Licence](https://www.openstreetmap.org/copyright).
- Map tiles: the OpenStreetMap Foundation's standard tile layer, used
  under the [tile usage policy](https://operations.osmfoundation.org/policies/tiles/).
- **App icon** (`icons/harbour-sailtoilet.svg` and the four PNGs rendered
  from it) — **original work created for this project, 2026-09-08; both
  figures redrawn 2026-09-15** (US-10 / US-13 / AC-9.22 / AC-12.33 /
  MIT-PKG-05 / ADR-020). The artwork is a man/woman toilet pictogram pair
  on a filled disc, drawn entirely from **plain SVG primitives**: one
  `<circle>` for the disc, two `<circle>`s for the heads, **five** rounded
  `<rect>`s for the torso and the four legs, and one `<path>` polygon for
  the flared body of the right figure. The 2026-09-15 redraw makes both
  figures **armless** to one rule, telling them apart by body shape
  (straight torso vs flared body) rather than by the presence of arms, and
  deletes the two arm `<rect>`s the left figure used to carry; every
  remaining primitive keeps its family and its colours, and the narrowest
  element is a leg at 5.5 units — exactly `AC-9.20`'s floor, with no
  headroom, so nothing here may be thinned. Provenance, stated positively
  and negatively:
  - **No third-party artwork, clip art or icon set** was used, imported or
    traced — not AIGA/US-DOT (public domain, and permitted had it been
    used, but it was not), and expressly **not ISO 7001**, whose symbols
    are ISO-copyrighted and are not licence-compatible with GPLv3.
  - **No font** is involved: the icon contains no lettering, so there is no
    typeface licence to track and nothing is converted from glyph outlines.
  - The SVG carries no `<script>`, `<foreignObject>`, `<image>`, no
    `href`/`xlink:href`, no DOCTYPE or entity declaration, no `<metadata>`,
    no editor (`sodipodi:*`/`inkscape:*`) attributes and no absolute path.
    It is **not installed**; only the PNGs ship.
  - PNGs are reproducible from the SVG with `tools/render-icons.sh`
    (`rsvg-convert -w N -h N`, N ∈ {86, 108, 128, 172}); the script strips
    every ancillary PNG chunk, so the shipped bytes carry no
    `tEXt`/`iTXt`/`zTXt`/`tIME`/`eXIf` — no username, export path or build
    timestamp. `tools/render-icons.sh --check` verifies all of this.
  Licensed **GPLv3** with the rest of the application.
- Parts of the application skeleton (`AppPaths`, `AppSettings`,
  `ClockService`, `UnitFormatter`, the `.pro`, the spec, and
  `tools/bump-version.sh` / `tools/check-qml-baseline.sh`) are ported from
  [`harbour-sailtide`](https://gitea.com/Linuxman/harbour-sailtide) by the
  same author, which is MIT licensed. Every ported file carries an MIT
  attribution header.

## Building

Build with the **Sailfish SDK** (Qt Creator, or `sfdk`), target
`SailfishOS-5.1.0.11-aarch64`. The project is plain qmake:

```
sfdk config target=SailfishOS-5.1.0.11-aarch64
sfdk build
```

There is no CMake build and there will not be one: `sailfishapp.prf` exists
in the sysroot, no sailfishapp CMake config does, and the Harbour RPM
validator workflow is qmake-based (ADR-002).

The Qt **API baseline is 5.6-compatible** even though the SDK's Qt is
newer, because the device rejects at runtime what the host accepts at build
time. `tools/check-qml-baseline.sh` enforces the QML half of that.

## Verifying a change

```
tools/run-host-tests.sh
```

builds and runs every `tests/tst_*/` against the **host** Qt 5 (no Sailfish
SDK needed — the suites deliberately do not depend on `sailfishapp` or
Silica), with `QT_QPA_PLATFORM=offscreen`, then runs the three gates:

| Script | What it enforces |
|---|---|
| `tools/check-qml-baseline.sh` | QtQuick 2.0 / Qt 5.6 QML baseline; MIT-QML-04 forbidden constructs; MIT-QML-05 link handling |
| `tools/check-security-gates.sh` | MIT-NET-02/-03/-08/-09, MIT-IPC-01/-02/-03, MIT-STO-04, MIT-LOG-01, MIT-PKG-01 |
| `tools/bump-version.sh --check` | the `.pro` and the `.spec` agree on the version (MIT-PKG-04) |

Individual suites:

```
cd tests/tst_geomath && qmake-qt5 && make && QT_QPA_PLATFORM=offscreen ./tst_geomath
```

## Releasing

```
tools/bump-version.sh minor "one-line summary"
```

bumps `harbour-sailtoilet.pro` and `rpm/harbour-sailtoilet.spec` together
and prepends a changelog entry to `rpm/harbour-sailtoilet.changes` (the SDK
appends that file as the RPM `%changelog`). The version is compiled in as `APP_VERSION`
and ends up in the User-Agent sent to both hosts, whose usage policies
require an identifying User-Agent — a version that has drifted is a wrong
identification, not a formatting nit. Record the built RPM's SHA-256 in
`rpm/harbour-sailtoilet.changes` before publishing (MIT-PKG-04).

## Translations

```
lupdate src qml -ts translations/harbour-sailtoilet.ts -locations none -no-obsolete
```

Scan the **directories**, not the `.pro`: `lupdate harbour-sailtoilet.pro`
only reads `SOURCES`/`HEADERS`/`FORMS`, and the QML files live in
`DISTFILES`, so every `qsTr()` string would be silently dropped. Scanning
only `qml/` makes the opposite mistake and drops the C++ `tr()` strings in
`UnitFormatter` and `SearchController`.

## Documentation

`docs/pipeline/` carries the requirements, architecture, ADRs and threat
model this app was built from. Start with `ARCHITECTURE.md` §0 (platform
baseline) and `THREAT_MODEL.md` §7 (the mitigation register — every `MIT-*`
row is implemented, none is a TODO).
