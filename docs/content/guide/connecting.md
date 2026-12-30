---
title: Connecting
section: Guide
nav_order: 0
---
Telnetica opens on the connection form. You can connect to any host and port straight away, or save the MUDs you play so they are one click away next time. Connections use plain telnet.

<aside class="quick">

**Quick reference**

- **Cmd+N**: new connection
- **Cmd+R**: reconnect
- **Cmd+Shift+D**: disconnect
- **Cmd+Z**: undo a deletion
- **Port**: empty means 4000

On Windows and Linux, Ctrl instead of Cmd.

</aside>

![The connection form, with a list of saved MUDs above the Name, Host, Port and Encoding fields and the Save as New, Save and Connect buttons](/static/screenshots/connect-form.png)

## The connection form

The form has four fields:

- **Name**: only needed to save the MUD. Its hint reads "Needed only to save".
- **Host**: a host name or an IP address, such as `mud.example.org`. Do not add a user name, a path or `telnet://`.
- **Port**: a number from 1 to 65535. Leave it empty to use port 4000.
- **Encoding**: how the MUD's text is turned into characters, in both directions. See [Encodings](/reference/encodings.html) for the list.

Press Enter in any field, or click "Connect", to connect. The form hides and the game output takes its place, with the input line under it. If you did not type a name, the host is used as the name.

On the next launch the form is filled in again: the MUD you last connected to is selected, or, if it was not a saved MUD, its host, port and encoding are filled in.

## Saved MUDs

When you have saved MUDs, they appear in a list under "Saved MUDs" at the top of the form, sorted by name. Each row shows the name and the host and port. Selecting a row fills in the fields.

- **Connect**: double-click a row, or select it and press Enter.
- **Add**: type a name, host, port and encoding, then click "Save as New". The button is available once the name is not empty. Names must be unique, ignoring case and accents.
- **Edit**: select a MUD, change its fields, then click "Save". The button is available only when the fields differ from the saved MUD. You can also right-click a row and choose "Edit", which puts the cursor in the Name field.
- **Delete**: right-click a row and choose "Delete", or select it and press Delete (Backspace on a Mac keyboard). There is no confirmation.
- **Undo a deletion**: press Cmd+Z (Ctrl+Z on Windows and Linux) while the list has the focus. The form shows "Deleted *name*. ⌘Z to undo" after a deletion, and "Restored *name*." after the undo. Only the last deleted MUD can be restored, and only until you delete another one.

After saving, the form shows "Saved". Saved MUDs also appear in Connection > Connect To and in the [command palette](/guide/keyboard.html).

If the host, port and encoding in the fields match the selected MUD, connecting uses that saved MUD and its own command history. If you changed any of them, the connection is treated as a new, unsaved one.

## Encoding per MUD

Each saved MUD keeps its own encoding. Older MUDs often send Latin-1 or another single-byte encoding; Chinese, Japanese and Korean ones GBK, Big5, Shift_JIS, EUC-JP or EUC-KR; newer ones usually send UTF-8. Characters that the chosen encoding cannot represent are sent as `?`. On macOS the encoding of the current connection is shown next to the MUD's name at the top of the window, for example "Maldorne · UTF-8".

The encoding selected on a fresh start, before any connection, comes from "Default encoding" in [Settings](/guide/settings.html).

## Reconnect and disconnect

- **Reconnect** (Cmd+R) connects again to the last MUD. If you are still connected, the first press only shows "Still connected to *host*:*port*. Press ⌘R again to reconnect." Press it again within three seconds to drop the session and connect again.
- **Disconnect** (Cmd+Shift+D) closes the connection. The output stays on screen.
- **New Connection…** (Cmd+N) shows the form again.
- **Connect To** lists the saved MUDs. Choosing another MUD while connected closes the current session without asking. Choosing the MUD you are connected to counts as a reconnect and asks twice.

On macOS, clicking the MUD's name at the top of the window opens a menu with the same commands.

If you type a command while disconnected, the output shows "Not connected. Press ⌘R to reconnect."

## Messages

The output shows the state of the connection as it changes:

- "Connecting to *host*:*port*…"
- "Connected."
- "Disconnected. Press ⌘R to reconnect."

Connecting somewhere else while connected closes the current connection first: "Disconnected from *host*:*port*." comes before the new "Connecting to…".

When a connection fails or ends, one of these messages appears, followed by "Press ⌘R to reconnect.":

| Message | Meaning |
| --- | --- |
| Host not found: *host*. | The name does not resolve. Check the spelling. |
| Connection refused by *host*:*port*. | The machine answered, but nothing listens on that port. |
| No answer from *host*:*port*. | The connection was not made within 15 seconds. |
| *host*:*port* is unreachable. | There is no route to that machine. |
| The network is not available. | Your computer has no network. |
| The server closed the connection. | The MUD ended the session. |
| The connection to *host*:*port* was interrupted. | The connection was reset. |
| The compressed stream from the server was corrupted. | The server's [compressed text](/reference/telnet-options.html#compression-mccp2-and-mccp3) arrived damaged, and nothing after it can be read. |
| Connection lost: network error *n*. | Another error after the connection was made. |
| Could not connect to *host*:*port*: network error *n*. | Another error while connecting. |

When the system gives no error number, "a network error" takes the place of "network error *n*". On Windows and Linux, the messages say "Ctrl+R" instead of "⌘R". The system's full description of the error goes to the debug log (Help > Show Debug Log).

The form checks the fields before connecting or saving:

- "Enter the host name or address of the MUD."
- "Enter a host name or address, without a user name or path."
- "Enter a port between 1 and 65535."
- "Enter a name to save this MUD."
- "A MUD named *name* already exists"
- "Could not save *name*."

## Problems with saved files

Saved MUDs are stored as one file each in Telnetica's configuration folder. If a file cannot be used when Telnetica starts, the form lists the problem, for example "Could not read *file*, line 3: the port must be a number from 1 to 65535". The other MUDs load as usual.
