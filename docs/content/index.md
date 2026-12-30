---
title: Telnetica
section: Start
nav_order: 0
---
Telnetica is a desktop client for MUDs, the text games played over telnet. It uses each platform's own interface toolkit, so windows, menus and controls behave like the rest of the system and work with the screen reader. It aims to stay small in memory and quiet on the CPU.

![Telnetica showing the test MUD's colour scenario: a 256-colour grid, a truecolour gradient and the text attributes bold, dim, italic, underline, reverse and strike](/static/screenshots/ansi.png)

## Status

Telnetica is in early development (Phase 1). macOS on Apple Silicon, macOS 15 or later, is the platform it is built for first. The automated builds also compile and test it on Windows (x64 and ARM64) and on Linux (Ubuntu 24.04), but those versions are not ready for use yet.

Phase 1 covers plain telnet connections, ANSI colour, a choice of character encodings, saved MUDs, themes and settings. Phase 2 has begun with the [telnet options](/reference/telnet-options.html) for window size, terminal type, character set and end of record, compression (MCCP2 and MCCP3), the [Chinese, Japanese and Korean encodings](/reference/encodings.html), [plain-text session logs](/guide/logging.html) and [TLS connections with trust on first use](/guide/connecting.html#connection-types), [WebSocket connections](/guide/connecting.html#websocket) (wss and ws), [characters with auto-login](/guide/characters.html), their passwords in the system's keychain, an [MCP server for AI agents](/guide/ai-agents.html) and a shared [MUD directory](/guide/connecting.html#the-mud-directory) to browse. SSH, scripting and the other MUD protocols (GMCP, MSDP and others) are planned and not implemented.

## Where to go next

- [Getting started](/getting-started.html): download, install and open Telnetica.
- [Connecting](/guide/connecting.html): open a connection and save a MUD.
- [Playing](/guide/playing.html), [Themes](/guide/themes.html), [Keyboard](/guide/keyboard.html), [Settings](/guide/settings.html), [Accessibility](/guide/accessibility.html), [Logging](/guide/logging.html), [Characters and auto-login](/guide/characters.html) and [AI agents (MCP)](/guide/ai-agents.html).
- Reference: [Encodings](/reference/encodings.html), [Telnet](/reference/telnet.html), [Telnet options](/reference/telnet-options.html), the [Test MUD](/reference/test-mud.html) and the [MUD directory format](/reference/mud-directory.html).
- [Building from source](/project/building.html), to try unreleased versions or work on Telnetica.

The source code is at [github.com/maldorne/telnetica](https://github.com/maldorne/telnetica), under the MIT license.
