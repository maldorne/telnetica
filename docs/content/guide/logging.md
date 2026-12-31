---
title: Logging
section: Guide
nav_order: 6
---
Telnetica can save the game text of a session to a plain text file, to read again later or to share. Logging is off by default. You can log every session, or start and stop a log while you play.

## Log every session

Turn on **Log every session** in the General tab of [Settings](/guide/settings.html). From the next connection on, each connection gets its own log file, which starts when Telnetica begins connecting and ends when the connection closes.

## Start and stop a log while playing

Choose Connection > Start Log, or "Start Log" in the [command palette](/guide/keyboard.html#command-palette), while connected or connecting. The new log starts with everything the game output still holds in its scrollback, then follows the session. Choose Connection > Stop Log, or "Stop Log" in the palette, to end it. The log also ends when the connection closes.

When a log starts, the game output shows "Logging to *file*." with the full path of the file. When it stops, it shows "Logging stopped."

## What goes in a log

- The game text as it appears in the output, without colours or other formatting.
- Telnetica's own messages, such as "Connected." or "The server closed the connection."
- The commands you send, each on its own line after "> ", when "Show sent commands in the output" is on in Settings. A prompt the command was typed after goes on the line above it.
- Never the commands typed in password mode, nor a password sent by [auto-login](/guide/characters.html). A password the MUD asked for without hiding it appears as dots, as in the output.

A prompt or any other unfinished line is written once it is complete: when more text follows it, when you send a command after it, or when the connection closes.

Logs are UTF-8 text with LF line ends, whatever the encoding of the MUD. Telnetica writes to the file once a second, and when the log stops.

## Where logs are kept

Logs go in the `logs` folder in Telnetica's data folder (see [Where settings live](/getting-started.html#where-settings-live)):

| Platform | Folder |
|---|---|
| macOS | `~/Library/Application Support/Telnetica/logs` |
| Windows | `%APPDATA%\Telnetica\logs` |
| Linux | `$XDG_DATA_HOME/telnetica/logs`, or `~/.local/share/telnetica/logs` |

Choose Connection > Show Logs Folder, or "Show Logs Folder" in the palette, to open the folder in Finder, Explorer or your file manager.

Each file is named after the MUD and the time the log started, for example `Maldorne 2026-12-30 214507.txt`. A connection that is not a saved MUD uses the name typed in the New Connection sheet, or the host when that is empty. Characters that are not allowed in file names on some system (`\ / : * ? " < > |`) become `_`.

On macOS and Linux, only your user account can read the log files.

## When a log cannot be written

If the log file cannot be created, the output shows "Could not create the log file *file*." If writing to it fails later, for example because the disk is full, the output shows "Could not write to the log file *file*, so logging stopped." In both cases the session goes on without a log.
