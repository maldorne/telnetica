<p align="center">
  <img src="resources/icon/telnetica-macos-dark.svg" width="128" height="128" alt="Telnetica icon: a prompt chevron and an amber block cursor">
</p>

<h1 align="center">Telnetica</h1>

<p align="center">A desktop client for MUDs, the text games played over telnet.</p>

<p align="center">
  <a href="https://maldorne.github.io/telnetica/">Documentation</a>
  &nbsp;·&nbsp;
  <a href="https://github.com/maldorne/telnetica/releases">Download</a>
  &nbsp;·&nbsp;
  <a href="https://maldorne.github.io/telnetica/project/building.html">Build from source</a>
</p>

<p align="center">
  <a href="https://github.com/maldorne/telnetica/actions/workflows/ci.yml"><img src="https://github.com/maldorne/telnetica/actions/workflows/ci.yml/badge.svg" alt="ci"></a>
</p>

<p align="center">
  <img src="docs/static/screenshots/readme-ansi-classic-vga.png" width="820" alt="Telnetica in the Classic VGA theme with increased contrast, showing the test MUD's colour scene: a 256-colour grid, a truecolour gradient and the text attributes bold, dim, italic, underline, blink, reverse and strike">
</p>

Telnetica uses each platform's own interface toolkit, so windows, menus and
controls behave like the rest of the system and work with the screen reader.
It aims to stay small in memory and quiet on the CPU.

## Status

Early development: Phases 1 and 2 are in. macOS on Apple Silicon, macOS 15
or later, is the platform it is built for first. Windows (x64 and ARM64)
and Linux (x86-64) versions are built, tested and released too, but they
are not ready for everyday play yet.

What works today:

- Telnet, telnet over TLS (with trust on first use for self-signed
  certificates) and WebSocket (wss and ws) connections.
- Telnet options NAWS, TTYPE/MTTS, CHARSET and EOR, and MCCP2/MCCP3
  compression.
- ANSI colour (16, 256 and truecolour) and character encodings from
  UTF-8 to the single-byte code pages and Chinese, Japanese and Korean.
- Saved MUDs with characters and auto-login, passwords kept in the
  system's password store.
- Themes, a theme editor and a theme per MUD.
- Plain-text session logs.
- A browser for the shared MUD directory.
- A notice when a new release is out (checked once a day; it can be
  turned off).
- An MCP server so AI agents can drive the client and the MUD it is
  connected to, off by default.

The [user guide](https://maldorne.github.io/telnetica/guide/connecting.html)
explains each.

Planned, not implemented yet:

- SSH connections.
- TinTin++-compatible scripting, with Lua for larger scripts.
- The out-of-band MUD protocols (GMCP, MSDP, MSSP, ...) and markup (MXP,
  ...).
- A mapper.
- Importing settings, scripts and maps from other MUD clients.
- Log export, including the colour format accepted by deathlogs.com.

## Install

Releases are on the [releases page](https://github.com/maldorne/telnetica/releases),
with a disk image for macOS, zip archives for Windows (x64 and ARM64) and
a tar.gz archive for Linux (x86-64);
[Getting started](https://maldorne.github.io/telnetica/getting-started.html)
explains how to install each. They are pre-releases while Telnetica is in
early development.

## Build and run

Requires [xmake](https://xmake.io) 3, the Xcode command line tools and GNU
gettext (`brew install gettext`). The full list is in
[Building from source](https://maldorne.github.io/telnetica/project/building.html);
to install a released version instead, see
[Getting started](https://maldorne.github.io/telnetica/getting-started.html).

    xmake                                   # first build fetches and builds wxWidgets and Boost
    open build/macosx/arm64/debug/Telnetica.app

The app lands in a folder named after the build mode: `debug` by default,
`releasedbg` after `xmake f -m releasedbg` (optimised, with symbols):

    xmake f -m releasedbg && xmake
    open build/macosx/arm64/releasedbg/Telnetica.app

Tests and the local [test MUD](https://maldorne.github.io/telnetica/reference/test-mud.html):

    xmake build telnetica-tests && xmake run telnetica-tests
    xmake run telnetica-testmud             # then connect to 127.0.0.1:4000
    xmake run telnetica-testmud 4111        # or pick another port if 4000 is taken

## Working on the project

Translations: after changing interface text, run
`tools/update-translations.sh` and translate the new entries in
`locale/es.po`. The build compiles `locale/*.po` with gettext's `msgfmt` and
stops with an error if `msgfmt` is not found; compiled `.mo` files are not
kept in the repository.

Documentation: the pages are Markdown in `docs/content`, built into a static
site by a small generator in `docs/tool`. CI publishes it to GitHub Pages on
every push to `master`. The screenshots in `docs/static/screenshots` are
taken on a Mac and kept in the repository; take them again after a change
to the interface. To build the site locally:

    tools/build-docs.sh                     # writes docs/dist
    xmake f -m releasedbg && xmake build telnetica telnetica-testmud
    tools/capture-screenshots.sh            # refreshes the screenshots; TELNETICA_DEMO_PORT=4111 if port 4000 is taken

Releases: set the version in `xmake.lua`, commit, and push a tag `vX.Y.Z`
for that commit. The release workflow builds and tests the Linux and
Windows packages and puts them in a draft release; it fails if the tag
does not match the version in `xmake.lua`. Then, on a Mac with macOS 26 or
later and a checkout of the tag, `tools/release-macos.sh vX.Y.Z` builds
and tests the disk image and adds it to the same release. Once the draft
holds all four packages, publish it as a pre-release:
`gh release edit vX.Y.Z --prerelease --draft=false`.

## License

[MIT](license.md). Third-party components and their licences are listed in
[third-party-notices.md](third-party-notices.md).
