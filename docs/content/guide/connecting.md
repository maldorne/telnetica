---
title: Connecting
section: Guide
nav_order: 0
---
Telnetica opens on the connection form. You can connect to any host and port straight away, pick a MUD from the shared [MUD directory](#the-mud-directory), or save the MUDs you play so they are one click away next time. Connections use plain telnet, telnet inside an encrypted TLS connection when the MUD offers it, or WebSocket, the way MUD web clients connect.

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

![The connection form, with a list of saved MUDs above the Name, Host, Port, Connection, Path, Encoding, Character and Theme fields and the Browse Directory…, Save as New, Save and Connect buttons; a WebSocket MUD is selected, with its character Mira](/static/screenshots/connect-form.png)

## The connection form

The form has these fields:

- **Name**: only needed to save the MUD. Its hint reads "Needed only to save".
- **Host**: a host name or an IP address, such as `mud.example.org`. Do not add a user name, a path or `telnet://`. A WebSocket address such as `wss://mud.example.org:8443/ws` can be typed or pasted whole: when you leave the field, or connect or save, it is spread over the Host, Port, Connection and Path fields.
- **Port**: a number from 1 to 65535. Leave it empty to use port 4000, 4443 for TLS, 443 for wss or 80 for ws.
- **Connection**, next to the port: "Telnet", "Telnet over TLS", "WebSocket (wss)" or "WebSocket (ws)". See [Connection types](#connection-types).
- **Path**, only for WebSocket: the path of the address, such as `/ws`. Empty means `/`. See [WebSocket](#websocket).
- **Encoding**: how the MUD's text is turned into characters, in both directions. See [Encodings](/reference/encodings.html) for the list.
- **Character**, only for a saved MUD: "None" or one of the MUD's characters, with **Characters…** next to it to add and edit them. Connecting with a character logs in with it. See [Characters and auto-login](/guide/characters.html).
- **Theme**, only for a saved MUD: "Default" for the theme chosen in Settings, or a theme the window takes while you are connected to this MUD. See [A theme for each MUD](/guide/themes.html#a-theme-for-each-mud).

Press Enter in any field, or click "Connect", to connect. The form hides and the game output takes its place, with the input line under it. If you did not type a name, the host is used as the name.

On the next launch the form is filled in again: the MUD you last connected to is selected, with the character you connected with, or, if it was not a saved MUD, its host, port, connection type, path and encoding are filled in.

## The MUD directory

Don't know where to play yet? "Browse Directory…", at the left of the form's buttons (also in the Connection menu and the [command palette](/guide/keyboard.html#command-palette)), opens a list of MUDs shared by the Telnetica project, with what each one is about.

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

A saved MUD can also offer a WebSocket subprotocol, for the few servers that need one. There is no field for it in the form: add a `subprotocol` line to the MUD's file in the `muds` folder of the configuration folder, for example `subprotocol = "telnet"` (several can be given, separated by commas). Saving the MUD from the form keeps it.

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

When you have saved MUDs, they appear in a list under "Saved MUDs" at the top of the form, sorted by name. Each row shows the name and the host and port. Selecting a row fills in the fields.

- **Connect**: double-click a row, or select it and press Enter.
- **Add**: type a name, host, port and encoding, then click "Save as New". The button is available once the name is not empty. Names must be unique, ignoring case and accents.
- **Edit**: select a MUD, change its fields, then click "Save". The button is available only when the fields differ from the saved MUD. You can also right-click a row and choose "Edit", which puts the cursor in the Name field.
- **Delete**: right-click a row and choose "Delete", or select it and press Delete (Backspace on a Mac keyboard). There is no confirmation.
- **Undo a deletion**: press Cmd+Z (Ctrl+Z on Windows and Linux) while the list has the focus. The form shows "Deleted *name*. ⌘Z to undo" after a deletion, and "Restored *name*." after the undo. Only the last deleted MUD can be restored, and only until you delete another one.

After saving, the form shows "Saved". Saved MUDs also appear in Connection > Connect To and in the [command palette](/guide/keyboard.html). Each saved MUD can keep the [characters](/guide/characters.html) you play on it, with their passwords in your system's password store; saving the MUD's fields keeps them.

If the host, port, connection type, path and encoding in the fields match the selected MUD, connecting uses that saved MUD and its own command history. If you changed any of them, the connection is treated as a new, unsaved one.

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

The form checks the fields before connecting or saving:

- "Enter the host name or address of the MUD."
- "Enter a host name or address, without a user name or path."
- "Enter a port between 1 and 65535."
- "Enter a path such as /ws, without spaces."
- "Enter a name to save this MUD."
- "A MUD named *name* already exists"
- "Could not save *name*."

## Problems with saved files

Saved MUDs are stored as one file each in Telnetica's configuration folder. If a file cannot be used when Telnetica starts, the form lists the problem, for example "Could not read *file*, line 3: the port must be a number from 1 to 65535". The other MUDs load as usual. A MUD saved with a connection type this version does not know (by a newer Telnetica) is left out rather than connected some other way.
