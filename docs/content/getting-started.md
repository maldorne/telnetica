---
title: Getting started
section: Start
nav_order: 1
---
Telnetica is made first for macOS on Apple Silicon, macOS 15 or later. Versions for Windows and Linux are built too, but they are not ready for everyday play yet.

## Download

Each release of Telnetica is on the [releases page](https://github.com/maldorne/telnetica/releases), with one file per system:

| System | File |
|---|---|
| macOS (Apple Silicon) | `telnetica-<version>-macos-arm64.dmg` |
| Windows (x64) | `telnetica-<version>-windows-x64.zip` |
| Windows (ARM) | `telnetica-<version>-windows-arm64.zip` |
| Linux (x86-64) | `telnetica-<version>-linux-x86_64.tar.gz` |

Telnetica is in early development, so the releases are marked as pre-releases: expect missing features and rough edges. You can also [build it from source](/project/building.html).

## Install

### macOS

Open the `.dmg` file and drag Telnetica to the Applications folder.

Telnetica is not signed by Apple yet, so the first time you open it macOS says it cannot check the app. Close that message, open System Settings > Privacy & Security, and choose Open Anyway next to the line about Telnetica. macOS asks once more; after that, Telnetica opens like any other app.

### Windows

Extract the `.zip` file to a folder of your choice and run `telnetica.exe` from it.

### Linux

Extract the `.tar.gz` file and run `telnetica` from the folder it creates. Telnetica needs GTK 3, OpenSSL 3 and libsecret, which most desktop distributions already have.

To have Telnetica in the applications menu, with its icon, copy the `share` folder from the package into `~/.local/share` and put a link to `telnetica` somewhere on your `PATH`:

```sh
cp -R share/. ~/.local/share/
ln -s "$PWD/telnetica" ~/.local/bin/telnetica
```

## First launch

On first launch Telnetica picks a light or dark theme to match the system appearance, and the window shows the start screen. Click New Connection… and type the address and port of your MUD, or pick one you saved before, and connect. [Connecting](/guide/connecting.html) explains the start screen, and [Playing](/guide/playing.html) what you can do once you are in.

If you have no MUD at hand, the [test MUD](/reference/test-mud.html) that comes with the source code serves a few sample scenes on your own computer.

## Where settings live

Telnetica keeps `settings.toml`, a `muds` folder (one file per saved MUD, with its characters' names; their passwords go to the [system's password store](/guide/characters.html#where-passwords-are-kept)) and `known_hosts.toml` (the [certificates you trusted](/guide/connecting.html#certificates)) in its configuration folder. Command history (`history`), [session logs](/guide/logging.html) (`logs`), the debug log (`telnetica.log`), the last copy of the [MUD directory](/guide/connecting.html#the-mud-directory) (`muds-directory.json`) and when updates were last checked for (`update-check.toml`, see [Updates](/guide/settings.html#updates)) go in its data folder. Both are the same folder except on Linux.

| Platform | Configuration | Data |
|---|---|---|
| macOS | `~/Library/Application Support/Telnetica` | same |
| Windows | `%APPDATA%\Telnetica` | same |
| Linux | `$XDG_CONFIG_HOME/telnetica`, or `~/.config/telnetica` | `$XDG_DATA_HOME/telnetica`, or `~/.local/share/telnetica` |

On Linux, an `XDG_CONFIG_HOME` or `XDG_DATA_HOME` that is empty or not an absolute path is ignored, as the XDG rules say.

To keep a separate set of files, for example for testing, start the app with `--config-dir <folder>`. That folder replaces both the configuration and the data folder.
