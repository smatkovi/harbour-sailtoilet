# Contributing

Patches, bug reports and "it doesn't work on my device" reports are all
welcome. This is a one-person project with a one-device test bench, so reports
from other hardware are genuinely useful rather than merely polite.

## Reporting a bug

Open an issue: <https://gitea.com/Linuxman/harbour-sailtoilet/issues>

Please include the app version, your **device and SailfishOS release**, and
what you expected instead. Everything shipped so far has been tested on
exactly one device, a Jolla Phone (2026) on SailfishOS 5.2.0.17 aarch64.
Anything tied to screen geometry, the display cutout, or GPS is more likely
to differ elsewhere than anything tied to Qt.

A toilet that is missing, misplaced or described wrongly is usually an
OpenStreetMap data problem: fix it on <https://www.openstreetmap.org>, and the
app will pick it up after its cached results expire.

For a **security** problem, don't open an issue — see [SECURITY.md](SECURITY.md).

## Building and testing

Building the app needs the Sailfish SDK; see the README. The C++ layer,
however, builds and runs against a plain host Qt 5, with no SDK involved:

```sh
tests/run-all.sh                                   # every suite
tests/run-all.sh tst_geomath                       # one suite
tests/tst_geomath/tst_geomath testHaversineDegenerate   # one function, after a build
```

Suites build in place, in `tests/<suite>/`: each one checks that its binary
sits in the tree it is testing, so a shadow build fails on purpose.
`tst_positionservice` needs QtPositioning from the Sailfish SDK build engine
and is skipped unless `RUN_POSITIONSERVICE=1`.

**Before submitting, these must pass:**

```sh
tests/run-all.sh --werror       # CI builds with warnings as errors
tests/run-all.sh --sanitize     # CI also runs them under ASan + UBSan
tools/check-qml-baseline.sh     # needs the Sailfish SDK's QML metadata; see the README
```

The plain `tests/run-all.sh` is the quick one to use while working; the two
flags are what CI applies, so running them before you push is what stops a
surprise. Warnings differ between compiler versions, so a build that is clean
on your machine is not automatically clean on CI's.

New functionality needs tests. Everything in `src/` except `main.cpp` is free
of Silica and `sailfishapp` so that it can be tested on the host — keep new
code on the same side of that line wherever the work is logic rather than
presentation. To add a suite, copy an existing `tests/tst_*/*.pro`, list the
`src/` files under test directly in `SOURCES`, and keep `sailfishapp` and
Silica out of it.

**Every `Q_OBJECT` class a suite compiles must have its header in `HEADERS`,
and every `Q_OBJECT` header in `HEADERS` must have its `.cpp` in `SOURCES`.**
qmake runs moc only over `HEADERS`, and whether a mismatch is fatal depends
on the compiler: gcc 12 or 14 fails the link, gcc 16 links without complaint.
`tests/run-all.sh` checks both directions before it builds anything and names
the offending `.pro`.

## Rules that are not style preferences

Each of these has cost a build-and-deploy round trip or a security review at
least once. They are not negotiable in a PR, but they are all explainable —
ask if the reason isn't obvious.

**Qt 5.6 API / QtQuick 2.0 is the baseline, and C++11.** Every QML file
imports `QtQuick 2.0`. A development host has Qt 5.15 and will happily accept
`Qt.callLater`, `QtQuick.Layouts` or `required property`; the device's Qt 5.6
rejects them at runtime and the entire page fails to create — an error
invisible on the host and fatal on the phone.
`tools/check-qml-baseline.sh` checks the QML against the SDK target's own
metadata.

**Harbour policy.** No QtLocation, WebView, D-Bus services or private
Sailfish APIs. The map is a hand-rolled slippy map precisely because
QtLocation is not allowed in a Harbour app.

**One network stack, two hosts.** There is a single `QNetworkAccessManager`,
inside `NetworkAccess`, behind the admission rules in `NetworkPolicy`, and no
other file builds a `QNetworkRequest`. A second `QNetworkAccessManager`, a
call to `ignoreSslErrors()`, following redirects, or a new host will be
rejected unless discussed first — each new host is a new party learning where
users are.

**What QML can call is a security boundary.** Every public slot,
`Q_INVOKABLE` and writable property of a type registered with QML can be
reached from any page. `tests/qmlsurface/QmlSurfaceAllowlist.h` pins that set
exactly; a change to it needs a reason. Wiring that QML must not be able to
trigger is done with private slots in `src/app/AppGraph.cpp`.

**Thread ownership.** The GUI thread never touches SQLite and never blocks on
I/O. Storage belongs to `StorageWorker` on its own thread; tile validation
and decoding belong to the thread pool. Results come back as queued signals
carrying value types.

**Plain text.** Any element rendering text that came from a server or from the
user sets `textFormat: Text.PlainText`.

**Logging.** Every log statement uses a category from `src/app/Logging.h`.
Never log a coordinate, a query box, a tag value, a response body or a
setting.

**Translatable strings.** `qsTr()` in QML, `tr()` in C++. Regenerate the
catalogue by scanning the directories, never the `.pro` — the QML files live
in `DISTFILES` and `lupdate harbour-sailtoilet.pro` silently drops all of
them:

```sh
lupdate src qml -ts translations/*.ts -locations none -no-obsolete
```

Plural (`%n`) strings need their singular and plural forms filled in and
marked finished, or the phone shows the source text with a literal "(s)".

**Translations** are welcome. The README's *Translations* section says how
to add a language; `tests/tst_translations` checks the file before it can be
merged.

**Don't hand-edit the version.** It lives in `harbour-sailtoilet.pro`, is
mirrored into the RPM spec and the changelog, and is compiled into the
User-Agent that identifies this app to the Overpass and OpenStreetMap tile
operators, whose usage policies require it to be accurate. The maintainer
bumps it as part of cutting a release; a PR should leave it alone.

## Pull requests

`main` is protected; branch, push the branch, and open the PR against `main`.
CI runs the tests, cppcheck and the QML baseline on every pull request.

```sh
git checkout -b my-change
git push -u origin my-change
```

Tagged history is merged with a merge commit rather than squashed or rebased —
release tags point into merged branches and rewriting those commits would
strand them.

Keep a PR to one subject. A commit message that says what changed and why
beats a tidy subject line with an empty body; the existing history is the
guide.
