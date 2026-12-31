---
title: Accessibility
section: Guide
nav_order: 5
---
Telnetica can be played with a screen reader, with the keyboard alone, and with the display options of macOS. This page describes what works today. Screen reader support is for VoiceOver on macOS; Windows and Linux are not covered yet.

## VoiceOver

The game output is a text element named "Game output". VoiceOver can read it at any time, like any other text on screen. It holds the last 200 lines and is brought up to date at most every 300 milliseconds while text arrives.

New lines are also spoken as they arrive, so you can follow the game without moving the VoiceOver cursor:

- Only text from the MUD is spoken. Commands that Telnetica shows as you send them are not.
- If text arrives faster than VoiceOver can speak, only the most recent 20 lines are kept for speech.
- Telnetica's own messages, such as "Connected." or "Host not found: *host*.", are spoken too.
- This only happens while VoiceOver is running.

To stop new lines from being spoken, turn off "Announce new lines with VoiceOver" in the Accessibility tab of [Settings](/guide/settings.html). The output can still be read with the VoiceOver cursor.

When VoiceOver is running as you connect, Telnetica tells MUDs that ask for the terminal type that a screen reader is in use (the screen reader flag of [MTTS](/reference/telnet-options.html)). A MUD that reads it can adapt what it sends, for example by leaving out maps drawn with characters.

Other things VoiceOver reads:

- The input line is named "Command". In [password mode](/guide/playing.html) it is named "Password".
- The connection status at the top of the window is named "Connection status" and reads the MUD's name, its state ("connected", "connecting" or "disconnected") and the encoding. The window's title has the name and state too, for example "Maldorne, connected", which VoiceOver and the Window menu use.
- The list of saved MUDs and the buttons on the start screen have names: the Connect button reads "Connect as *name*" when it logs in with a character, and the arrow beside it is "Choose Character". The fields of the New Connection and Edit MUD sheets have names too. Errors in the sheets, such as "Enter a port between 1 and 65535.", and notices such as "Deleted *name*. ⌘Z to undo", are spoken when they appear.
- In the [command palette](/guide/keyboard.html), the number of matching commands is spoken as you type, followed by the selected command. Moving through the list speaks each command and its shortcut, for example "Disconnect, Command Shift D".
- In Settings, each control has a name, and "Could not save settings." is spoken if it appears.

## Keyboard only

The input line keeps the focus while you play. The game output never takes the focus, so scrolling or selecting does not pull you away from typing. Page Up and Page Down scroll the output from the input line, and View > Scroll to End jumps back to the newest text.

Every connection command has a shortcut or can be reached from the [command palette](/guide/keyboard.html) (Cmd+Shift+P). On the start screen, Tab moves between the list of saved MUDs and the buttons, in the order they are read. In the list, Enter connects and Delete removes a MUD. Selecting text in the game output still needs the mouse.

While the input line has the focus, the thin line above it takes the theme's accent colour, in place of the system focus ring.

See [Keyboard](/guide/keyboard.html) for every shortcut.

## Contrast

All six [themes](/guide/themes.html) are designed so that text reaches a contrast of at least 4.5:1, with two exceptions: ANSI black on the dark themes, and the exact PC colours of Classic VGA.

With increased contrast, the text colours reach at least 7:1, and the selection, the separator and the new-lines notice are stronger. Telnetica follows the macOS setting (System Settings > Accessibility > Display > Increase contrast) and changes at once when you change it. You can also force it on or off for Telnetica alone with View > Increase Contrast or in the Appearance tab of Settings.

Selected text keeps its colour only when it stays readable on the selection; otherwise it is drawn in the theme's text colour.

The font size goes from 9 to 32 points. Use Cmd+= and Cmd+- to change it, and Cmd+0 to go back to 13 points.

## Reduced motion

When macOS is set to reduce motion (System Settings > Accessibility > Display > Reduce motion):

- Blinking text from the MUD stays on and does not blink.
- The command palette appears at once instead of fading in.

## Not available yet

- **Screen readers on Windows and Linux.** The connection to the system's accessibility interfaces (UI Automation on Windows, ATK on Linux) is not written yet. Screen readers there cannot read the game output, new lines are not announced, and the "Announce new lines with the screen reader" setting has no effect. Menus and standard controls may still be read, as the toolkit provides them.
- **System display options on Windows and Linux.** Telnetica does not read the system's contrast or reduced-motion settings there. Increased contrast can still be turned on by hand.
- **Selecting output with the keyboard.** Text in the game output can only be selected with the mouse.
