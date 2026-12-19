---
title: Telnet
section: Reference
nav_order: 1
---
Telnetica speaks plain telnet over TCP. Option negotiation follows RFC 1143, so a server that asks for the same option twice does not cause a loop. In Phase 1 the client accepts only three requests and refuses every other option:

- **Echo from the server.** When the server says it will echo (WILL ECHO), it is usually asking for a password. Telnetica stops showing what you type, and sends the line whole, without splitting it at `;`. Local echo comes back when the server turns echo off.
- **Suppress go-ahead**, in both directions.

Telnetica never asks for an option itself. Subnegotiations are read and ignored. A GA (go ahead) or EOR (end of record) from the server marks the text before it as a prompt.

The table lists the options Telnetica knows by name and what it does when the server asks for each.

<!-- generated:telnet-options -->

## Specifications

- [RFC 854](https://www.rfc-editor.org/rfc/rfc854): Telnet protocol specification.
- [RFC 855](https://www.rfc-editor.org/rfc/rfc855): Telnet option specifications.
- [RFC 1143](https://www.rfc-editor.org/rfc/rfc1143): The Q method of implementing telnet option negotiation.
