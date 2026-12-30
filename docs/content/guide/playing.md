---
title: Playing
section: Guide
nav_order: 1
---
Once connected, the window shows the game output with the input line under it. The input line keeps the keyboard focus while you play, so you can type at any time, even while you scroll or select text in the output.

<aside class="quick">

**Quick reference**

- **`;`**: separates commands
- **`\;`**: sends a `;`
- **Up, Down**: command history
- **Page Up, Page Down**: scroll the output
- **History**: last 500 commands
- **Scrollback**: 20,000 lines by default

</aside>

## The input line

Type a command and press Enter to send it. Pressing Enter on an empty line sends an empty line, which many MUDs use to continue a page of text.

The line above the input takes the theme's accent colour while the input has the focus.

When "Show sent commands in the output" is on in [Settings](/guide/settings.html), each command you send appears in the output in a dimmed colour. It is on by default.

## Several commands on one line

A `;` separates commands. `north;open door;west` sends three commands, one after the other. Empty commands are skipped, so `north;;west` sends two.

To send a `;` as part of a command, write `\;`. For example, `say wait\; I am coming` sends `say wait; I am coming`. A backslash before any other character is sent as it is.

## Command history

Up shows the previous command, Down the next one. If you had started typing, Down past the newest command gives that text back.

- Each saved MUD has its own history. A connection that is not saved shares a history with other connections to the same host and port.
- The history keeps the last 500 commands. A command that repeats the one before it is stored once.
- A line with several commands is stored whole, as you typed it.
- The history is saved to disk when you disconnect, switch to another MUD or close the window, and is loaded again on the next connection.
- Nothing typed in password mode is stored.

If the history cannot be written, the output shows "Could not save the command history."

## Scrolling

Scroll the output with the mouse wheel, the trackpad or the scroll bar. From the input line, Page Up and Page Down scroll by one page.

While you are at the end, new text keeps the view at the end. Once you scroll up, the view stays where it is and new text does not move it. A notice in the lower right corner counts the lines that arrived below, for example "12 new lines". Click the notice, choose View > Scroll to End, or scroll back to the bottom to follow the game again.

The output keeps the last 20,000 lines by default. You can change this with "Scrollback" in [Settings](/guide/settings.html).

## Selecting and copying

Select text in the output with the mouse:

- Drag to select characters. Dragging above or below the output scrolls it.
- Double-click to select a word. Keep the button down and drag to extend by words.
- Triple-click to select a whole line, including the parts of it that wrap onto the next rows. Drag to extend by lines.

Cmd+C (Ctrl+C on Windows and Linux) copies. If the input line has selected text, that text is copied; otherwise the selection in the output is copied. Copied output is plain text, with one line break at the end of each line of the game.

Cmd+A selects all the text in the input line when it has some. When the input line is empty, Cmd+A selects everything in the output.

## Password mode

When the MUD asks for a password, it tells the client to stop showing what you type. Telnetica then switches the input line to password mode.

![The test MUD asking for a password, with the input line in password mode showing the word Password](/static/screenshots/password.png)

In password mode:

- The word "Password" appears before the input, and what you type is shown as dots.
- Anything already in the input line is put aside, not sent, and comes back when the mode ends.
- The line is sent whole, so a `;` in a password is sent as it is.
- Nothing is stored in the history, and nothing is shown in the output.
- The field cannot be copied or cut.

The input line returns to normal when the MUD shows typing again, or when the connection ends. Telnetica never stores what you type in password mode.

Some MUDs ask for the password without hiding what you type. When a prompt has the word "password", "contraseña" or "clave" in it and the MUD left its echo on, the input line switches to password mode for the next line all the same, and the output shows dots in its place. See [Passwords asked for with the echo on](/guide/characters.html#passwords-asked-for-with-the-echo-on).

To have Telnetica type the name and password for you, save them as a [character](/guide/characters.html) of the MUD; the password then goes to your system's password store.
