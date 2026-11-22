# SailToilet

<!-- Badges. "release build" and "Harbour validator" are written by
     tools/record-release.sh after a tag's CI build passes; "tested on" and
     "SailfishOS" record the last on-device QA. -->
[![Release](https://img.shields.io/gitea/v/release/Linuxman/harbour-sailtoilet?gitea_url=https%3A%2F%2Fgitea.com&label=release)](https://gitea.com/Linuxman/harbour-sailtoilet/releases)
[![Release build](https://img.shields.io/badge/dynamic/json?url=https%3A%2F%2Fgitea.com%2Fapi%2Fv1%2Frepos%2FLinuxman%2Fharbour-sailtoilet%2Freleases%2Flatest&query=%24.tag_name&color=brightgreen&label=release%20build&suffix=%20passing)](https://gitea.com/Linuxman/harbour-sailtoilet/actions)
[![Harbour validator](https://img.shields.io/badge/dynamic/json?url=https%3A%2F%2Fgitea.com%2Fapi%2Fv1%2Frepos%2FLinuxman%2Fharbour-sailtoilet%2Freleases%2Flatest&query=%24.tag_name&color=brightgreen&label=Harbour%20validator&suffix=%20passed)](https://gitea.com/Linuxman/harbour-sailtoilet/actions)
[![Tests](https://img.shields.io/badge/tests-27_suites_%C2%B7_ASan%2BUBSan-brightgreen)](tests/run-all.sh)
![Tested on](https://img.shields.io/badge/tested_on-Jolla_Phone_2026-0a7ea4)
![SailfishOS](https://img.shields.io/badge/SailfishOS-5.2.0.17_%28tested%29-0a7ea4)
![Architecture](https://img.shields.io/badge/arch-aarch64-555)
[![License](https://img.shields.io/badge/license-GPLv3-blue)](LICENSE)
[![OpenSSF Best Practices](https://www.bestpractices.dev/projects/15166/badge)](https://www.bestpractices.dev/projects/15166)

**Find public toilets nearby, from OpenStreetMap.** A native SailfishOS
(Silica) application. Package name `harbour-sailtoilet`.

Repository: <https://gitea.com/Linuxman/harbour-sailtoilet>

---

## What it does

- A distance-sorted list of public toilets around you, with bearing,
  fee, wheelchair access, changing table and open-now indicators.
- A detail page with the raw `opening_hours` string, the OSM element type
  and id, the cache date, an "open in map app" hand-off (`geo:` URI, for
  maps apps that accept locations, such as Pure Maps from Chum) and a
  copy-coordinates action.
- Filters: wheelchair, changing table, free, open now. Search radius
  500 m / 1 km / 2 km / 5 km.
- A map, drawn as a custom slippy map over the standard OpenStreetMap
  tile layer, with **Search here** to look around a place other than where
  you are. In that mode distances and directions are measured from the
  map centre, and the detail page says so.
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
- Tapping the © OpenStreetMap badge opens the copyright page in your
  browser. The app itself never contacts openstreetmap.org.
- Cached results are kept on the device for **7 days**, in app-private
  storage (mode 0700 directories, 0600 files), with fetch timestamps
  coarsened to the hour. "Clear saved results" and "Clear all data" in Settings
  remove them, immediately and completely.
- Positioning runs only while a page has asked for it *and* the app is in
  the foreground.
- Nothing is sent while the app is in the background, with one exception:
  a search you started before leaving the app is allowed to finish, so the
  cover can show its result. No new search starts in the background.
- The last search centre is remembered so the app reopens where you left
  it, rounded to three decimal places (about 100 m). "Clear all data"
  removes it.
- The full statement is on the app's About page.

## Attribution and licences

- Application code: **GPLv3**. See `LICENSE`.
- Map data and toilet data: © OpenStreetMap contributors, available under
  the [Open Database Licence](https://www.openstreetmap.org/copyright).
- Map tiles: the OpenStreetMap Foundation's standard tile layer, used
  under the [tile usage policy](https://operations.osmfoundation.org/policies/tiles/):
  visible attribution, an identifying User-Agent, the server's cache
  headers honoured, at most two downloads at a time, nothing requested
  while the map is moving, no prefetching or offline download, and a pause
  whenever the tile server refuses or asks the app to wait. There is no
  other self-imposed rate limit.
- **App icon** (`icons/harbour-sailtoilet.svg` and the four PNGs rendered
  from it): original work, created for this project and last changed on
  2026-09-21. It is the word **WC** in white on a blue disc, drawn as
  outlines authored in this repository — no typeface, clip art or icon set
  was used, traced or imported, so there is no font or third-party artwork
  licence to track. The SVG holds one `<circle>` and two filled `<path>`s
  (plus a `<title>` and `<desc>`), and no script, external reference,
  metadata or editor attributes. Only the PNGs are installed.
  - Legibility is measured on the shipped 86 px bytes rather than assumed:
    the five counter regions clear their aperture floors at `dmax`
    6/6/6/12/16 px against **≥ 4 px**, and `nrows` ≥ 6 is delivered as
    **12/12/12 rows on the three W counters and 12 on the C's bowl**. The
    C's aperture is a 5-column channel, so a count floor of 6 would be
    unsatisfiable on it; it is checked instead on its narrowest opening,
    8 px against a floor of 4. White on `#123B5E` is 11.6 : 1 contrast.
  - The PNGs were rendered with `rsvg-convert` 2.62.3 / `cairo` 1.18.4 at
    86, 108, 128 and 172 px, keeping only the `IHDR`/`PLTE`/`IDAT`/`IEND`/
    `tRNS` chunks, so they carry no username, path or timestamp.

  Licensed **GPLv3** with the rest of the application.
- Parts of the application skeleton (`AppPaths`, `AppSettings`,
  `ClockService`, `UnitFormatter`, the `.pro`, the spec, `tests/run-all.sh`
  and `tools/check-qml-baseline.sh`) are ported from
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

The Qt API baseline is **Qt 5.6**, the version on the device, even though
the SDK's Qt is newer: the device rejects at runtime what the host accepts
at build time.

## Verifying a change

Every `tests/tst_*/` is a standalone qmake project that builds against the
**host** Qt 5 — no Sailfish SDK needed. From a clone of this repository:

```
tests/run-all.sh                  # every suite
tests/run-all.sh tst_geomath      # just these
tests/run-all.sh --werror         # warnings are errors (CI does this)
tests/run-all.sh --sanitize       # again under ASan + UBSan (CI does this)
```

Suites build in place (`tests/<suite>/`), because each one checks that its
binary sits in the tree it is testing. `tst_positionservice` needs the
Sailfish SDK build engine, so `run-all.sh` skips it unless
`RUN_POSITIONSERVICE=1`.

`tools/check-qml-baseline.sh` holds the QML to the Qt 5.6 / QtQuick 2.0
baseline. It resolves every QML import against the Sailfish SDK target's
own QML metadata, so it needs the SDK installed: it looks under
`~/SailfishOS/mersdk/targets/`, or set `SDK_QML` to the target's
`usr/lib64/qt5/qml` directory. Without it the check fails rather than
skipping, on purpose.

### Continuous integration

`.gitea/workflows/build.yml`, on a self-hosted Gitea runner:

Changes reach `main` through pull requests, and the tests run once, on the
pull request:

- **verify**, every pull request: `tests/run-all.sh --werror`,
  `tests/run-all.sh --sanitize` and cppcheck, in an arm64 Debian container.
- **qml-baseline**, every pull request: the QML baseline, on the Sailfish
  SDK image.
- **build**, for `v*.*.*` tags only (it does not re-run the tests; the
  tagged commit passed them in its pull request): a version check (the `.pro`, the
  `.spec`, the tag and the newest `rpm/harbour-sailtoilet.changes` entry
  must agree), the RPM via `mb2`, Jolla's Harbour validator, checksums, and
  a Gitea release whose notes are that changelog entry.

## Releasing

The version lives in `harbour-sailtoilet.pro` (`VERSION`) and
`rpm/harbour-sailtoilet.spec`, which must agree, and each release gets an
entry at the top of `rpm/harbour-sailtoilet.changes` (the SDK appends that
file as the RPM `%changelog`). The version is compiled into the app and
sent in the User-Agent to both servers, whose usage policies require an
identifying User-Agent. The published RPM's SHA-256 is added to its
changelog entry.

## Translations

The app is translated into Spanish, Russian and Swedish. Thanks to
[eson57](https://gitea.com/eson57) for the Swedish translation (#9). Every
other language shows English.

```
lupdate src qml -ts translations/*.ts -locations none -no-obsolete
```

Scan the **directories**, not the `.pro`: the QML files are not in
`SOURCES`, so `lupdate harbour-sailtoilet.pro` would drop every `qsTr()`
string.

`translations/harbour-sailtoilet.ts` is the app's **English** text
(`language="en"`), and it is what the phone shows for every language that
has no translation of its own. Ordinary strings are left unfinished there,
so the source text is used. **Plural strings (`%n`) need their singular
and plural forms filled in and marked finished**, or the phone shows the
source text with a literal "(s)".

To add a language, create its file, translate every message and add it to
`TRANSLATIONS` in `harbour-sailtoilet.pro`:

```
lupdate src qml -ts translations/harbour-sailtoilet-<lang>.ts -target-language <lang> -locations none -no-obsolete
```

`tests/tst_translations` rejects a translation file that is not named
`harbour-sailtoilet-<lang>.ts` or not in `TRANSLATIONS`, that misses or adds
messages, has the wrong number of plural forms, or whose finished messages
change a placeholder, a number or a host name, or add markup. Error messages
must stay free of digits and of `/ : @ %`. Unfinished messages are allowed
and show in English. A new language also needs its plural-form count added
to that test.

## Contributing and reporting problems

Bugs and patches: see [CONTRIBUTING.md](CONTRIBUTING.md), which also lists the
constraints a change has to respect — the Qt 5.6 API baseline, Harbour
policy, the single hardened network stack and the QML call surface. Reports
from devices other than the one above are especially welcome.

Security problems go to the address in [SECURITY.md](SECURITY.md) rather than
to the issue tracker. That file also sets out what the app does and does not
send over the network, and why there is no credential in it to steal.

## Repositories

This repository carries the app, its build inputs and its tests. The
maintainer's private development repository also holds the design
documents (requirements, architecture, threat model, QA record) and the
rest of the maintainer tooling.

Source comments and test messages cite those documents in shorthand —
`MIT-` for a mitigation, `T-` for a threat, `AR-` for an accepted risk,
`ADR-` for an architecture decision, `AC-` for an acceptance criterion,
`BUG-` for a tracked defect. Each comment is written to stand on its own: it says
what the constraint is and why, not merely which document to go and read.
