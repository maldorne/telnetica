---
title: Themes
section: Guide
nav_order: 2
---
A theme sets the colours of the whole window: the game output, the input line and the command palette while you play. The start screen keeps the system's colours, light or dark as the system is. It also sets the 16 ANSI colours that MUDs use for coloured text. Choose a theme from View > Theme, from the command palette, or from the Appearance tab in [Settings](/guide/settings.html).

On the first launch, Telnetica picks Night if the system is in dark mode and Paper if it is in light mode. After that the theme stays the same whatever the system's appearance, until you choose another one. While you play, the window's title bar and the native controls follow the theme: light themes get light controls, dark themes get dark ones.

## The six themes

The same moment of play in each theme. Select a picture to see it at full size.

<div class="themes">
<figure><a href="/static/screenshots/theme-night.png"><img src="/static/screenshots/theme-night.png" width="720" height="440" loading="lazy" alt="The Night theme: cream text on dark brown, amber title and status dot, showing a room, a tell, a guild channel, a fight and a prompt"></a><figcaption><strong>Night</strong> Warm cream text on a dark brown background, with an amber accent. <span class="bold-note">Bold text: brighter colour and heavier weight</span></figcaption></figure>
<figure><a href="/static/screenshots/theme-paper.png"><img src="/static/screenshots/theme-paper.png" width="720" height="440" loading="lazy" alt="The Paper theme: dark brown text on warm off-white, showing a room, a tell, a guild channel, a fight and a prompt"></a><figcaption><strong>Paper</strong> Dark brown text on a warm off-white background. <span class="bold-note">Bold text: heavier weight</span></figcaption></figure>
<figure><a href="/static/screenshots/theme-sepia.png"><img src="/static/screenshots/theme-sepia.png" width="720" height="440" loading="lazy" alt="The Sepia theme: brown text on parchment, showing a room, a tell, a guild channel, a fight and a prompt"></a><figcaption><strong>Sepia</strong> Brown text on a parchment background, a little darker than Paper. <span class="bold-note">Bold text: heavier weight</span></figcaption></figure>
<figure><a href="/static/screenshots/theme-newsprint.png"><img src="/static/screenshots/theme-newsprint.png" width="720" height="440" loading="lazy" alt="The Newsprint theme: near-black text on cool grey, blue accent, showing a room, a tell, a guild channel, a fight and a prompt"></a><figcaption><strong>Newsprint</strong> Near-black text on a cool grey background, with a blue accent. <span class="bold-note">Bold text: heavier weight</span></figcaption></figure>
<figure><a href="/static/screenshots/theme-classic-vga.png"><img src="/static/screenshots/theme-classic-vga.png" width="720" height="440" loading="lazy" alt="The Classic VGA theme: grey text on black in the PC text-screen colours, showing a room, a tell, a guild channel, a fight and a prompt"></a><figcaption><strong>Classic VGA</strong> Grey text on black, with the 16 colours of the PC text screen. <span class="bold-note">Bold text: brighter colour</span></figcaption></figure>
<figure><a href="/static/screenshots/theme-phosphor.png"><img src="/static/screenshots/theme-phosphor.png" width="720" height="440" loading="lazy" alt="The Phosphor theme: shades of green on black-green, showing a room, a tell, a guild channel, a fight and a prompt"></a><figcaption><strong>Phosphor</strong> Green text on a black-green background, like a monochrome monitor. Every ANSI colour is a shade of green. <span class="bold-note">Bold text: brighter colour and heavier weight</span></figcaption></figure>
</div>

## Bold text

MUDs mark text as bold in two ways that old terminals treated as one. Each theme decides how bold text is drawn:

- **Brighter colour**: the eight basic colours switch to their bright variants. In Classic VGA, bold text in the default colour turns bright white, as on the VGA text screen.
- **Heavier weight**: the text is drawn in the font's bold weight and keeps its colour.

Night and Phosphor do both. In your own themes, the "Draw bold text in bright colours" option chooses between heavier weight alone and both.

## Your own themes

The built-in themes cannot be changed, but any of them can be the start of one of your own. In the Appearance tab of [Settings](/guide/settings.html), choose a theme and press **Duplicate…**. The theme editor opens with a copy of its colours, called "Night copy" or the like. Nothing is created until you press Save; then the new theme is chosen.

Your themes are listed after the built-in ones, in View > Theme, in the command palette and in Settings. Select one of yours in Settings to use **Edit…**, which opens it in the editor, and **Delete**, which asks first. If you delete the theme in use, Telnetica goes back to Night or Paper, as on the first launch.

