# Highlight rules

WinSerial colors keywords in what the device sends. Rules live in one file:

```text
%APPDATA%\WinSerial\highlight.json
```

(`%WINSERIAL_CONFIG_DIR%\highlight.json` when that variable is set, e.g. for a portable setup.)

Without the file, WinSerial uses its built-in `default` rule set (the same keywords and colors as
WinSerial 1.x). The file has the same format as WinSSH's, so rules can be copied between them.

## Quick start

```powershell
winserial --init-rules                     # create a commented starter file
notepad "$env:APPDATA\WinSerial\highlight.json"
winserial --check-rules                    # validate and list rule sets with a color preview
winserial --test-rules "[    1.234567] Kernel panic: link down at 10.0.0.108" --highlight default,kernel
winserial --highlight default,kernel,journal COM5
```

While a session is open, WinSerial checks the file every second. When you save it, the session
shows `[winserial] highlight rules reloaded: N rules` (plus any errors) and uses the new rules at once.

## File format

The file is JSON. Comments (`//` and `/* */`) are allowed.

```jsonc
{
  "ruleSets": {
    "default": [
      { "name": "errors", "keywords": ["error", "failed", "denied"], "style": "red" },
      { "name": "ipv4", "regex": "\\b(?:\\d{1,3}\\.){3}\\d{1,3}\\b", "style": "yellow" }
    ],
    "journal": [
      { "name": "priority-error", "regex": "\\b(ERR|CRIT|ALERT|EMERG)\\b", "caseSensitive": true,
        "style": { "fg": "white", "bg": "red", "bold": true } }
    ]
  }
}
```

### Rule sets

- `ruleSets` is an object of named arrays of rules.
- Sessions use the set `default` unless `--highlight a,b,...`, a profile's `highlight` or the
  **Highlight sets** field of the connect and profile dialogs says otherwise.
- A `default` set in the file **replaces** the built-in one. Other names are added.
- With several sets, their rules are joined in the order given on the command line.

### Rule fields

| Field | Type | Default | Meaning |
|---|---|---|---|
| `name` | string | `<set>[<index>]` | Shown by `--check-rules` and in error messages |
| `keywords` | array of strings | — | Whole words or phrases, matched literally (`ip address` works) |
| `regex` | string | — | A [PCRE2](https://www.pcre.org/current/doc/html/pcre2pattern.html) regular expression |
| `caseSensitive` | bool | `false` | Match case exactly |
| `enabled` | bool | `true` | `false` keeps the rule in the file but turns it off |
| `style` | string or object | no change | See below |

Each rule needs `keywords` **or** `regex`, not both.

In JSON, a backslash must be doubled: the regex `\bsvc-\w+\b` is written `"\\bsvc-\\w+\\b"`.

All rules are joined into one regular expression, so a rule cannot use backreferences (`\1`,
`\k<name>`): such a rule is skipped with an error. Two rules may use the same group name.

### Style

`"style": "red"` is short for `"style": { "fg": "red" }`. The object form:

| Field | Value |
|---|---|
| `fg`, `bg` | Color: `black` `red` `green` `yellow` `blue` `magenta` `cyan` `white`, `bright-<color>`, `gray`; `"#rrggbb"`; or a number `0`–`255` (256-color palette) |
| `bold`, `underline`, `italic` | `true` / `false` |

Named colors follow your Windows Terminal color scheme. `#rrggbb` and numbers are fixed colors.

## How matching works

- Only printable text is matched, never escape sequences. The device's own colors are restored
  after each highlighted word.
- When two rules match the same text, the **earlier rule wins**. Put specific rules first:
  `link down` before `down`.
- Matches never span a line break.
- Highlighting pauses while a full-screen app is open, i.e. while the device has switched to
  the alternate screen (vim, less, htop on most Linux systems; BusyBox `less` and `vi` do not
  switch, so their text is highlighted).
- A partial line (a prompt, or a word cut between two reads of the port) is held back for a
  moment so a keyword split across reads is still matched: 20 ms, longer at low baud rates
  (16 character times, up to 200 ms), because USB adapters send partial data on a timer (FTDI:
  16 ms).
- `Ctrl+]` then `f` turns highlighting off and on for the current session; `--no-highlight` starts
  without it.

## Starter file

`winserial --init-rules` writes a commented file with three sets: `default` (the built-in rules),
`kernel` (U-Boot and Linux boot messages: panics, `[    1.234567]` timestamps, boot stages) and
`journal` (systemd journal priorities and unit names).

## Errors

A rule with a mistake (bad regex, unknown color, wrong type) is skipped; the other rules still
work. Errors show when a session starts, when the file is reloaded, and in `winserial --check-rules`
(which exits with code 1 when there are problems). Unknown field names (typos such as `colour`)
are warnings. If the file is not valid JSON, the built-in rules are used.

A regex that takes too long on a line (catastrophic backtracking, e.g. `(a+)+$`) stops at a
limit and leaves the rest of that line plain instead of freezing the session.
