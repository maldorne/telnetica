---
title: Building from source
section: Project
nav_order: 0
---
Telnetica can be built from its source code on a Mac. This is the way to try versions that are not released yet, or to work on Telnetica itself. To play, the [released versions](/getting-started.html) are simpler.

## Requirements

- A Mac with Apple Silicon and macOS 15 or later.
- The Xcode command line tools (`xcode-select --install`).
- [xmake](https://xmake.io) 3. The automated builds use xmake 3.1.
- GNU gettext, for the interface translations: `brew install gettext`. The build stops with an error if gettext's `msgfmt` is not found.
- Git and a network connection. The first build downloads and compiles wxWidgets, Boost and OpenSSL, which takes a while.

TLS connections need OpenSSL 3. To build without them (no "Telnet over TLS" or "WebSocket (wss)" in the New Connection and Edit MUD sheets; plain WebSocket stays), configure with `xmake f --tls=n` before building. On Linux the build uses the system's OpenSSL (`libssl-dev` on Debian and Ubuntu); on macOS and Windows it compiles its own and links it in.

On Linux, characters' passwords go to the Secret Service through the system's libsecret (`libsecret-1-dev` on Debian and Ubuntu), found with pkg-config. Without it the app still builds, with no password store: characters log in with their name only.

## Build

```
git clone https://github.com/maldorne/telnetica.git
cd telnetica
xmake
```

`xmake` with no arguments builds a debug version of the app and the [test MUD](/reference/test-mud.html). The app ends up in a folder named after the build mode:

```
open build/macosx/arm64/debug/Telnetica.app
```

For an optimised build that still has debug symbols:

```
xmake f -m releasedbg && xmake
open build/macosx/arm64/releasedbg/Telnetica.app
```

To run the tests:

```
xmake build telnetica-tests && xmake run telnetica-tests
```

## Translations

The build compiles the interface translations in `locale/*.po` with gettext's `msgfmt`; compiled `.mo` files are not kept in the repository. After changing text in the interface, run `tools/update-translations.sh` and translate the new entries in `locale/es.po`.

## The documentation site

These pages are Markdown files in `docs/content`, turned into this site by a small generator in `docs/tool`. To build the site on your computer:

```
tools/build-docs.sh
```

It writes the site to `docs/dist` and stops if a page links to one that does not exist.

The screenshots in `docs/static/screenshots` are taken on a Mac from demo scenes in the app, and kept in the repository. After a change to the interface, take them again with an optimised build:

```
xmake f -m releasedbg && xmake
tools/capture-screenshots.sh
```

The script starts the test MUD on port 4000; set `TELNETICA_DEMO_PORT` to use another port.
