---
title: Keyboard
section: Guide
nav_order: 3
---
You can connect, play and change the main settings without the mouse. This page lists the shortcuts as they are on macOS. On Windows and Linux, use Ctrl wherever this page says Cmd. Selecting text in the game output still needs the mouse.

## Command palette

Press Cmd+Shift+P to open the command palette. It floats over the window and lists the commands that make sense at the moment.

![The command palette over the game output, with "the" typed in its search field and the theme commands listed below it](/static/screenshots/palette.png)

Type to filter the list. Matching ignores case and accents. Commands whose name starts with what you typed come first, then those where a word starts with it, then any other match. If nothing matches, the palette shows "No matches".

| Key | Action |
| --- | --- |
| Up, Down | Move through the list |
| Enter | Run the selected command |
| Escape | Close the palette |

Clicking outside the palette also closes it. After a command runs, or after Escape, the focus goes back to the input line, or to the start screen when it is showing.

The palette offers:

- "Connect to *name*" for each saved MUD.
- "Characters on *name*", for the MUD selected on the start screen, or the one you last connected to.
- "New Connection" (Cmd+N).
- "Browse Directory", to open the [MUD directory](/guide/connecting.html#the-mud-directory).
- "Disconnect" (Cmd+Shift+D), while connected or connecting.
- "Reconnect" (Cmd+R), after the first connection.
- "Start Log" while connected or connecting, or "Stop Log" while a log is being written. See [Logging](/guide/logging.html).
- "Show Logs Folder".
- "Theme: *name*" for each theme other than the one in use.
- "Increase contrast", or "Normal contrast" when contrast is already increased.
- "Settings" (Cmd+,).
- "Check for Updates", as the menu item does (see [Updates](/guide/settings.html#updates)).

## Menu shortcuts

| Shortcut | Menu item |
| --- | --- |
| Cmd+N | Connection > New Connection… |
| Cmd+R | Connection > Reconnect |
| Cmd+Shift+D | Connection > Disconnect |
| Cmd+Shift+P | Connection > Command Palette… |
| Cmd+W | Connection > Close Window |
| Cmd+Q | Quit Telnetica, in the application menu (macOS) |
| Cmd+Z | Edit > Undo |
| Cmd+X | Edit > Cut |
| Cmd+C | Edit > Copy |
| Cmd+V | Edit > Paste |
| Cmd+A | Edit > Select All |
| Cmd+, | Settings… (in the application menu on macOS, in the Edit menu elsewhere) |
| Cmd+= | View > Bigger |
| Cmd+- | View > Smaller |
| Cmd+0 | View > Actual Size |

These menu items have no shortcut: Connection > Browse Directory…, Connection > Connect To, Connection > Characters…, Connection > Start Log (Stop Log while logging), Connection > Show Logs Folder, View > Theme, View > Increase Contrast, View > Scroll to End, Help > Show Debug Log, Check for Updates… (in the application menu on macOS, in the Help menu elsewhere) and About Telnetica.

Cmd+R asks for a second press when you are still connected. Cmd+W closes the window in front, which may be the Settings window.

## Edit commands in Telnetica

The Edit commands work on the game output as well as on text fields:

- **Copy** copies the selected text in the input line or another field. When the field has no selection, it copies the selection in the game output.
- **Select All** selects the text in the focused field when it has some. When the input line is empty, it selects the whole game output.
- **Cut** and **Copy** do nothing in the password field.
- **Undo** undoes typing in the focused field. On the start screen, it restores the last deleted MUD.

## Input line

| Key | Action |
| --- | --- |
| Enter | Send the line |
| Up | Previous command in the history |
| Down | Next command in the history |
| Page Up | Scroll the output up one page |
| Page Down | Scroll the output down one page |

Up and Down do nothing in password mode. See [Playing](/guide/playing.html) for the history and the `;` separator.

## Start screen

| Key | Action |
| --- | --- |
| Tab, Shift+Tab | Move between the list and the buttons |
| Up, Down | Move through the saved MUDs, when the list has the focus |
| Enter | Connect to the selected MUD, as the Connect button shows |
| Delete or Backspace | Delete the selected MUD, when the list has the focus |
| Cmd+Z | Restore the last deleted MUD |
| Escape | Back to the session, when the start screen was opened over one |

In the New Connection and Edit MUD sheets, Enter presses the default button (Save and Connect, or Save) and Escape cancels.

See [Connecting](/guide/connecting.html) for more about saved MUDs.

## MUD directory

| Key | Action |
| --- | --- |
| Tab, Shift+Tab | Move between the search field, the list and the buttons |
| Down or Enter, in the search field | Move to the list |
| Up, Down | Move through the MUDs, when the list has the focus |
| Enter | Connect to the selected MUD |
| Escape | Close the directory |
