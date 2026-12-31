---
title: Connecting
section: Guide
nav_order: 0
---
Telnetica opens on the start screen: the MUDs you saved, the one you played last at the top, ready to connect with one click or Enter. From there you can also connect to any host and port straight away, or pick a MUD from the shared [MUD directory](#the-mud-directory). Connections use plain telnet, telnet inside an encrypted TLS connection when the MUD offers it, or WebSocket, the way MUD web clients connect.

<aside class="quick">

**Quick reference**

- **Cmd+N**: new connection
- **Cmd+R**: reconnect
- **Cmd+Shift+D**: disconnect
- **Cmd+Z**: undo a deletion
- **Browse Directory…**: find a MUD to play
- **Port**: empty means 4000 (4443 for TLS, 443 for wss, 80 for ws)

On Windows and Linux, Ctrl instead of Cmd.

</aside>

![The start screen: the Telnetica icon and version, then the Saved MUDs list with Test MUD over WebSocket (played today as Mira) selected, Test MUD over TLS (3 days ago) and Test MUD (never played); under the list the +, − and Edit… buttons, and at the bottom Browse Directory…, New Connection… and Connect as Mira with its arrow](/static/screenshots/connect-form.png)

## The start screen

The start screen shows the Telnetica icon and version, and under them the list of saved MUDs. Each row has two lines: the MUD's name, and under it its host and port (with "TLS", "wss" or "ws" when it does not use plain telnet), the character you last played it with, if any, and how long ago that was: "today", "yesterday", "3 days ago", and so on, or "never played". The MUDs you have played come first, the most recent at the top; the ones you never played follow, by name.

When you open Telnetica, the MUD you played last is selected. To connect to the selected MUD, click the Connect button at the bottom right, press Enter, or double-click its row.

- **Connect as**: when the MUD has [characters](/guide/characters.html), the button reads "Connect as *name*" and connecting logs in with that character. The arrow attached to its right opens a menu with every character (a check marks the current one) and "No character". Picking one only changes the button: click it to connect. A MUD offers the character you last played it with, or else its first character.
- **+** opens the [New Connection](#new-connection-and-edit-mud) sheet; **New Connection…**, at the bottom, does the same.
- **−** deletes the selected MUD, with no confirmation; Delete (Backspace on a Mac keyboard) in the list does the same. See [Saved MUDs](#saved-muds) to undo it.
- **Edit…** opens the [Edit MUD](#new-connection-and-edit-mud) sheet for the selected MUD. You can also right-click a row and choose "Edit" or "Delete".
- **Browse Directory…**, at the bottom left, opens the [MUD directory](#the-mud-directory).

With no saved MUDs yet, the screen says "No saved MUDs yet", and New Connection… and Browse Directory… are there to start.

The start screen always uses the system's colours, and follows its light or dark mode as it changes. [Themes](/guide/themes.html) colour the session: the game output and the input line.

New Connection… (Cmd+N) in the Connection menu brings the start screen back while you play, with the New Connection sheet open. When the start screen is over a session, Escape goes back to it.

## New Connection and Edit MUD

![The New Connection sheet: the Name field with its hint "Needed only to save", Host, Port, Connection, Encoding and Theme, and the Cancel, Connect and Save and Connect buttons, the last two unavailable until a host is typed](/static/screenshots/new-connection.png)

**New Connection** asks for an address to connect to. It has three buttons:

- **Save and Connect**, the default (Enter): adds the MUD to your saved MUDs and connects. It needs a name.
- **Connect**: connects without saving anything. If you did not type a name, the host is used as the name.
- **Cancel**, or Escape: back to the start screen.

**Edit MUD** changes a saved MUD. **Save**, the default, is available once a field differs from the saved MUD; it saves and goes back to the list with the MUD selected, without connecting. Cancel or Escape leaves the MUD as it was.

![The Edit MUD sheet of a WebSocket MUD: Name, Host, Port, Connection, Path, Encoding, Theme, and a Characters list with Mira and Oren and the Characters… button, above Cancel and Save](/static/screenshots/edit-mud.png)

Both sheets have these fields:

- **Name**: needed to save the MUD. In New Connection its hint reads "Needed only to save". Names must be unique, ignoring case and accents.
- **Host**: a host name or an IP address, such as `mud.example.org`. Do not add a user name, a path or `telnet://`. A WebSocket address such as `wss://mud.example.org:8443/ws` can be typed or pasted whole: when you leave the field, or connect or save, it is spread over the Host, Port, Connection and Path fields.
- **Port**: a number from 1 to 65535. Leave it empty to use port 4000, 4443 for TLS, 443 for wss or 80 for ws.
- **Connection**, next to the port: "Telnet", "Telnet over TLS", "WebSocket (wss)" or "WebSocket (ws)". See [Connection types](#connection-types).
- **Path**, only for WebSocket: the path of the address, such as `/ws`. Empty means `/`. See [WebSocket](#websocket).
- **Encoding**: how the MUD's text is turned into characters, in both directions. New Connection starts with the default encoding from [Settings](/guide/settings.html). See [Encodings](/reference/encodings.html) for the list.
- **Theme**: "Default" for the theme chosen in Settings, or a theme the window takes while you are connected to this MUD. See [A theme for each MUD](/guide/themes.html#a-theme-for-each-mud).
- **Characters**, only in Edit MUD: the MUD's characters, with **Characters…** to add and edit them. See [Characters and auto-login](/guide/characters.html).

Connect, Save and Connect, and Save stay unavailable while the host, port or path is not valid. When something is wrong as you connect or save, such as a missing name, the message appears next to the field to fix; see [Messages](#messages).

## The MUD directory

Don't know where to play yet? "Browse Directory…", at the bottom left of the start screen (also in the Connection menu and the [command palette](/guide/keyboard.html#command-palette)), opens a list of MUDs shared by the Telnetica project, with what each one is about.

![The MUD Directory sheet: a search field, a list of MUDs with their language and tags, the selected MUD's description, address, encoding and website beside it, and the Add to Saved MUDs, Close and Connect buttons](/static/screenshots/directory.png)

- **Search**: type in the search field to narrow the list. Every word you type must appear in the MUD's name, tags, language or description; case and accents are ignored. Down or Enter moves to the list.
- **Details**: selecting a MUD shows its description, the address Telnetica would connect to, its encoding and its website (click it to open it in your browser).
- **Connect** (or Enter, or a double-click on the row): connects to the selected MUD without saving it.
- **Add to Saved MUDs**: saves it in your [saved MUDs](#saved-muds), with its description and website in the MUD's notes, and leaves the sheet open so you can add more. If you already have a saved MUD with the same name, nothing is added and the sheet says so: rename yours first.
- **Close** or Escape closes the sheet.

A MUD offering several ways in is saved with the best one your copy of Telnetica supports: [WebSocket](#websocket) (wss) when the MUD lists a web client address, else telnet over TLS when it lists a TLS port, else plain telnet. The encoding is the MUD's, or your default encoding when it names none.

The directory is downloaded only when you open the sheet, never when Telnetica starts, and at most once a day: a copy is kept in the data folder and used until the next day. While it downloads, a spinning indicator shows "Loading the directory…". Above the list the sheet may say:

- "The directory has not been published yet.": the list is still being put together. Try again another day.
- "Could not update the directory (*reason*). Showing the copy from *date*.": you are offline, or the server could not be reached; the last copy downloaded is shown.
- "Could not load the directory: *reason*.": it could not be downloaded and there is no copy yet.

The download is always checked against the authorities your computer trusts (never trust on first use). Builds of Telnetica made without TLS cannot download it, and the sheet says so. The format of the directory, for anyone who wants to add a MUD to it, is described in [MUD directory format](/reference/mud-directory.html).

## Connection types

- **Telnet**: the usual way to reach a MUD. Everything travels as plain text, your password included, and anyone on the network path can read it.
- **Telnet over TLS**: the same telnet session inside an encrypted TLS connection (TLS 1.2 or later), on a port the MUD keeps for it. Check the MUD's website or connection page for the port; 992 is the registered one, but most MUDs pick their own.

- **WebSocket (wss)**: the telnet session carried by WebSocket inside TLS, as the MUD's web client connects. Certificates are checked as for Telnet over TLS. See [WebSocket](#websocket).
- **WebSocket (ws)**: the same without encryption. Some MUDs offer it for their web client (Evennia's default, for example); like plain telnet, anyone on the network path can read it.

When you change the connection type, a port that is the usual one for the old type changes to the usual one for the new type: 23 and 992, or 4000 and 4443, between telnet and TLS; to and from WebSocket, the empty-field defaults (4000, 4443, 443 and 80). Any other port you typed stays as it is.

While a TLS or WebSocket connection is open, the top of the window shows the connection type after the encoding, for example "Maldorne · UTF-8 · TLS" or "Maldorne · UTF-8 · wss", and saved MUDs show it after their host and port in the list ("TLS", "wss" or "ws", with the path when it is not `/`).

## WebSocket

Many MUDs run a web client in the browser, which reaches the game over WebSocket rather than telnet. Telnetica can use the same door: useful when the telnet port is blocked by a firewall that lets web traffic through, or when the MUD only offers WebSocket. The MUD's web page or its client's settings give the address, such as `wss://mud.example.org:4443/ws`: the host, the port (443 when there is none) and the path (`/ws` here).

Telnetica sends and reads the game exactly as over telnet, colours, prompts and telnet options included, in WebSocket messages (binary ones; text messages from the server are read the same way). This is the convention of the MUD web clients that pass the telnet stream through; a MUD whose web client speaks its own format over WebSocket (JSON messages, for example) does not work this way.

A saved MUD can also offer a WebSocket subprotocol, for the few servers that need one. There is no field for it in Edit MUD: add a `subprotocol` line to the MUD's file in the `muds` folder of the configuration folder, for example `subprotocol = "telnet"` (several can be given, separated by commas). Saving the MUD from Edit MUD keeps it.

Disconnecting says goodbye with a WebSocket close message before the connection ends.

## Certificates

A TLS server (Telnet over TLS or wss) proves who it is with a certificate. Telnetica first checks it against the authorities your computer trusts, as a web browser does, and against the host name you typed. A certificate that passes connects without any question, and Telnetica does not keep anything about it.

Many MUDs make their own certificate instead of buying one from an authority (a self-signed certificate). Telnetica then uses trust on first use, the way SSH does:

- **The first time** you connect to that host and port, the connection waits and a dialog asks "Trust this certificate?". It says why the certificate could not be verified (for example "It is self-signed: it vouches for itself." or "It was issued for another name than *host*."), and shows the fingerprint of the server's key (SHA-256), who the certificate was issued to and by, and its dates. Nothing has been sent to the server yet, not even your name.
- **Connect** trusts it: Telnetica remembers the key's fingerprint for that host and port (it pins it) and connects. The output shows "Trusted the certificate of *host*:*port*." **Cancel**, the default, does not connect.
- **Later connections** with the same key connect without asking. A server that renews its certificate but keeps its key is still recognized.
- **If the key changes**, Telnetica refuses to connect and says so. Someone may be intercepting the connection; or the MUD may have replaced its certificate. There is no button to connect anyway: if you know the change is genuine (the MUD announced it, or publishes the new fingerprint), remove the old certificate in [Settings](/guide/settings.html), Connections, and connect again to be asked about the new one.

If the MUD publishes its fingerprint, compare it with the one in the dialog before you click Connect. You can also read it yourself with OpenSSL:

```sh
openssl s_client -connect mud.example.org:4443 </dev/null 2>/dev/null \
  | openssl x509 -pubkey -noout | openssl pkey -pubin -outform der \
  | openssl dgst -sha256 -c
```

The trusted certificates are kept in `known_hosts.toml` in Telnetica's configuration folder, next to the settings.

On macOS, Telnetica trusts the authorities that come with the system; on Windows, the ones in the system's trusted root store; on Linux, the system's certificate bundle. An authority you added yourself to the macOS keychain is not used: such servers go through trust on first use.

## Saved MUDs

Saved MUDs are the ones on the [start screen](#the-start-screen). They also appear in Connection > Connect To and in the [command palette](/guide/keyboard.html), which connect with the character the start screen would offer. Each saved MUD can keep the [characters](/guide/characters.html) you play on it, with their passwords in your system's password store; editing the MUD keeps them.

- **Add**: New Connection…, then Save and Connect; or Add to Saved MUDs in the [MUD directory](#the-mud-directory).
- **Edit**: select a MUD and click Edit…, or right-click its row and choose "Edit".
- **Delete**: select a MUD and click −, press Delete (Backspace on a Mac keyboard), or right-click its row and choose "Delete". There is no confirmation.
- **Undo a deletion**: press Cmd+Z (Ctrl+Z on Windows and Linux). The start screen shows "Deleted *name*. ⌘Z to undo" after a deletion, and "Restored *name*." after the undo. Only the last deleted MUD can be restored, and only until you delete another one.

Connecting to a saved MUD uses its own command history. A connection from New Connection's Connect button is a new, unsaved one.

## Encoding per MUD

Each saved MUD keeps its own encoding. Older MUDs often send Latin-1 or another single-byte encoding; Chinese, Japanese and Korean ones GBK, Big5, Shift_JIS, EUC-JP or EUC-KR; newer ones usually send UTF-8. Characters that the chosen encoding cannot represent are sent as `?`. On macOS the encoding of the current connection is shown next to the MUD's name at the top of the window, for example "Maldorne · UTF-8".

The encoding selected on a fresh start, before any connection, comes from "Default encoding" in [Settings](/guide/settings.html).

## Reconnect and disconnect

- **Reconnect** (Cmd+R) connects again to the last MUD. If you are still connected, the first press only shows "Still connected to *host*:*port*. Press ⌘R again to reconnect." Press it again within three seconds to drop the session and connect again.
- **Disconnect** (Cmd+Shift+D) closes the connection. The output stays on screen.
- **New Connection…** (Cmd+N) shows the start screen again, with the New Connection sheet open.
- **Connect To** lists the saved MUDs. Choosing another MUD while connected closes the current session without asking. Choosing the MUD you are connected to counts as a reconnect and asks twice.

On macOS, clicking the MUD's name at the top of the window opens a menu with the same commands.

If you type a command while disconnected, the output shows "Not connected. Press ⌘R to reconnect."

## Messages

The output shows the state of the connection as it changes:

- "Connecting to *host*:*port*…" ("Connecting to *host*:*port* over TLS…" for TLS, "Connecting to wss://*host*:*port*/*path* over WebSocket…" for WebSocket)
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
| Could not set up a secure connection with *host*:*port*. Check that the port takes TLS. | The TLS handshake failed. Most often the port is a plain telnet one, or the server only speaks TLS versions older than 1.2. |
| *host*:*port* has no WebSocket at *path*. Check the path. | The server answered 404 Not Found: the path is wrong. |
| *host*:*port* refused the WebSocket connection: access is not allowed. | The server answered 401 or 403. Some servers only take their own web page's connections. |
| *host*:*port* did not answer as a WebSocket server. Check the port and the connection type. | Something answered, but not a WebSocket handshake: a telnet or plain web port, a wss port reached with ws, or the other way round. |
| The certificate of *host*:*port* has a different key from the one you trusted. … | The key changed since you trusted it; see [Certificates](#certificates). |
| Did not connect: the certificate of *host*:*port* was not trusted. | You chose Cancel when asked about the certificate. |
| Connection lost: network error *n*. | Another error after the connection was made. |
| Could not connect to *host*:*port*: network error *n*. | Another error while connecting. |

When the system gives no error number, "a network error" takes the place of "network error *n*". On Windows and Linux, the messages say "Ctrl+R" instead of "⌘R". The system's full description of the error goes to the debug log (Help > Show Debug Log).

New Connection and Edit MUD check the fields before connecting or saving:

- "Enter the host name or address of the MUD."
- "Enter a host name or address, without a user name or path."
- "Enter a port between 1 and 65535."
- "Enter a path such as /ws, without spaces."
- "Enter a name to save this MUD."
- "A MUD named *name* already exists"
- "Could not save *name*."

## Problems with saved files

Saved MUDs are stored as one file each in Telnetica's configuration folder. If a file cannot be used when Telnetica starts, the start screen lists the problem, for example "Could not read *file*, line 3: the port must be a number from 1 to 65535". The other MUDs load as usual. A MUD saved with a connection type this version does not know (by a newer Telnetica) is left out rather than connected some other way.
