---
title: Telnet options
section: Reference
nav_order: 2
---
The telnet options Telnetica supports, and what it does with each. It accepts them when the server asks and never asks for one itself. Every other option is refused.

## Echo

[RFC 857](https://www.rfc-editor.org/rfc/rfc857). When the server says it will echo (WILL ECHO), it is usually asking for a password. Telnetica stops showing what you type, and sends the line whole, without splitting it at `;`. Local echo comes back when the server turns echo off.

## Suppress go-ahead

[RFC 858](https://www.rfc-editor.org/rfc/rfc858). Accepted in both directions.

## End of record (EOR)

[RFC 885](https://www.rfc-editor.org/rfc/rfc885). Accepted when the server offers it. An EOR from the server, like a GA, marks the text before it as a prompt, so it is shown at once even without a line end.

## Window size (NAWS)

[RFC 1073](https://www.rfc-editor.org/rfc/rfc1073). When the server asks, Telnetica tells it how many columns and rows of text fit in the output, in character cells. It tells it again whenever that changes, when you resize the window or change the font size, once the size has held for a fifth of a second.

## Terminal type (TTYPE) and MTTS

[RFC 1091](https://www.rfc-editor.org/rfc/rfc1091), with the [Mud Terminal Type Standard](https://tintin.mudhalla.net/protocols/mtts/). Each time the server asks for the terminal type, Telnetica gives the next name in this list, and repeats the last one from then on, so the server can tell the list has ended:

1. `TELNETICA`, the client's name.
2. `XTERM-TRUECOLOR`, the terminal it behaves like.
3. `MTTS` and a number that adds up what the client can do:

| Value | Meaning | Sent |
|---|---|---|
| 1 | ANSI colour | Always |
| 4 | UTF-8 | When the connection's encoding is UTF-8 |
| 8 | 256 colours | Always |
| 64 | Screen reader | When the system's screen reader is running at connection time |
| 256 | Truecolour | Always |

So a UTF-8 connection without a screen reader sends `MTTS 269`.

## Character set (CHARSET)

[RFC 2066](https://www.rfc-editor.org/rfc/rfc2066). When the server offers a list of character sets, Telnetica takes the first one it knows, by any of the names in [Encodings](/reference/encodings.html), and from then on decodes the text and encodes your commands in it. The output says so with a line such as "The server changed the encoding to Unicode (UTF-8)." and the title bar shows the new encoding. When it knows none of them it says so to the server and keeps its encoding. The encoding chosen in the connection form is where each connection starts; the server's choice lasts until you disconnect. Translation tables, the optional part of the RFC, are not supported.

## Compression (MCCP2 and MCCP3)

The [Mud Client Compression Protocol](https://tintin.mudhalla.net/protocols/mccp/), versions 2 and 3, both accepted when the server offers them.

- **MCCP2** compresses what the server sends. Once the server starts it, Telnetica inflates the text before reading it; when the server ends the compressed stream, plain text follows as before. If the compressed stream arrives damaged, Telnetica cannot read anything after it, so it closes the connection and says "The compressed stream from the server was corrupted."
- **MCCP3** compresses what Telnetica sends. Once accepted, every command you type goes out compressed until you disconnect.

On a long session either one cuts the bytes on the wire to a fraction. At disconnect the debug log (Help > Show Debug Log) records how much each one saved.

## Every option Telnetica knows

The table lists the options Telnetica knows by name and what it does when the server asks for each.

<!-- generated:telnet-options -->
