---
title: Characters and auto-login
section: Guide
nav_order: 7
---
A saved MUD can keep the characters you play on it. Pick one on the start screen, connect, and Telnetica types the name and the password for you when the MUD asks for them. Passwords are kept in your system's password store, never in Telnetica's files.

<aside class="quick">

**Quick reference**

- **Connect as**: the start screen's Connect button, with an arrow to choose the character
- **Characters…**: add, rename and remove characters, set their passwords
- **Connection > Characters…**: the same, for the MUD you are playing
- **Auto-login**: the name at the first prompt, the password at the next

</aside>

![The Characters sheet of a saved MUD: the list of characters on the left with Add and Remove under it, and the selected character's name, password, the note on where passwords are kept and the "Log in automatically" checkbox on the right](/static/screenshots/characters.png)

## Choosing a character

When a saved MUD with characters is selected on the [start screen](/guide/connecting.html#the-start-screen), its Connect button reads "Connect as *name*". The arrow attached to the button opens a menu with the MUD's characters and "No character"; picking one changes the button, and clicking the button connects. If the character logs in automatically, Telnetica logs in with it. "No character" connects as before, and you type the name and password yourself.

Each MUD offers the character you last connected with on it, or else its first character. Connection > Connect To, and "Connect to *name*" in the [command palette](/guide/keyboard.html#command-palette), use the same character the start screen would offer. Reconnect logs in again with the same character.

## The Characters sheet

Click **Characters…** in the MUD's [Edit MUD sheet](/guide/connecting.html#new-connection-and-edit-mud), choose Connection > Characters…, or "Characters on *name*" in the command palette. While the start screen shows, the sheet is for the MUD selected in it, and the character selected when you click Save becomes the one the Connect button offers; while you play, for the MUD you last connected to.

- **Add** puts a new character in the list and the cursor in its Name field.
- **Remove**, or Delete (Backspace on a Mac keyboard) in the list, takes the selected character out.
- **Name**: the name the MUD knows the character by, sent exactly as typed. Names must be unique on each MUD, ignoring case and accents.
- **Password**: a secure field. A password already saved is never shown: the field reads "Password saved". Type a new one to replace it, or click **Forget** to delete it. A character without a password logs in with its name only, and you type the password.
- **Log in automatically**: on for new characters. Turn it off to keep a character in the list without Telnetica typing anything for it.

Nothing changes until you click **Save**; Cancel, or Escape, leaves everything as it was. Renaming a character keeps its password; removing it deletes it. Deleting a saved MUD deletes its characters' passwords too, once the deletion can no longer be undone (when you delete another MUD, or close the window).

The sheet can say:

- "Enter a name for every character."
- "There is already a character called *name*."
- "Enter a name without line breaks or tabs."
- "Could not save the characters."
- "The characters were saved, but the password of *name* could not be stored." (the password store refused it)

## Where passwords are kept

| System | Store | Entry |
|---|---|---|
| macOS | Your login keychain (Keychain Access, or the Passwords app) | A password named "Telnetica (*mud*/*character*)", service `org.maldorne.telnetica`, account *mud*/*character* |
| Windows | Credential Manager, Windows Credentials | A generic credential `telnetica:`*mud*/*character* |
| Linux | The Secret Service (GNOME Keyring, KWallet) through libsecret | A password labelled "Telnetica (*mud*/*character*)", schema `org.maldorne.telnetica.Password` |

*mud* is the name of the MUD's file in the `muds` folder (without `.toml`), which never changes, even when the MUD is renamed. The MUD's file only lists the characters' names and whether they log in automatically.

On macOS, Telnetica's builds are not yet signed with a developer certificate: after an update, macOS may ask whether Telnetica may use its keychain item the first time it reads a password. Choose "Always Allow" to stop it asking until the next update. Listing the characters and telling whether a password is saved never asks.

On Linux, Telnetica needs a running Secret Service. Without one, saving a password fails and auto-login sends the name only. A Telnetica built without libsecret says "No keyring found: characters log in with their name only" in the sheet, and its password field is disabled.

## How auto-login works

After connecting with a character that logs in automatically:

1. At the first prompt, Telnetica sends the character's name, as if you had typed it.
2. At the next prompt, it sends the password, if the MUD has turned its echo off (as MUDs do to hide a password) or the prompt has the word "password", "contraseña" or "clave" in it, in any case, with or without accents.

A prompt is a line the MUD ends with GA or EOR, or text without a line end that stays unchanged for half a second.

Each step happens once. Auto-login stops, and leaves the rest to you, when anything else happens: a second name prompt (the MUD did not know the name), a question before the password, a password asked for before any name, a disconnect, or you typing something first. Nothing is typed for you after that.

The password is sent like one typed in [password mode](/guide/playing.html#password-mode): whole, never shown in the output, never stored in the command history, never written to the [session log](/guide/logging.html) or the debug log. If the MUD did not turn its echo off, the output shows dots in its place.

## Passwords asked for with the echo on

Some MUDs ask for the password without telling the client to hide what you type. When a prompt has the word "password", "contraseña" or "clave" in it and the echo is still on, Telnetica treats the next line you type as a password all the same: the input line switches to password mode, the line is kept out of the history and the session log, and the output shows dots in its place. This always happens; there is no setting for it.

The input line returns to normal once that line is sent, when another prompt arrives, or when the connection ends. If a prompt only mentions a password in passing ("Type password to change your password"), the next line is hidden too; it is still sent as typed.
