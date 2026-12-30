---
title: Telnet
section: Reference
nav_order: 1
---
Telnetica speaks plain telnet over TCP. Option negotiation follows RFC 1143, so a server that asks for the same option twice does not cause a loop. Telnetica never asks for an option itself: it answers what the server asks, accepts the options listed in [Telnet options](/reference/telnet-options.html) and refuses every other one. Subnegotiations for options it does not support are read and ignored.

A GA (go ahead) or EOR (end of record) from the server marks the text before it as a prompt.

## Specifications

- [RFC 854](https://www.rfc-editor.org/rfc/rfc854): Telnet protocol specification.
- [RFC 855](https://www.rfc-editor.org/rfc/rfc855): Telnet option specifications.
- [RFC 1143](https://www.rfc-editor.org/rfc/rfc1143): The Q method of implementing telnet option negotiation.
