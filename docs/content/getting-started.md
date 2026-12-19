---
title: Getting started
section: Start
nav_order: 1
---
There are no packaged releases yet. To try Telnetica, build it from source on a Mac.

## Requirements

- A Mac with Apple Silicon and macOS 15 or later.
- The Xcode command line tools (`xcode-select --install`).
- [xmake](https://xmake.io) 3. The automated builds use xmake 3.1.
- GNU gettext, for the interface translations: `brew install gettext`. The build stops with an error if gettext's `msgfmt` is not found.
- Git and a network connection. The first build downloads and compiles wxWidgets and Boost, which takes a while.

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

## First launch

On first launch Telnetica picks a light or dark theme to match the system appearance, and the window shows the connection form. See [Connecting](/guide/connecting.html) to open your first connection. If you have no MUD at hand, start the [test MUD](/reference/test-mud.html) and connect to `127.0.0.1` port `4000`.

## Where settings live

Telnetica keeps `settings.toml` and a `muds` folder (one file per saved MUD) in its configuration folder. Command history (`history`) and the debug log (`telnetica.log`) go in its data folder. Both are the same folder except on Linux.

| Platform | Configuration | Data |
|---|---|---|
| macOS | `~/Library/Application Support/Telnetica` | same |
| Windows | `%APPDATA%\Telnetica` | same |
| Linux | `$XDG_CONFIG_HOME/telnetica`, or `~/.config/telnetica` | `$XDG_DATA_HOME/telnetica`, or `~/.local/share/telnetica` |

On Linux, an `XDG_CONFIG_HOME` or `XDG_DATA_HOME` that is empty or not an absolute path is ignored, as the XDG rules say.

To keep a separate set of files, for example for testing, start the app with `--config-dir <folder>`. That folder replaces both the configuration and the data folder.
