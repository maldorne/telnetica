---
title: Settings
section: Guide
nav_order: 4
---
Open the Settings window with Cmd+, (Ctrl+, on Windows and Linux), from the application menu on macOS, or with "Settings" in the command palette. It has five tabs: General, Appearance, Connections, Agents and Accessibility.

Each change takes effect at once and is saved straight away. If the settings file cannot be written, the tab shows "Could not save settings."

![The General tab of the Settings window, with Language, Default encoding, Scrollback, Show sent commands in the output, Log every session and Check for updates at startup](/static/screenshots/settings.png)

## General

**Language:** the language of Telnetica's menus and messages. Choose "System default", "English" or "Español". The note under it says "Applies after restarting Telnetica".

**Default encoding:** the encoding the connection form starts with when there is no previous connection to fill it in from. Each saved MUD keeps its own encoding, set on the [connection form](/guide/connecting.html). See [Encodings](/reference/encodings.html) for the list. The default is "Unicode (UTF-8)".

**Scrollback:** how many lines of game output Telnetica keeps, from 1,000 to 200,000. The default is 20,000. The arrows change it by 1,000. A typed number takes effect when you press Enter or leave the field; a value outside the range is brought within it. Lowering it drops the oldest lines at once.

**Show sent commands in the output:** shows each command you send in the game output, in a dimmed colour. It is on by default. Commands typed in password mode are never shown. The note under it says "Applies to the next connection". When it is on, [session logs](/guide/logging.html) include the commands too.

**Logging:** the "Log every session" checkbox. When it is on, each connection from the next one on is saved to a plain text file. The note under it says "Plain text files in the logs folder", and its "Show Folder" button opens that folder. It is off by default. See [Logging](/guide/logging.html).

**Updates:** the "Check for updates at startup" checkbox. It is on by default. The note under it says "Asks GitHub once a day whether a newer version is out". See [Updates](#updates).

## Appearance

**Theme:** one of the six built-in themes or one of your own, listed after them. Under it, **Duplicate…** starts a theme of your own from the chosen one, and **Edit…** and **Delete** work on your own themes. See [Themes](/guide/themes.html).

**Font:** the font of the game output and the input line. The first entry is "Default (SF Mono)" on macOS, "Default (Cascadia Mono)" on Windows and "Default (DejaVu Sans Mono)" on Linux. The rest of the list shows the fixed-width fonts installed on your computer.

**Size:** the font size, from 9 to 32 points. The default is 13. View > Bigger, Smaller and Actual Size change the same setting.

**Contrast:** the "Increase contrast" checkbox. The note under it says "Follows the macOS setting" while Telnetica follows the system ("Follows the system setting" on Windows and Linux). Once you change the checkbox here or with View > Increase Contrast, the note says "Set for Telnetica" and a "Use System Setting" button appears. Click it to follow the system again.

Below the controls, a preview shows a few lines of sample game text, a prompt and an echoed command in the chosen theme, font, size and contrast.

## Connections

**Trusted certificates:** the TLS and wss servers whose certificate you trusted the first time you connected (see [Certificates](/guide/connecting.html#certificates)), one per host and port, with the date you trusted it and the start of its key's fingerprint. "None yet" shows while the list is empty. The note under it says "Certificates you trusted the first time you connected. Remove one to be asked again".

**Remove:** forgets the selected certificate (the Delete key does the same in the list). The next connection to that server asks again. This is how you accept a server's new key after Telnetica refused to connect because it changed. Certificates the system's authorities vouch for never appear here.

## Agents

Lets AI agents, such as Claude Code, use Telnetica through the Model Context Protocol. See [AI agents (MCP)](/guide/ai-agents.html) for how to set one up and what it may do.

**AI agents:** the "Let AI agents use Telnetica" checkbox. It is off by default. The first time you check it, Telnetica warns that many MUDs forbid automated play and asks you to confirm with **Turn On**. The note under it says "Agents on this computer that have the token can connect, send commands and read the output, in this window. They never see passwords".

**Port:** where the agents' server listens, on this computer only, from 1024 to 65535. The default is 5155. Beside it, "Listening on this computer only" while the server runs, "Off" while agents are off, or why it could not start, for example "Port 5155 is in use by another program. Choose another one."

**Address:** the address to give an agent, `http://127.0.0.1:5155/mcp` with the default port.

**Token:** the secret every request must carry. **Copy** puts it on the clipboard; **Regenerate…** makes a new one, after asking, and agents set up with the old one are refused from then on.

**Claude Code:** the command that sets up Claude Code with this address and token, with **Copy**. The note under it says what other clients need: "Other clients: the address, with the header Authorization: Bearer and the token".

## Accessibility

**VoiceOver:** the "Announce new lines with VoiceOver" checkbox. When it is on and VoiceOver is running, new game text is read aloud as it arrives. The note under it says "New game text is read aloud as it arrives". It is on by default.

On Windows and Linux the label is "Screen reader:" and the checkbox reads "Announce new lines with the screen reader". It has no effect there yet. See [Accessibility](/guide/accessibility.html).

## Updates

Telnetica tells you when a newer release is published. It only tells you: downloading and installing it is up to you.

![The Software Update window: "Telnetica 0.2.0 is available — you have 0.1.1.", the release notes, and the buttons Skip This Version, Remind Me Later and Download](/static/screenshots/software-update.png)

**At start:** while "Check for updates at startup" is on, Telnetica checks in the background when it starts, at most once a day. If a newer release is out, a "Software Update" window says "Telnetica *new version* is available — you have *your version*.", with the release notes and three buttons: **Download** opens the release's page on GitHub in your browser, **Remind Me Later** (or Escape) closes the window until the next check, and **Skip This Version** stops announcing that release at start (a later one is announced again). The window waits until no dialog is open. When there is nothing new, or the check fails (for example offline), nothing is shown; a failed check is tried again at the next start.

**When you ask:** choose Check for Updates… in the application menu on macOS (in the Help menu on Windows and Linux), or "Check for Updates" in the [command palette](/guide/keyboard.html#command-palette). It always answers: the same window when there is a newer release, even one you skipped; "You're up to date" otherwise; or "Could not check for updates" with the reason.

**What is sent:** a single HTTPS request to `api.github.com`, for the list of Telnetica's releases (`/repos/maldorne/telnetica/releases`), with the certificate verified against the system's trusted authorities. GitHub sees your IP address, as with any visit to a web page. Nothing else is sent: no identifier, no settings, nothing about your MUDs. Pre-releases count as releases while Telnetica is in early development.

**Turning it off:** uncheck "Check for updates at startup". Setting the environment variable `TELNETICA_NO_UPDATE_CHECK` (to any value) turns off every check, the menu item's included. When the last check happened, and the release you skipped, are kept in `update-check.toml` in Telnetica's [data folder](/getting-started.html#where-settings-live).

## Where settings are kept

Settings are stored in a file named `settings.toml` in Telnetica's configuration folder, next to the `muds` folder that holds the saved MUDs, the `themes` folder that holds your own themes, and `known_hosts.toml`, which holds the trusted certificates. If the file cannot be read when Telnetica starts, the connection form shows why, for example "Could not read *file*, line 4: the file is not valid TOML", and the defaults are used. A setting with a value of the wrong type is ignored and reported, for example "*name* must be true or false, so it was ignored".
