---
title: AI agents (MCP)
section: Guide
nav_order: 8
---
Telnetica can let an AI agent, such as Claude Code, play in its window: connect to a MUD, send commands and read what the MUD sends back. It does this through a small server inside the app that speaks the [Model Context Protocol](https://modelcontextprotocol.io) (MCP). It is off by default.

<aside class="quick">

**Quick reference**

- **Turn it on**: Settings > Agents > "Let AI agents use Telnetica"
- **Address**: `http://127.0.0.1:5155/mcp`, on this computer only
- **Token**: in the same tab, with Copy and Regenerate…
- **While an agent is present**: "Agent" at the right of the title bar

</aside>

![Telnetica connected to the test MUD by an AI agent: the agent's commands "room" and "say Hello from an AI agent." in the output, and the "Agent" mark at the right end of the title bar](/static/screenshots/agents.png)

## Before you start: the MUD's rules

Many MUDs forbid automated play: bots, scripts or programs that play for you. Read the rules of each MUD before you let an agent play there. Breaking them can get your characters banned. The first time you turn agents on, Telnetica asks you to confirm that you have read this warning.

## Turning it on

1. Open [Settings](/guide/settings.html) and choose the Agents tab.
2. Check **Let AI agents use Telnetica** and confirm with **Turn On**.
3. Copy the command under **Claude Code** (or the address and the token, for another client) and set up your agent with it.

![The Agents tab of the Settings window: the "Let AI agents use Telnetica" checkbox, the port, the address, the token with Copy and Regenerate…, and the command for Claude Code](/static/screenshots/agent-settings.png)

The server listens on port 5155 of 127.0.0.1, so only programs on your own computer can reach it. If another program uses that port, the tab says "Port 5155 is in use by another program. Choose another one."; change the port and set your agent up again with the new address.

## Setting up Claude Code

Copy the command from the tab and run it in a terminal. It looks like this, with your token in place of `<token>`:

```sh
claude mcp add --transport http telnetica http://127.0.0.1:5155/mcp --header "Authorization: Bearer <token>"
```

Then ask Claude Code, for example, to "connect to Test MUD in Telnetica and look around".

## Other clients

Any MCP client that supports the Streamable HTTP transport works. It needs:

- **Address**: `http://127.0.0.1:5155/mcp` (or the port you chose).
- **Header**: `Authorization: Bearer <token>`, with the token from the tab.

A client that takes a JSON configuration usually wants something like:

```json
{
  "mcpServers": {
    "telnetica": {
      "type": "http",
      "url": "http://127.0.0.1:5155/mcp",
      "headers": { "Authorization": "Bearer <token>" }
    }
  }
}
```

Telnetica answers each request with a single JSON reply; it does not open event streams (Server-Sent Events). It accepts the protocol versions 2025-06-18 and 2025-03-26.

## What an agent can do

| Tool | What it does |
|---|---|
| `status` | The state of the session: disconnected, connecting or connected; the MUD, host, port, connection type and encoding; whether the MUD is asking for a password; why the last connection ended. |
| `list_muds` | Your saved MUDs, with the names of their characters. |
| `connect` | Connects to a saved MUD by name (with one of its characters, which [logs in by itself](/guide/characters.html)) or to a host and port. Waits until the connection is made or fails and returns the MUD's first lines. It will not drop a session that is live unless the agent asks for that with `replace`. |
| `disconnect` | Disconnects. |
| `send` | Sends one command, as if you typed it, and returns the lines that arrive after it: until a regular expression (`wait_for`) matches one (in its first 1024 bytes), or until a time limit (`timeout_ms`, at most 30 seconds). |
| `read_output` | The last lines of the output, up to 500, as plain text. |

The agent drives the same session the window shows. Everything it does appears there: "An AI agent asked to connect." when it connects, then the usual connection messages, and its commands like yours (when "Show sent commands in the output" is on). You can type at the same time.

## Safety rules

- **Only this computer.** The server listens on 127.0.0.1, never on your network. Requests from web pages are refused, so a site you visit cannot use it.
- **A token.** Every request needs the token. Regenerate… in the tab makes a new one; agents set up with the old one are refused until they get it. The token is kept in your [system's password store](/guide/characters.html#where-passwords-are-kept), or, on a Linux without one, in a file only you can read, `agent-token` in Telnetica's configuration folder.
- **No passwords.** An agent never sees a password: what you type with the echo off is never in the output it reads, and a password sent by auto-login neither. While the MUD asks for a password, `send` is refused and tells the agent to let you type it, or to connect with a saved character that logs in by itself.
- **Limits.** At most 10 commands a second, 2,000 bytes per command, one command at a time (no line breaks), and replies of at most 64 KB.
- **Visible.** While an agent has made a request in the last minute, the title bar shows "Agent" at its right end; point at it for a note on what it means. Screen readers hear "An AI agent is using Telnetica" when it appears. On Windows and Linux, where the system draws the title bar, the window title ends with "AI agent".
- **Logged.** The debug log (Help > Show Debug Log) records each tool an agent calls, by name, never what it sends.

Turn agents off in the Agents tab at any time; the server stops at once.
