# Profiles and recent connections

A profile is a saved port with its settings, opened by name:

```powershell
winserial --save cb2 COM3 --baud 115200 --name "CB2 console"   # save
winserial cb2                                                   # open it
winserial cb2 --baud 9600                                       # open it with a different baud rate
winserial --list                                                # profiles and recent connections
winserial --delete cb2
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
      "id": "cb2",                 // what you type: winserial cb2
      "name": "CB2 console",       // shown in the title and the banner (default: the id)
      "port": "COM3",
      "baud": 115200,
      "dataBits": 8,               // 5, 6, 7 or 8
      "parity": "none",            // none, odd, even, mark, space
      "stopBits": "1",             // "1", "1.5" (only with 5 data bits) or "2"
      "flowControl": "none",       // none, xonxoff, rtscts
      "localEcho": false,          // line mode for devices that do not echo
      "enter": "cr",               // what Enter sends: cr, lf, crlf
      "highlight": ["default", "kernel"]   // rule sets from highlight.json (default: ["default"])
    }
  ]
}
```

- Comments (`//`, `/* */`) are allowed. Only `id` and `port` are required.
- Ids are 1-64 letters, digits, `.`, `_` or `-`, are not case-sensitive, and cannot look like a
  port (`COM` followed by a digit), so `winserial COM5` always means the port.
- A profile with a mistake is skipped and the error names it (`profiles[1] ('cb2'): ...`);
  `--save` and `--delete` refuse to rewrite a file that has errors.
- Fields WinSerial does not know are kept when it saves the file.

## history.json

Every port that opens is moved to the top of the recent list with its settings, so the same
settings can be used again: the picker's Recent section, and a port opened from the picker's
Ports section uses the settings it had the last time it was opened. Entries opened
through a profile are kept apart from the same port opened directly.

On the first start of WinSerial 2.x, the settings WinSerial 1.x kept in the Registry
(`HKCU\SOFTWARE\WinSerial`) become the first recent entry. The Registry key is not changed or
deleted.

Profiles can also be created and edited in the picker (`winserial`, then Ctrl+N / Ctrl+E /
Ctrl+S) with the profile dialog, which checks the settings before saving.