![The theme editor: a name, a dark or light base, colour wells for the background, foreground, accent, selection and the 16 ANSI colours with their contrast, and a preview](/static/screenshots/theme-editor.png)

The editor has:

- **Name**: shown in the lists. It must not be the name of a built-in theme or of another of yours.
- **Base**: dark or light. It sets the appearance of the window's title bar and controls, and which way increased contrast pushes the colours.
- **Colours**: the background, the foreground (the text), the accent (the prompt mark, the cursor and the connected dot) and the selection. Each one is a colour well: select it to open the system's colour picker. The colour of system lines and of the commands you send is made from the foreground, a little fainter but always readable.
- **ANSI colours**: the eight normal colours and their bright variants, each under its name.
- **Draw bold text in bright colours**: see [Bold text](#bold-text).

Under each text colour is its contrast against the background, as defined by WCAG 2.2 (from 1:1 to 21:1). Under 4.5:1 a warning sign appears beside the number, and the line under the colours names every colour that is hard to read. With VoiceOver, each well says its colour's name and its contrast, and whether it is low. ANSI black on a dark base is not flagged, since MUDs use it as a background.

The preview at the bottom is drawn the same way as the game output, and changes as soon as you change a colour. Save writes the theme, and if it is the theme in use, the window changes at once. Cancel or Escape leaves everything as it was.

Each theme is a TOML file in the `themes` folder of the configuration folder (see [Settings](/guide/settings.html)): `name`, `base` (`"dark"` or `"light"`), `background`, `foreground`, `accent`, `selection` and `bold_as_bright`, and an `[ansi]` table with `black` to `white` and `bright_black` to `bright_white`. Colours are written `"#RRGGBB"`. A file with a missing or wrong colour, or with the name of another theme, is left out, and Telnetica says which file and line when it starts.

## A theme for each MUD

A saved MUD can have a theme of its own. Select it on the start screen, click Edit…, choose one under **Theme**, then Save. New Connection has the same Theme field. "Default" means the theme chosen in Settings.

While you are connected to that MUD, the window uses its theme. When the session ends, or you connect to another MUD, the window goes back to the theme chosen in Settings, or takes the other MUD's own. Choosing a theme while connected (in View > Theme, the command palette or Settings) changes the theme chosen in Settings, as always, and the window shows it for the rest of the session; the MUD keeps its own theme for the next time.

## Increased contrast

Every theme has an increased-contrast variant. It pushes the background and the text further apart, raises the text colours to a contrast of at least 7:1 against the background, and makes the selection, the separator and the new-lines notice stronger. Hues are kept. ANSI black on a dark theme is left as it is, since MUDs mostly use it as a background.

Without increased contrast, the text colours reach at least 4.5:1. The exceptions are ANSI black on the dark themes and Classic VGA, which keeps the exact PC palette: its dark blue, dark red and a few other colours are harder to read on black.

On macOS, increased contrast follows the system setting (System Settings > Accessibility > Display > Increase contrast) and changes as soon as you change it there.

You can also set it for Telnetica alone:

- Choose View > Increase Contrast, or "Increase contrast" or "Normal contrast" in the command palette.
- Or use the "Increase contrast" checkbox in the Appearance tab of Settings.

From then on, Telnetica keeps its own choice. The note under the checkbox changes from "Follows the macOS setting" to "Set for Telnetica", and a "Use System Setting" button appears to follow the system again.

On Windows and Linux, Telnetica does not read the system's contrast setting yet, so increased contrast is on only when you turn it on.

## Font and size

The game output and the input line use a monospaced font. By default this is SF Mono on macOS, Cascadia Mono on Windows and DejaVu Sans Mono on Linux. Choose another one under "Font" in the Appearance tab of Settings. The list shows only fixed-width fonts. If the chosen font cannot be loaded, the default one is used.

Change the size with:

- View > Bigger (Cmd+=) and View > Smaller (Cmd+-), which step through 9, 10, 11, 12, 13, 14, 15, 16, 18, 20, 22, 24, 28 and 32 points.
- View > Actual Size (Cmd+0), which goes back to 13 points.
- "Size" in the Appearance tab of Settings, which accepts any size from 9 to 32 points.

On Windows and Linux, use Ctrl instead of Cmd.

## Blinking text

Some MUDs mark text as blinking. Telnetica turns it off and on about once a second while it is on screen. Blinking text stays visible while it is selected.

When macOS is set to reduce motion (System Settings > Accessibility > Display > Reduce motion), blinking text stays on and does not blink. The same setting turns off the fade-in of the command palette.
