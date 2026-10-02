# Security policy

## Reporting a vulnerability

Email **linuxtoxa@proton.me**. Please don't open a public issue for a security
problem before it is fixed.

Include what you can: what the issue is, how to reproduce it, the app version
(About page, or the RPM's version), and which SailfishOS release and device
you saw it on.

What to expect:

- An acknowledgement within **14 days**. This is one person, not a staffed
  security team — if you have heard nothing by then, assume the mail went
  astray and send it again.
- A confirmed vulnerability fixed in a released version within **60 days** of
  the report, sooner where the severity warrants it.
- Credit in the release notes if you want it, none if you don't.

There is no bug bounty.

## Scope

In scope: the source in this repository, and the RPMs published on its
releases page.

Out of scope, because they are not this project's to fix:

- The services the app reads from — the Overpass API at `overpass-api.de` and
  the OpenStreetMap tile server at `tile.openstreetmap.org` — and the
  OpenStreetMap data itself. Report problems with those to their operators,
  and wrong toilet data to OpenStreetMap.
- SailfishOS itself and the Silica components.

## Posture

All of this is verifiable in `src/net/`, `src/data/` and `src/app/`, and is
worth knowing before you go looking for a class of bug that isn't there:

- **No credentials at all.** No account, no API key, no token, no password.
  There is nothing to leak, and nothing to steal from a backup of the app's
  data directory.
- **No cookies.** The network stack installs a cookie jar that accepts
  nothing and returns nothing (`src/net/NoOpCookieJar.cpp`). Authentication
  and proxy-authentication challenges abort the request instead of offering
  credentials.
- **HTTPS only, TLS 1.2 or later, to an exact-match allowlist of two hosts**
  (`src/net/NetworkPolicy.cpp`, `src/net/Endpoints.h`). Hosts are compared in
  their punycode form, so look-alike names fail. Each host is bound to one
  request channel with its own size, time and concurrency limits. Plain HTTP
  and any other host are refused before a request is built. TLS errors are
  never ignored.
- **Redirects are never followed.** Any 3xx response is treated as an error
  (`src/net/HttpRequestGuard.cpp`), so an allowlisted host cannot bounce the
  app somewhere off the list.
- **QML cannot reach the network.** The QML engine gets a network factory
  that refuses every request (`src/net/DenyAllQmlNetworkFactory.cpp`), so
  an image URL or rich-text `<img>` cannot become a third host.
- **Foreground only.** New requests are issued only while the app is the
  active application. The cover page cannot cause network activity or start
  positioning.
- **The search does not send your position.** It is snapped to the centre of
  a 0.01° grid cell (roughly a kilometre across) before the query box is
  built.
- **All SQL is prepared with bound parameters**, never built by string
  concatenation, and only the storage thread touches the database.
- **App-private storage.** The process runs with umask 077; directories are
  0700 and files 0600. Cached results expire after 7 days, and Settings can
  clear everything.
- **Logs carry no location.** Coordinates, query boxes, tag values and
  response bodies are never logged.
- **Text from OpenStreetMap is rendered as plain text.** No rich text, no
  HTML interpretation.

What a network observer does learn, unavoidably: the device's IP address, the
grid cell being searched, the map tiles being viewed (which, zoomed in, reveal
the area at street level), and the timing. The README states this plainly
rather than leaving it here.

The design was threat-modelled with STRIDE before it was built. The `MIT-`,
`T-` and `AR-` identifiers in source comments refer to that model, which is
maintained outside this repository; each comment is written to stand on its
own without it.

## Install Release builds, not Debug

A Debug build adds `CONFIG+=qml_debug`, which opens a QML debugging port —
anything able to reach that port can inspect the app and execute JavaScript
inside it. The published RPMs are Release builds. If you build from source for
daily use, build Release too.

## Misleading information is a reportable defect

The app shows what OpenStreetMap says about a toilet — fee, wheelchair
access, changing table, opening hours. Where the data says nothing, the app
shows the fact as unknown rather than guessing. Someone may plan a trip on
"wheelchair accessible" or "open now", so a display that claims more than the
data supports (an unknown shown as known, a stale result presented as fresh,
"open now" from hours the app could not interpret) is treated as a defect,
and the same reporting address applies.
