# Telnetica

A cross-platform desktop MUD client for macOS, Windows and Linux, with native
user interfaces and a small CPU and memory footprint.

Status: early development. macOS (Apple Silicon, macOS 15 or later) only for
now.

## Build and run

Requires [xmake](https://xmake.io) 3, the Xcode command line tools and GNU
gettext (`brew install gettext`) for the interface translations. The build
compiles `locale/*.po` into the app bundle with gettext's `msgfmt` and stops
with an error if `msgfmt` is not found; compiled `.mo` files are not kept in
the repository.

After changing interface text, run `tools/update-translations.sh` and
translate the new entries in `locale/es.po`.

    xmake                                   # first build fetches and builds wxWidgets and Boost
    open build/macosx/arm64/debug/Telnetica.app

The app lands in a folder named after the build mode: `debug` by default,
`releasedbg` after `xmake f -m releasedbg` (optimised, with symbols):

    xmake f -m releasedbg && xmake
    open build/macosx/arm64/releasedbg/Telnetica.app

Tests and the local test MUD:

    xmake build telnetica-tests && xmake run telnetica-tests
    xmake run telnetica-testmud             # then connect to 127.0.0.1:4000
    xmake run telnetica-testmud 4111        # or pick another port if 4000 is taken

Goals:

- Connect over telnet (with TLS), WebSocket (wss) and SSH.
- TinTin++-compatible scripting language, with Lua for larger scripts.
- Support for the MUD protocols in common use (GMCP, MSDP, MCCP, MXP, MSSP, ...).
- Import settings, scripts and maps from other MUD clients.
- Log export, including the colour format accepted by deathlogs.com.
- An MCP server so AI agents can drive the client and the MUD it is connected to.

License: [MIT](license.md).
