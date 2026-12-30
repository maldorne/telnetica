---
title: Test MUD
section: Reference
nav_order: 3
---
The test MUD is a small local server with one scenario per feature the client must handle. It is useful for trying Telnetica without a real MUD, and for checking a change by hand. It listens on `127.0.0.1` only, so other machines cannot reach it.

## Running it

`xmake` builds it with the app. Run it from the repository folder:

```
xmake run telnetica-testmud          # port 4000
xmake run telnetica-testmud 4111     # another port, if 4000 is taken
```

The command is `telnetica-testmud [port [tls-port [ws-port [login-port]]]]`, with port 4000 when none is given. It prints the address it listens on and runs until you stop it with Ctrl-C. Then connect Telnetica to host `127.0.0.1` and that port. Several connections can be open at once.

## TLS

The same scenarios are offered over TLS on a second port: *tls-port*, or the first port plus 443 when it is not given (4443 for 4000, 4554 for 4111). At start the server makes a new key and a certificate for it, signed by itself, for the name `localhost` and the address `127.0.0.1`, valid for a year. It prints the port and the key's fingerprint:

```
telnetica-testmud listening on 127.0.0.1:4000
TLS on 127.0.0.1:4443, key fingerprint (SHA-256)
  D8:F3:FB:99:C1:DB:82:FF:97:79:5B:B5:96:C7:FB:D6:93:EF:85:55:0C:03:EE:2D:E6:55:ED:5B:DF:A4:E9:8C
```

Connect with "Telnet over TLS" to that port and Telnetica asks whether to trust the certificate (see [Certificates](/guide/connecting.html#certificates)); compare the fingerprint with the one printed. As every start makes a new key, connecting again after restarting the test MUD shows the warning for a changed key: remove the old certificate in Settings, Connections, to be asked again.

Builds without TLS (`xmake f --tls=n`) have no TLS port, and only plain WebSocket.

## WebSocket

The scenarios are offered over WebSocket too, on a third port: *ws-port*, or the first port plus 80 when it is not given (4080 for 4000, 4191 for 4111). The same port takes both plain WebSocket (ws) and WebSocket inside TLS (wss): a connection that opens with a TLS handshake gets the TLS port's certificate, so its fingerprint is the one printed for TLS, and trusting it for wss pins it for that port.

```
WebSocket (ws and wss) on 127.0.0.1:4080, at / and /ws
```

The game travels in binary WebSocket messages, as MUD web clients send it. The paths answer differently, to try what Telnetica says when a handshake is refused:

| Path | Answer |
|---|---|
| `/` and `/ws` (any query) | The WebSocket handshake, then the scenarios. The first subprotocol the client offers, if any, is accepted. |
| `/forbidden` | 403 Forbidden. |
| anything else | 404 Not Found. |

A request that is not a WebSocket handshake (a web browser opening the address) gets 426 Upgrade Required.

## Login

Two more ports ask for a name and a password before the scenarios, the way MUDs do, to try [auto-login](/guide/characters.html#how-auto-login-works): *login-port*, or the first port plus 23 when it is not given (4023 for 4000), and the port after it (4024).

```
Login on 127.0.0.1:4023 (password with the echo off) and 127.0.0.1:4024 (with the echo on)
```

1. "By what name are you known? ", with no GA after it: a prompt only because it stays unchanged. An empty line asks again; so does the name `nobody`, after "There is no one by that name.", which is how a second name prompt looks.
2. "Password: ". On *login-port* the server turns its echo off and ends the prompt with GA; on the port after it, the echo stays on and there is no GA.
3. Any password is accepted: "Welcome, *name*. Your password has *n* characters.", then the list of scenarios.

Save a MUD with host `127.0.0.1` and one of these ports, add a character with any password, and connect with it.

## Scenarios

After connecting you get the list of scenarios and a `> ` prompt. Type a scenario's name and press Return.

| Command | What the server sends |
|---|---|
| `ansi` | The 16 colours as text and background, a 256-colour grid, a truecolour gradient, a colour in the colon form (`38:2::r:g:b`), the attributes bold, dim, italic, underline, blink, reverse, conceal and strike, then sequences that should not show: clear screen, hide cursor and a window title. |
| `room` | A short moment of play in the eight basic colours, bright and bold: a room with its exits, a tell, a guild channel, a fight and a prompt. The theme pictures in [Themes](/guide/themes.html) show it. |
| `echo` | A `Password:` prompt with the server echo turned on, so typing is hidden. After you answer, echo goes off and the server says how many characters it got. |
| `password-plain` | A `Password:` prompt ended by GA, with the echo left on, as some MUDs ask: Telnetica hides the next line all the same. The server says how many characters it got. |
| `prompt` | Two prompts without a line break: `HP 100> ` ended by GA, then `Mana 50> ` ended by EOR. |
| `flood [lines]` | Numbered lines with some colour, 20000 by default and at most 1000000. Useful for scrolling and scrollback limits. |
| `disconnect` | Five lines, then half a sentence with no line end, then the server closes the connection. |
| `telnet` | Unusual negotiation: asks for terminal type, GMCP and window size, sends a NOP and a GMCP message, a subnegotiation that never ends, and an unknown command, with text in between. Then it reports whether the client accepted or refused each option. Telnetica accepts terminal type and window size, and refuses GMCP. |
| `telnet-options [charsets]` | Asks for window size, terminal type, character set and end of record, then reports what it got: the window size and how many times the client has sent it, the first four terminal type names, the client's answer to a character set request offering *charsets* (names separated by spaces, `UTF-8` when none) and whether end of record was accepted. When the client accepts a character set, sample lines in it follow, as `encodings` sends them. Run it again after resizing the window to see the new size. |
| `encodings` | The list of encodings by name. |
| `encodings <id>` | Sample lines in English, Spanish, French, German, Polish, Russian, Greek, Turkish, Chinese, Japanese and Korean, plus box drawing characters, sent in that encoding. Set the client to the same encoding first. Characters the encoding cannot hold arrive as `?`. |
| `compress` | Turns compression from the server on (MCCP2), sends a page of numbered lines, ends the compressed stream and sends a line in plain text, all at once, so the client has to cut one piece of data three ways. The plain line says how many bytes the page took compressed. |
| `compress split` | The same, sent a few bytes at a time, so the start and the compressed stream arrive in many pieces. |
| `compress broken` | Turns compression on and then sends bytes that are not compressed at all: the client must close the connection and say why. |
| `compress-input` | Asks the client to compress what it sends (MCCP3), then waits for a line and echoes it, with how many bytes your input took compressed and plain so far. Compression stays on for the rest of the connection; every scenario keeps working. |
| `say <text>` | `You say: ` and the text, sent back exactly as it arrived. Useful to check the client encodes what you type in the expected encoding. |
| `help` | The list of scenarios again. |
| `quit` | `Bye.`, then the server closes the connection. |

An empty line gets a new prompt. Anything else gets `Unknown command`.
