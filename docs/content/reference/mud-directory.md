---
title: MUD directory format
section: Reference
nav_order: 4
---
The [MUD directory](/guide/connecting.html#the-mud-directory) that Telnetica offers under "Browse Directory…" is a single JSON file, `muds.json`, at the root of the public repository [maldorne/mud-directory](https://github.com/maldorne/mud-directory). Telnetica reads it from:

```
https://raw.githubusercontent.com/maldorne/mud-directory/main/muds.json
```

This page describes version 1 of the format, for whoever adds a MUD to it. Any other client is welcome to read the same file.

## The document

The file is a JSON object (UTF-8) with two members:

| Member | Type | Required | Meaning |
| --- | --- | --- | --- |
| `schema` | integer | yes | The version of this format: `1`. |
| `muds` | array of objects | yes | One object per MUD, in any order. Telnetica sorts them by name. |

A document with no `schema`, a `schema` that is not an integer, or no `muds` array is not read at all. A `schema` greater than 1 means a later format: Telnetica versions that only know version 1 say they need to be updated, and do not guess. Later versions of the format may add members; version 1 readers ignore members they do not know, at the top and in each MUD.

## A MUD

| Field | Type | Required | Meaning |
| --- | --- | --- | --- |
| `name` | string | yes | The MUD's name, as players know it. Up to 80 characters, no control characters. Names are unique in the directory, ignoring case and accents. |
| `host` | string | yes | Host name or IP address for plain telnet, without a scheme, user name or path: `mud.example.org`, `203.0.113.7`, `2001:db8::7`. |
| `port` | integer | yes | Telnet port, 1 to 65535. |
| `tls_port` | integer | no | Port for telnet inside TLS on the same host, 1 to 65535. |
| `wss_url` | string | no | WebSocket address of the MUD's web client, if it carries the plain telnet stream: `wss://host[:port][/path]`. Only `wss://`, never `ws://`. |
| `encoding` | string | no | The character encoding the MUD uses, by any of its names in the [encodings table](/reference/encodings.html) (`utf-8`, `iso-8859-1`, `latin1`, `cp437`, `big5`…). Leave it out for UTF-8 or when unsure: the player's default is used. |
| `language` | string | no | The main language of the game, as a [BCP 47](https://www.rfc-editor.org/info/bcp47) tag: `en`, `es`, `pt-BR`, `zh-Hant`. |
| `website` | string | no | The MUD's web page, an `https://` (or `http://`) address. |
| `description` | string | no | What the game is, in plain text, in one or two sentences. No HTML or Markdown. Line breaks and runs of spaces become one space; anything past 500 characters is cut. |
| `tags` | array of strings | no | A few words players search for: genre (`fantasy`, `sci-fi`, `horror`), style (`roleplay`, `pk`, `hack and slash`), audience (`newbie friendly`, `accessible`). Lower case is customary. Duplicates (ignoring case and accents) and empty ones are dropped. |

An entry is left out of the list when it is not an object, or when `name`, `host` or `port` is missing or not valid, or when its name repeats an earlier entry's. An optional field that is not valid (a `tls_port` of 0, an `encoding` Telnetica does not know, a `website` that is not a web address…) is dropped and the rest of the entry is kept. Telnetica writes each entry or field it left out to its debug log (Help > Show Debug Log), with the entry's position counted from 0, so authors can check a change.

## How Telnetica connects

"Add to Saved MUDs" and "Connect" use the best way the entry offers that the player's copy of Telnetica supports:

1. `wss_url`: WebSocket over TLS, to that address.
2. else `tls_port`: telnet over TLS, to `host` on that port.
3. else plain telnet, to `host` and `port`.

Certificates are checked as for any [TLS connection](/guide/connecting.html#certificates), including trust on first use for a MUD that signs its own.

## Example

```json
{
  "schema": 1,
  "muds": [
    {
      "name": "Ashen Keep",
      "host": "ashen.example.net",
      "port": 4000,
      "tls_port": 4443,
      "encoding": "utf-8",
      "language": "en",
      "website": "https://ashen.example.net/",
      "description": "Gothic horror in a besieged fortress. Permadeath for the brave.",
      "tags": ["horror", "roleplay", "permadeath"]
    },
    {
      "name": "Cuentos del Norte",
      "host": "norte.example.org",
      "port": 5000,
      "encoding": "iso-8859-1",
      "language": "es",
      "description": "Fantasía épica en español, con clanes y misiones.",
      "tags": ["fantasy"]
    }
  ]
}
```

The smallest valid entry is `{"name": "Minimal", "host": "mud.example.org", "port": 4000}`.

## Fetching

Telnetica fetches the file only when the player opens the directory, never at start, and at most once a day: a copy, with the time it was fetched, is kept as `muds-directory.json` in the [data folder](/getting-started.html#where-settings-live). The fetch uses HTTPS with the certificate verified against the system's trusted authorities (no trust on first use here), follows at most 3 redirects, all to `https://`, gives up after 10 seconds, and refuses a file larger than 2 MB. When the file cannot be fetched, the copy is shown with its date. While the repository has no `muds.json` (the server answers 404), the browser says the directory has not been published yet.
