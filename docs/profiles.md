# Profiles and recent connections

A profile is a saved port with its settings, opened by name:

```powershell
winserial --save pi4 COM3 --baud 115200 --name "Pi4 console"   # save
winserial pi4                                                   # open it
winserial pi4 --baud 9600                                       # open it with a different baud rate
winserial --list                                                # profiles and recent connections
winserial --delete pi4
```

Options given when opening a profile override its values for that session only; the profile is
not changed. To change a profile, `--save` it again: values you do not give keep their saved value.

## Files

| Data | Where |
|---|---|
| Profiles | `%APPDATA%\WinSerial\profiles.json` |
| Recent connections (last 20) | `%APPDATA%\WinSerial\history.json` |

`%WINSERIAL_CONFIG_DIR%` replaces `%APPDATA%\WinSerial` when it is set (portable use, tests).
Several WinSerial tabs can save at the same time: changes are written whole (a temporary file is
renamed), one tab after the other.

## profiles.json

```jsonc
{
  "version": 1,
  "profiles": [
    {
      "id": "pi4",                 // what you type: winserial pi4
      "name": "Pi4 console",       // shown in the title and the banner (default: the id)
      "port": "COM3",
      "baud": 115200,
      "dataBits": 8,               // 5, 6, 7 or 8
      "parity": "none",            // none, odd, even, mark, space
      "stopBits": "1",             // "1", "1.5" (only with 5 data bits) or "2"
      "flowControl": "none",       // none, xonxoff, rtscts
      "localEcho": false,          // line mode for devices that do not echo
      "enter": "cr",               // what Enter sends: cr, lf, crlf
      "autoReconnect": true,       // wait for the port to come back when it is lost
      "dtr": true,                 // DTR when the port opens (some boards reset on DTR/RTS)
      "rts": true,                 // RTS when the port opens (not used with rtscts)
      "pasteDelayMs": 0,           // pause after each character sent, 0-1000
      "highlight": ["default", "kernel"],  // rule sets from highlight.json (default: ["default"])
      "log": { "enabled": true, "timestamps": true },  // session log from the start (default: off),
                                   // with the time on each line (default: true)
      "screenTimestamps": false,   // the time at the start of each line on screen
      "onConnect": ["dmesg -n 8"]  // typed to the device once the port is open (first open only)
    }
  ]
}
```

- Comments (`//`, `/* */`) are allowed when you edit the file, but WinSerial writes it back as
  plain JSON when it saves (`--save`, `--delete`, the picker), so they are lost then. Top-level
  keys other than `version` and `profiles` (e.g. `$schema`) are kept. Only `id` and `port` are
  required.
- Ids are 1-64 letters, digits, `.`, `_` or `-`, are not case-sensitive, and cannot look like a
  port (`COM` followed by a digit), so `winserial COM5` always means the port.
- A profile with a mistake is skipped and the error names it (`profiles[1] ('pi4'): ...`);
  `--save` and `--delete` refuse to rewrite a file that has errors.
- Fields WinSerial does not know are kept when it saves the file.

### Windows Terminal tab color

When the profiles are in the Windows Terminal menu (`winserial --wt-install`), a profile can give
its tab a color:

```jsonc
{ "id": "pi4", "port": "COM3", "wtTab": { "color": "#2d7d46" } }
```

The color must be `#rrggbb`; other values are ignored. The menu is updated when a profile is
saved with `--save` or in the picker; after editing `profiles.json` by hand, run
`winserial --wt-install` again.

## history.json

Every port that opens is moved to the top of the recent list with its settings, so the same
settings can be used again: the picker's Recent section opens an entry as it was, and the
connect dialog of a port in the picker's Ports section starts with the settings that port had the
last time it was opened. Entries opened through a profile are kept apart from the same port
opened directly.

On the first start of WinSerial 2.x, the settings WinSerial 1.x kept in the Registry
(`HKCU\SOFTWARE\WinSerial`) become the first recent entry. The Registry key is not changed or
deleted.

Profiles can also be created and edited in the picker (`winserial`, then Ctrl+N / Ctrl+E /
Ctrl+S) with the profile dialog, which checks the settings before saving. Enter on a port opens
the connect dialog, where **Save as profile** saves the settings as a profile before connecting.

A profile ID cannot look like a port name (`COM` followed by a digit, any case): `winserial com3`
always opens the port COM3. For a profile named after its port, the dialog suggests `port-com3`.
