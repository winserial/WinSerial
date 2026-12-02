# WinSerial 2.0 — Upgrade plan (port from WinSSH)

**Serial port terminal for Windows, built to run as a Windows Terminal tab, with keyword highlighting you can configure.**

Status: **plan accepted (2026-12-01).** Nothing is implemented yet. Decisions D1–D11 are in
section 9; D7 (license) is detailed in 9.1.

Sources compared (2026-12-01):

- WinSerial `develop` @ `c5ca3f1` (v1.7.2): one `WinSerial.cpp` (789 lines), Win32 settings dialog,
  Registry settings, regex highlighting, no tests.
- WinSSH `main` @ `022e581` (v1.0.x): ~60 source files in modules, 139 unit tests, e2e driver,
  tag-based releases. Its `docs/PLAN.md` section 2 lists what it took from WinSerial and why it
  replaced most of it; this plan goes the other way.

---

## 1. Goals

| # | Goal |
|---|---|
| G1 | Split the code into modules with unit tests, the same layout as WinSSH |
| G2 | Highlighting that never breaks the device's own colors and adds no typing lag |
| G3 | User-defined highlight rules (`highlight.json`, reloaded while a session is open) |
| G4 | Profiles and recent connections; a TUI picker with a Win32 dialog for editing |
| G5 | Command line: open a port or profile without the dialog, manage profiles and rules |
| G6 | Windows Terminal integration through JSON fragments, one WT entry per profile |
| G7 | Lab extras: reconnect after unplug/reboot, session log, timestamps, commands on open |
| G8 | Same release pipeline as WinSSH: CI on every PR, version from the tag, per-user installer |

### Non-goals (2.0)

- Becoming a terminal emulator (Windows Terminal renders).
- File transfer (XMODEM/YMODEM), scripting language, multiple ports in one tab.
- Sharing one library repo with WinSSH (see D1; possible later).

---

## 2. Current WinSerial: what we found

### 2.1 Bugs and weak spots

| # | Where | Problem |
|---|---|---|
| B1 | `DoStreamToStream` | A read error on the port (USB-UART unplugged, device reset on USB CDC) prints `error : ...` and stops the serial read chain. The keyboard chain keeps `io_context` alive, so the tab hangs and must be closed. No reconnect. |
| B2 | `ColorizeString` | 4 `std::regex_replace` passes over raw bytes: can match inside escape sequences or inside an earlier pass's color codes, and resets with `ESC[0m`, which wipes the device's own colors (e.g. systemd/journal output on a Linux board UART console). `std::regex` is ~100× slower than PCRE2 JIT (WinSSH benchmark: 0.4 MB/s vs 42 MB/s) and can overflow the stack on long lines. |
| B3 | Line buffer + 50 ms debounce | Every echo of a typed key waits up to 50 ms. A line split by the debounce flush is colored in two halves, so a keyword across the split is missed. |
| B4 | `Ctrl+A` prefix | Collides with "start of line" in bash/readline and with screen/tmux, which are used over serial consoles too (Linux boards). |
| B5 | `Ctrl+A, Ctrl+X` | `MessageBoxW` from inside an asio callback, then `exit(0)`: the console mode is never restored. |
| B6 | Settings dialog | Data bits 4, 9, 10 are offered but Windows only accepts 5–8; stop bits 1.5 only works with 5 data bits; no 230400 / 460800 / 921600 in the list. Errors only show after the dialog closes. |
| B7 | Port list | Names come from `HKLM\HARDWARE\DEVICEMAP\SERIALCOMM` (`Silabser0 (COM5)`), not the friendly name (`Silicon Labs CP210x USB to UART Bridge (COM5)`). |
| B8 | Build | Default vcpkg triplet + `/MD`: `WinSerial.exe` needs the VC++ redistributable, so the portable zip can fail on a clean PC. No application manifest (no Common Controls v6, not DPI aware: blurry dialog). `VERSIONINFO` is hard-coded `1,0,0,0`. |
| B9 | WT integration | `Add-TerminalProfile.ps1` edits `settings.json` with a regex (only the Store package path; WT Preview / unpackaged WT not handled; can break a hand-edited file). |
| B10 | Installer | Installs to `Program Files` (admin) but writes the user's `HKCU` PATH. |
| B11 | Release | Every push to `main` auto-tags and commits a version bump; CI only runs on `main`, never on PRs; no tests. |
| B12 | Echo (line) mode | Arrow keys and other VT sequences are stored in the line buffer and sent as text; backspace removes one byte of a multi-byte UTF-8 character. |

### 2.2 What WinSerial has that WinSSH dropped (keep it)

- **Local echo / line mode** (`Ctrl+A, Ctrl+E`): needed for devices that do not echo. WinSSH dropped
  it because the remote PTY echoes; a serial device often does not.
- **Port settings** (baud, data bits, parity, stop bits, flow control) and the port list with
  hot-plug refresh (`WM_DEVICECHANGE`).
- **About dialog**: replaced by `Ctrl+] i` (info in the terminal) and `--version`; the dialog can go.

---

## 3. WinSSH → WinSerial: module by module

Legend: **Copy** = take as is (rename namespace `winssh` → `winserial`, paths, texts);
**Adapt** = same design, serial-specific changes; **New** = serial only; **Skip** = SSH only.

| WinSSH module | Decision | Notes for WinSerial |
|---|---|---|
| `highlight/VtScanner` | Copy | |
| `highlight/Rules` (PCRE2, `DefaultRules`) | Copy | Built-in `default` = WinSerial's current list, so it looks the same |
| `highlight/Highlighter` | Adapt | Hold-back flush delay is 10 ms in WinSSH. At low baud a keyword can arrive over more than 10 ms (9600 baud ≈ 1 ms per byte), so make the delay depend on the baud rate, e.g. `max(10 ms, 16 character times)`. Garbage bytes at a wrong baud rate must not stall output. |
| `config/HighlightConfig`, `app/RulesSource`, `app/RulesCommands` | Copy | `%APPDATA%\WinSerial\highlight.json`, `--init-rules`, `--check-rules`, `--test-rules`; starter file gets a serial example set (bootloader / kernel log) |
| `config/JsonFile` (atomic write, `SettingsLock`) | Copy | Mutex name changes |
| `config/Profiles` (profiles + history) | Adapt | Serial fields (section 5.2); history entry = port + settings instead of user@host |
| `config/SshConfigImport` | Skip | Replaced by a one-time Registry import (5.4) |
| `console/Console` (`ConsoleModeGuard`, `ReadLine`, interrupt handler) | Copy | Fixes B5 |
| `console/InputReader` | Copy | Replaces the overlapped `CONIN$` read |
| `console/OutputWriter` | Adapt | Flush an incomplete UTF-8 tail on a timer (binary / wrong-baud data) |
| `app/EscapeKeys` | Adapt | `Ctrl+]` prefix; serial commands added (section 6.1) |
| `app/Bridge` | Adapt | Rewrite around `boost::asio::serial_port` (fully async, simpler than libssh2's non-blocking dance). Keeps the pipeline Highlighter → ScreenTimestamper → OutputWriter, SessionLog, rules check timer, on-connect timer. Adds local echo/line mode and paste throttling. |
| `app/Reconnect` | Adapt | Retry = reopen the port when it comes back (same COM name, or same USB device, see D8). Countdown line and terminal reset copied. |
| `app/Connect`, `app/ConnectPlan` | Adapt | `OpenPlan`: CLI flags over profile over history over defaults; no auth / host keys |
| `app/PickerFlow`, `picker/PickerModel`, `PickerView`, `PickerLoop` | Adapt | Third section **Ports** (live list, refreshed every second); quick target is `COM5` / `COM5:115200` / `COM5:115200:8N1` |
| `picker/ProfileDialog`, `ProfileForm` | Adapt | Same placement logic (`CaptureTerminalWindow`, center on WT, focus back). Fields in section 6.3. The old `IDD_SETTING_DIALOG` is replaced. |
| `app/ProfileCommands` | Adapt | `--save`, `--delete`, `--list`; `--list-ports` new |
| `cli/CommandLine` | Adapt | Serial flags (section 6.2) |
| `log/LogText`, `log/SessionLog` (incl. `ScreenTimestamper`) | Copy | Log dir `%LOCALAPPDATA%\WinSerial\logs` |
| `wt/Fragment` | Copy | Own UUIDv5 namespace; `WinSerial` (picker) + `WinSerial: <name>` per profile |
| `util/Utf8`, `util/Paths` | Copy | `Paths::SshDir` dropped; `WINSERIAL_CONFIG_DIR` override |
| `util/Base64`, `vault/PasswordVault`, `ssh/*` | Skip | No authentication on a serial line |
| `resources/` (manifest, rc, VERSIONINFO from version) | Copy | Fixes B8 |
| — | **New** `serial/Port` | Open (`\\.\COMn`), apply settings with validation (fixes B6), DTR/RTS/break, error mapping (unplugged vs busy vs bad settings) |
| — | **New** `serial/PortList` | SetupAPI enumeration: COM name, friendly name, USB VID:PID and serial number (fixes B7) |
| — | **New** `serial/LineMode` | Local echo + line editing, ignores VT key sequences, UTF-8 aware backspace (fixes B12); unit tested |
| `tools/conpty-run`, `tests/e2e/run.ps1` | Copy | Plus a test transport (section 8.2) so e2e runs on CI without a serial port |
| `scripts/tag.ps1`, `TagVersion.psm1`, `package.ps1`, `Parse-Scripts.Tests.ps1` | Copy | |
| `.github/workflows/ci.yml`, `release.yml`, `tag.yml` | Copy | Replace the current `ci.yml` (fixes B11) |
| `installer/WinSSH.iss` | Adapt | Plus migration from the 1.x install (section 7.2) |
| `CMakePresets.json`, `x64-windows-static`, `/W4 /permissive- /utf-8`, Catch2 | Copy | |

---

## 4. Architecture

### 4.1 Layout

```text
src/
  main.cpp          entry point (actions from the command line)
  app/              open flow, console <-> port bridge, escape keys, reconnect, picker flow, commands
  cli/              command-line parsing
  config/           highlight.json, profiles.json, history.json, Registry import
  console/          console modes, raw input thread, UTF-8 safe output, prompts
  highlight/        VT scanner, PCRE2 rule engine, highlighter
  log/              session log files and on-screen timestamps
  picker/           TUI picker and the Win32 profile dialog
  serial/           port open/settings/control lines, port enumeration, local echo
  util/             UTF-8, paths
  wt/               Windows Terminal fragment
  resources/        icon, version info, manifest, dialog
tests/              Catch2 unit tests; tests/e2e scripts
tools/conpty-run/   e2e driver
installer/  scripts/  cmake/  docs/
```

`winserial_core` static library (everything but `main`) + `WinSerial` exe, as in WinSSH.

### 4.2 Session data flow

```
main thread (io_context)                                  input thread
  serial_port.async_read_some ─► SessionLog (plain text)    ReadConsoleInputW → UTF-8 keys
        │                                                    post() ─┐
        └─► Highlighter ─► ScreenTimestamper ─► OutputWriter         │
  EscapeKeys ◄──────────────────────────────────────────────────────┘
        ├─ local commands (Ctrl+] ...)
        └─ LineMode (echo on) or raw ─► paste throttle ─► serial_port.async_write
  timers: highlighter flush, rules file check (1 s), on-connect, port-list refresh (picker)
```

`Ctrl+C` is sent to the device as `0x03` (processed input off, control handler ignores it).

---

## 5. Data

### 5.1 Storage

| Data | Where |
|---|---|
| Profiles | `%APPDATA%\WinSerial\profiles.json` |
| Recent (MRU, 20) | `%APPDATA%\WinSerial\history.json` |
| Highlight rules | `%APPDATA%\WinSerial\highlight.json` (see D6) |
| Session logs | `%LOCALAPPDATA%\WinSerial\logs\` |
| Old settings | `HKCU\SOFTWARE\WinSerial`: read once for migration, then left alone |

`WINSERIAL_CONFIG_DIR`, `WINSERIAL_LOG_DIR`, `WINSERIAL_WT_FRAGMENTS_DIR` for tests and portable use.

### 5.2 Profile

```json
{
  "id": "lab-debug",
  "name": "Lab debug UART",
  "port": "COM5",
  "match": { "usb": "10C4:EA60", "serial": "0001" },
  "baud": 115200,
  "dataBits": 8,
  "parity": "none",
  "stopBits": "1",
  "flowControl": "none",
  "dtr": true,
  "rts": true,
  "localEcho": false,
  "enter": "cr",
  "pasteDelayMs": 0,
  "highlight": ["default", "lab"],
  "autoReconnect": true,
  "log": { "enabled": false, "timestamps": true },
  "screenTimestamps": false,
  "onConnect": ["version"],
  "wtTab": { "color": "#2d7d46" }
}
```

- `parity`: `none | odd | even | mark | space`; `stopBits`: `1 | 1.5 | 2`; `flowControl`: `none | xonxoff | rtscts`.
- `match` (optional, D8): find the port by USB VID:PID (+ serial number) when the COM number changes.
- `enter`: what the Enter key sends: `cr` (default, same as today in raw mode), `lf`, `crlf`.
  Today's line mode always sends CRLF; it will follow this setting.
- `dtr` / `rts`: state on open (some boards reset when DTR is asserted).
- `pasteDelayMs`: delay between characters for devices with small RX buffers (big paste loses bytes).
- Unknown fields are kept on save; comments allowed; atomic writes (all from WinSSH).

### 5.3 History entry

`{ "port": "COM5", "baud": 115200, "frame": "8N1", "flowControl": "none", "profileId": "", "lastConnected": "..." }`
— so Enter on a recent entry reopens with the same settings (today's "remember last settings").

### 5.4 Migration from 1.x

On first start, when `history.json` does not exist and `HKCU\SOFTWARE\WinSerial` does: add one
recent entry from `Serial`, `BaudRate`, `WordLength`, `StopBit`, `Parity`, `FlowControl`, `EchoMode`,
`KeywordHighlighting` (mapped to `--no-highlight` default). The key is not deleted (1.x still works
if someone downgrades).

---

## 6. UX

### 6.1 Escape key: `Ctrl+]` (D3)

Same rule as WinSSH: letters work with or without `Ctrl`.

| Keys | Action | 1.x |
|---|---|---|
| `Ctrl+]` `h` / `?` | Help | `Ctrl+A Ctrl+H` |
| `Ctrl+]` `f` | Toggle highlighting | `Ctrl+A Ctrl+F` |
| `Ctrl+]` `e` | Toggle local echo (line mode) | `Ctrl+A Ctrl+E` |
| `Ctrl+]` `i` | Info: port, friendly name, settings, RX/TX bytes, highlight sets, log file, reconnects, version | `Ctrl+A Ctrl+I` (About dialog) |
| `Ctrl+]` `l` | Session log on/off | new |
| `Ctrl+]` `t` | Timestamps on screen on/off | new |
| `Ctrl+]` `r` | Reopen the port now | new |
| `Ctrl+]` `b` | Send a break (250 ms) | new |
| `Ctrl+]` `d` / `s` | Toggle DTR / RTS | new |
| `Ctrl+]` `p` | Port settings dialog in the session (change baud without closing) | new |
| `Ctrl+]` `x` | Close the port and exit (no confirmation box) | `Ctrl+A Ctrl+X` |
| `Ctrl+]` `Ctrl+]` | Send `Ctrl+]` | — |

Status lines are prefixed `[winserial]`; tab title `WinSerial: <profile name or COM5>`.

### 6.2 Command line

```text
winserial                               picker (profiles, ports, recent)
winserial [options] COM5[:baud[:frame]] open a port, e.g. COM5:115200:8N1
winserial [options] <profile>           open a profile

  -b, --baud <n>          Baud rate (any value the driver accepts)
  --frame <8N1>           Data bits, parity (N/O/E/M/S), stop bits (1, 1.5 as 15, 2)
  --flow <mode>           none (default), xonxoff, rtscts
  --echo / --no-echo      Local echo (line mode)
  --enter <cr|lf|crlf>    What Enter sends
  --dtr <on|off>, --rts <on|off>
  --paste-delay <ms>
  --highlight <sets> / --no-highlight
  --reconnect / --no-reconnect
  --log / --no-log, --log-no-timestamps, --timestamps
  --on-connect <text> (repeatable) / --no-on-connect
  --list-ports            COM ports with friendly names and USB ids
  --save <id> [target], --delete <id>, --list
  --init-rules, --check-rules, --test-rules "<text>"
  --wt-install, --wt-uninstall
  -V, --version, -h, --help
```

Exit codes: 0 normal (`Ctrl+] x`), 1 error, 2 usage, 255 port could not be opened / lost without reconnect.

### 6.3 Picker (TUI) + dialog (Win32), D4 of WinSSH

```
 WinSerial — select a port                                  Filter: cp210_

  PROFILES
  > Lab debug UART        COM5  115200 8N1                   [default,lab]
    Pi4 console           COM7  115200 8N1

  PORTS
    COM5   Silicon Labs CP210x USB to UART Bridge            in profile
    COM9   USB Serial Device (FTDI 0403:6001)

  RECENT
    COM3   9600 8N1                                          2026-11-30 14:02

  ↑/↓ move  Enter open  type to filter  Ctrl+N new  Ctrl+E edit  Ctrl+S save  Del delete  Esc quit
```

- Ports section refreshes every second (hot plug), like the old dialog's `WM_DEVICECHANGE`.
- Enter on a profile: open it; on a recent entry: open it as last time; on a port: the connect
  dialog, filled with that port's last settings from history, else 115200 8N1 (D9).
- Filter `COM5:115200` + Enter: quick open.
- `Ctrl+N` / `Ctrl+E` / `Ctrl+S` open the Win32 dialog in profile mode, Enter on a port and
  `--dialog` in connect mode: **Port** (combo with friendly names, editable), **Save as profile**
  (off in connect mode, on in profile mode) with **Name** (follows the port) and **Profile ID**
  (follows the name), **Baud** (editable combo incl. 230400–921600),
  **Data bits** (5–8), **Parity**, **Stop bits** (1.5 only with 5 data bits), **Flow control**,
  **Enter sends**, **Local echo**, **Highlight sets**, **Auto-reconnect**, **Log**, **Timestamps**,
  **Commands after opening**. Buttons: Connect / Cancel (connect mode), Save / Save & Connect /
  Cancel (profile mode). Validation inside
  the dialog (fixes B6).
- Option (D10): `winserial --dialog` (or a setting) keeps the 1.x "dialog first" start for users
  who prefer it.

---

## 7. Windows Terminal, installer, release

### 7.1 WT fragment

`%LOCALAPPDATA%\Microsoft\Windows Terminal\Fragments\WinSerial\winserial.json`: base `WinSerial`
profile (picker) + `WinSerial: <name>` per profile, GUIDs = UUIDv5 of the id in a WinSerial namespace,
`tabColor` from `wtTab.color`. Rewritten when profiles change, only after `--wt-install`.

**Terminal's stubs (decided 2026-12-02, changed the same day to follow WinSSH #31/#32).** The first
time WT sees a fragment profile it lists its GUID in `state.json` ("generatedProfiles") and writes a
stub `{"guid", "hidden": false, "name", "source": "WinSerial"}` into `settings.json`; from then on
the stub's `name` wins over the fragment's. Two problems follow, both fixed by `wt::WriteFragment`
after it writes the fragment (`wt/TerminalSettings`, `UpdateTerminalStubs`). It reads the old
fragment first and compares GUIDs:

- **A GUID entering the fragment** (a profile id used again: added again, imported, another
  profile renamed to it). WT dropped the stub when the profile left the fragment, finds the GUID in
  `state.json` without a stub, takes it as deleted by the user and hides it. So the stub is put back,
  only when `state.json` remembers the GUID and `settings.json` has no entry with it. GUIDs that
  stay in the fragment are never touched, so an entry deleted in WT's settings stays deleted.
- **An entry whose name changed** (same GUID, another name in the fragment): a profile renamed in
  WinSerial kept its old name in the WT menu (found with "CB2-E13F8" → "CB2"). The stub's `name`
  (`"source": "WinSerial"` only) is set to the new one. A name the user gave the entry in WT's
  settings is kept until the WinSerial profile's name changes.

Without an old fragment (first `--wt-install`, or after `--wt-uninstall`) every entry counts as new
and as renamed, so every name is set. #33 first set every stub's name on every save (WinSerial's
name always won, overwriting names given in WT); that was dropped for WinSSH's rule above. Names
already out of step are fixed by `--wt-uninstall` then `--wt-install`, not by every save.

Text edits only (the name string replaced, a stub object inserted; same surgery as 7.2, parser in
`wt/Jsonc`); one read, one backup `settings.json.winserial.bak` and one write per file, and nothing
written when nothing changed. A `settings.json` that cannot be parsed is left alone: the problem is
reported as a note, and the fragment is still written.

### 7.2 Installer (per-user, like WinSSH)

- `%LOCALAPPDATA%\Programs\WinSerial`, `PrivilegesRequired=lowest`, tasks: add to PATH, add WT entries.
- **Upgrade from 1.x** (same `AppId`):
  1. Old per-machine install in `Program Files`: a per-user setup cannot remove it silently. Detect
     it (`HKLM\...\Uninstall\{AAB33D77-...}_is1`) and offer to run its uninstaller (needs admin, UAC
     prompt). **Decided (2026-12-02): if the user says no, or the uninstaller does not remove it,
     setup stops** (silent installs too). Without this, two `WinSerial.exe` end up on PATH.
  2. Remove the old `"name": "WinSerial"` profile from WT `settings.json` once (done by
     `--wt-install`, `wt/LegacyProfile`, M4 PR 1), otherwise WT shows two WinSerial entries. Apart
     from step 3 and Terminal's stubs (7.1), this is the only change we make to `settings.json`.
  3. Found in the manual upgrade test: 1.x's uninstaller (`Remove-TerminalProfile.ps1`) removes
     every entry named "WinSerial", also the stub WT keeps for 2.x's picker when 2.x's fragment was
     installed before. WT still lists the picker's GUID in `state.json` ("generatedProfiles"), so it
     takes the missing stub as "deleted by the user" and hides the picker for good; reinstalling
     does not help. `--wt-install` therefore also puts that one stub back (`{"guid", "hidden":
     false, "name": "WinSerial", "source": "WinSerial"}`, as WT writes it), only for the picker and
     only when `state.json` remembers it and `settings.json` has no entry with its GUID. Same text
     surgery and backup as step 2. When there was no fragment before, the picker enters it and
     `WriteFragment` (7.1) has already put the stub back; this step then finds it there. It still
     matters when 2.x's fragment was installed while 1.x's uninstaller removed the stub.
- Uninstall keeps `%APPDATA%\WinSerial` and logs.
- "Open WinSerial in Windows Terminal" at the end runs `wt -d "%USERPROFILE%" "<app>\WinSerial.exe"`
  (WinSSH lesson: `wt -p` fails while WT has not read the new fragment).

### 7.3 Versioning and branches (WinSSH D9–D11)

- Version from the tag `vX.Y.Z[-rcN]` (`-DWINSERIAL_VERSION`), local builds `0.0.0-dev`.
  No more bump commits; `CMakeLists.txt`, `vcpkg.json`, `.iss` stop carrying the version.
- `scripts/tag.ps1` (+ `tag.yml`) picks the next version from Conventional Commits; `release.yml`
  builds, tests, packages installer + portable zip + `SHA256SUMS.txt` (LF endings).
- `ci.yml` on every PR and on `develop`/`main`: build, unit tests, e2e (test transport), smoke `--version`.
- First release: **2.0.0** (hotkey, settings location, install location all change), via `v2.0.0-rc1`.

---

## 8. Tests

### 8.1 Unit tests (Catch2, CTest)

Ported with their modules: VtScanner, Highlighter, Rules, HighlightConfig, CommandLine, Profiles
and history, PickerModel/View, ProfileForm, EscapeKeys, LogText/SessionLog, Fragment, Utf8,
Reconnect delays, TagVersion and script parse tests. New: frame parsing (`8N1`, `7E2`, invalid
combinations), quick-target parsing, LineMode (echo, backspace on UTF-8, VT keys ignored, `enter`),
Registry migration mapping (with a test key under `HKCU\Software\WinSerialTest`), baud-based flush
delay, paste throttle timing.

### 8.2 End-to-end

- `tools/conpty-run` copied as is.
- CI has no serial port and cannot install a virtual COM driver (com0com is not signed for
  current Windows). Add a hidden **test transport**: `--test-pipe \\.\pipe\name` opens a named
  pipe instead of a COM port and skips the port settings. `run.ps1` starts a small "fake device"
  (PowerShell) on the other end that echoes, prints colored log lines, and closes/reopens the pipe
  to test reconnect. Scripts: basic session, highlight, custom rules + reload, local echo, log,
  timestamps, on-connect, reconnect, picker, quick open.
- Hardware (manual, per release, `docs/release-checklist.md`): a USB-UART with TX–RX loopback, an MCU board debug UART, a Linux board console
  (colors kept, `less`/`vi` not broken), unplug/replug for reconnect, 921600 baud long log dump.

---

## 9. Decisions (accepted 2026-12-01)

All proposals below were accepted; D7 was changed to "relicense to MIT" (9.1).

| # | Topic | Options | Decision |
|---|---|---|---|
| D1 | Code sharing with WinSSH | a) copy modules into WinSerial; b) extract a shared library repo (submodule / vcpkg overlay) now | **a**, with a note of the WinSSH commit each module came from; revisit (b) once both are stable |
| D2 | Settings storage | a) JSON in `%APPDATA%\WinSerial` + one-time Registry import; b) keep the Registry | **a** (profiles/history need lists; files are easy to edit and back up) |
| D3 | Escape key | a) `Ctrl+]` only; b) `Ctrl+]`, plus `Ctrl+A` for a transition period | **a**; mention in release notes and in the start banner |
| D4 | Version | 2.0.0 (breaking) vs 1.8.0 | **2.0.0** |
| D5 | Install scope | per-user (WinSSH) vs per-machine (1.x) | **per-user** + migration steps in 7.2 |
| D6 | `highlight.json` | own file vs shared with WinSSH | **own file, same format** (rules can be copied) |
| D7 | License | WinSerial Apache-2.0 (fork of SerialPortForWindowsTerminal); WinSSH MIT | **Project license MIT; files that contain upstream code stay Apache-2.0** (9.1). After M3 no such file is left: MIT only |
| D8 | Port identity | COM name only vs optional USB VID:PID(+serial) match | COM name in M3; USB match in M5 if renumbering is a real problem |
| D9 | Enter on a port in the picker | open with last/default settings vs open the dialog | **connect dialog** first, filled with the last settings (changed in M3 PR 2 after a manual test: opening a port straight away hid the settings) |
| D10 | 1.x "dialog first" start | keep as `--dialog` / setting vs drop | Keep as `--dialog` (cheap: same dialog) |
| D11 | Extra serial features in 2.0 | break, DTR/RTS, paste delay, `enter`, in-session settings (`Ctrl+] p`), hex view | All but hex view in 2.0; hex view in backlog |

### 9.1 License (D7)

New code and code copied from WinSSH is MIT. Code from the upstream project
(Zhou-zhi-peng, Apache-2.0) and from its contributor wjdready (echo/line mode, exit hotkey,
encoding option; Apache-2.0 through the upstream repo) stays Apache-2.0 for as long as it is in a file.
Our own changes to those files may be MIT, but a mixed file is simply kept Apache-2.0.

- `LICENSE` → MIT (`Copyright (c) 2026 winserial`, same style as WinSSH's `winssh`); full Apache
  text kept as `LICENSES/Apache-2.0.txt`.
- Every source file starts with `// SPDX-License-Identifier: MIT` or `Apache-2.0`; CI checks every
  file has one.
- Apache files keep the upstream copyright line and the existing "modified by" notice (Apache 2.0, 4b).
- README "License" section: "MIT, except files marked Apache-2.0 (from SerialPortForWindowsTerminal)".
  The installer and portable zip ship both license texts, because the exe contains Apache code
  while any such file is left.
- A file moves from Apache-2.0 to MIT only when it no longer contains upstream code: written
  from scratch or taken from WinSSH, not edited from the Apache version. In M0 the split
  keeps upstream code, so those new files start as Apache-2.0. M1–M3 replace most of it
  (`serial/LineMode` is written new, not adapted from the old echo code).
- Upstream had no `NOTICE` file; nothing to carry over.
- **Outcome (after M3):** the last Apache-2.0 files (`ui/Dialogs`, `config/RegistrySettings`) were
  removed in M3 PR 2, so WinSerial 2.x is MIT only. `LICENSES/Apache-2.0.txt` and the Apache note
  in `LICENSE` are removed; the installer and the portable zip ship `LICENSE` only; the CI check
  accepts `SPDX-License-Identifier: MIT` only. README says that 1.x (up to v1.7.2) and the git
  history before 2.0 contain Apache-2.0 code from upstream, and keeps the acknowledgement.
- Icon: the Wikimedia Commons icon is replaced in M0 by our own flat icon (DB9 connector on a navy
  squircle, same style as WinSSH's), as `assets/icons/WinSerial.svg` + `.png` + multi-size `.ico`
  (16–256 px) for the exe and the installer. Check the 16/32 px sizes: the pins are under 1 px
  at 16 px, so the small sizes may need a simplified drawing. The Wikimedia attribution leaves
  the README with the old icon.

### 9.2 Repository

The repo moved to the `winserial` org: `https://github.com/winserial/WinSerial` (old
`bs135/WinSerial` URLs redirect). M0 replaces every `bs135/WinSerial` link (README badges and
links, `.iss` `AppPublisherURL`, About text in the `.rc`), and the installer publisher
"ChipFC Team" becomes `winserial`.

---

## 10. Milestones

Each milestone is one or more PRs into `develop`, ends with a working build, CI green.

### M0 — Skeleton, build, CI (no behavior change)

- [x] Layout `src/ cmake/ installer/ scripts/ tests/ docs/`; `CMakePresets.json`; `x64-windows-static`,
      static CRT (exe imports only system DLLs); manifest; VERSIONINFO from the version;
      `/W4 /permissive- /utf-8` (no warnings).
- [x] Split `WinSerial.cpp` into modules **without changing behavior**: `app/Session` (both stream
      directions as one class instead of a template with globals), `app/Help`, `config/RegistrySettings`,
      `highlight/Colorize`, `serial/Port`, `serial/PortList`, `ui/Dialogs`, `main.cpp`;
      `winserial_core` + exe. `.rc` converted from UTF-16 to UTF-8. Only addition: `--version` / `-V`
      (CI smoke test and `package.ps1` need it; 1.x ignored arguments).
- [x] Catch2 + first tests (Colorize, Help/version, PortList, Registry settings with a test key);
      PowerShell checks via CTest: tag rules, scripts parse, SPDX line in every source file (9.1).
- [x] `ci.yml` (PR + develop + main), `tag.ps1`, `tag.yml`, `release.yml`, `package.ps1` from WinSSH;
      auto-bump job removed; version no longer in `CMakeLists.txt` / `vcpkg.json` / `.iss`.
- [x] License (9.1), new icon, `winserial/WinSerial` links (9.2). Installer moved to `installer/`,
      still per-machine (M4), ships both license texts.
- [x] Tested locally: 14 CTest tests pass; `package.ps1 -Version 2.0.0-rc0` built the zip, the
      installer and `SHA256SUMS.txt`.
- [x] Manual check (2026-12-01) on a Linux board debug UART, 115200 baud: dialog, session
      (`ls`, `lsblk`, `ifconfig` with highlighting), all `Ctrl+A` keys, several restarts.
- [ ] CI on the PR.
- **Done when:** CI green on a PR; the exe behaves exactly like 1.7.2; runs on a clean PC without VC++ redist.

### M1 — Core session

- [x] `console/*` from WinSSH (`ConsoleModeGuard`, `InputReader`, `OutputWriter`, `util/Utf8`), without
      `DISABLE_NEWLINE_AUTO_RETURN`: many devices end lines with a bare LF, which must still return
      to column 1 (1.x behavior).
- [x] `serial/Link`: COM port opened with `CreateFileW` + DCB (all of N/O/E/M/S parity, 1/1.5/2 stop
      bits, settings checked first, fixes B6), or a named pipe (`--test-pipe`); errors in words
      ("COM5 does not exist", "COM5 is in use by another program"). `serial/Settings` (frame
      parsing, Enter bytes), `serial/PortList` (SetupAPI: description, USB VID:PID, serial number,
      FTDI serials; SERIALCOMM for the rest, fixes B7). Replaces the Apache-licensed `serial/Port`.
- [x] `app/Bridge` (one write in flight, writes queued); `serial/LineMode` (fixes B12); `Ctrl+]`
      `h f e i x` (fixes B4); `Ctrl+] x` exits without a message box and the console is restored
      (fixes B5); a read or write error ends the session with "connection to COM5 lost: ..." and
      exit code 255 (fixes B1). The About dialog is gone (`Ctrl+] i` shows the info).
- [x] CLI: `COM5[:baud[:frame]]`, `-b`, `--frame`, `--flow`, `--echo`, `--enter`, `--no-highlight`,
      `--list-ports`, `-V`, `-h`; a value given twice must match. Defaults 115200 8N1.
- [x] Dialog still used when no port is given (until M3); it now lists driver names, data bits 5-8
      only and baud rates up to 921600. Toggles in a session are not saved to the Registry.
- [x] Highlighting kept as in 1.x (`LineColorizer`: line buffer + 50 ms flush), but off means no
      buffering at all. The typing lag with highlighting on goes away in M2.
- [x] Tests: 61 CTest tests (unit tests for settings, link, port list, line mode, CLI, escape keys,
      console; 4 e2e scripts against `tests/e2e/fake-device.ps1`: basic session, local echo +
      CR LF, port lost, missing port). `tests/e2e/device/basic-shell.txt` passed on a Linux board
      debug UART (COM3, FTDI, 115200): echo, highlighting, Ctrl+C, `Ctrl+] i`, `Ctrl+] x`.
- [x] Manual (2026-12-01): USB adapter unplugged during a session on COM3 → "[winserial] connection
      to COM3 lost: The I/O operation has been aborted ...", no hang. Since then the errors
      Windows reports on removal (`ERROR_OPERATION_ABORTED`, `ERROR_ACCESS_DENIED`,
      `ERROR_GEN_FAILURE`, ...) read "the device was unplugged or the port was closed".
- **Done when:** port unplugged shows a clear message and exits (no hang); typing has no lag
  without highlighting (with highlighting: M2).

### M2 — Highlighting

- [x] VtScanner, Rules, Highlighter (PCRE2), `HighlightConfig`, `JsonFile`, `RulesSource`,
      `RulesCommands`, `util/Paths` copied from WinSSH (fixes B2, B3). The 1.x `ColorizeString` /
      `LineColorizer` are gone; the built-in `default` set has the same keywords and colors.
- [x] Flush delay by baud rate (`app::FlushDelay`): 16 character times, **at least 20 ms** (not
      WinSSH's 10 ms: USB adapters send partial packets on a timer, FTDI's latency timer is 16 ms),
      at most 200 ms; 50 ms for the test pipe (10 ms made `e2e-highlight` flaky on CI: the
      PowerShell fake device can pause longer than that between two writes).
- [x] The highlighter always exists: `--no-highlight` starts it switched off and `Ctrl+] f` turns it
      on (WinSSH says "not available" there). `Ctrl+] i` shows the sets and "paused: full-screen app".
- [x] `highlight.json` in `%APPDATA%\WinSerial` (`WINSERIAL_CONFIG_DIR`), reloaded every second;
      `--highlight a,b` (also with the dialog), `--init-rules` (starter file with `default`, `kernel`
      for U-Boot / kernel boot logs, `journal`), `--check-rules`, `--test-rules`;
      `docs/highlight-rules.md`.
- [x] Tests: 95 CTest tests. New e2e scripts: `highlight` (keyword split 5 ms apart, device colors,
      alternate screen), `custom-rules` (file `default` replaces built-ins, reload), `no-highlight`
      (`Ctrl+] f` on). `run.ps1`: per-script settings folder, `#! config:`, `${CONFIG}`.
- [x] On a Linux board (COM3): `tests/e2e/device/highlight-shell.txt` (keyword inside the device's
      colors, alternate screen, highlighting back after it) and `basic-shell.txt` pass.
      Found: GNU less on the board serial console does not switch to the alternate screen (TERM has
      no `smcup`), so its text is highlighted; that is expected, not a bug.
- **Done when:** Device console colors kept; `vi`/`less` not broken; keywords split across reads still colored.

### M3 — Profiles, history, picker, dialog

Two PRs, like WinSSH's M4.

**PR 1 — storage and command line (done):**

- [x] `config/Profiles` from WinSSH with serial fields (section 5.2: `port`, `baud`, `dataBits`,
      `parity`, `stopBits`, `flowControl`, `localEcho`, `enter`, `highlight`); comments, located
      errors, case-insensitive ids, unknown fields kept (so `match`, `dtr`, `wtTab` ... can come
      later), atomic writes, `SettingsLock` around read-modify-write. Profile ids cannot look like
      a port (`COM` + digit).
- [x] `history.json`: port, baud, frame, flow control, local echo, profile id, time; recorded when
      the port opens (not for the test pipe); a profile entry is separate from the same port opened
      directly. Up to 20 entries.
- [x] Registry import (`config/Migration`, 5.4): when `history.json` does not exist, the 1.x values
      become the first entry; invalid 1.x data bits fall back to 8N1. Skipped when
      `WINSERIAL_CONFIG_DIR` is set (tests must not read the user's Registry). The dialog still
      uses the Registry until PR 2.
- [x] CLI: `winserial <profile>` (options override its values for the session), `--save <id> COM5
      [options] [--name]` (updates only what is given), `--delete`, `--list`; `app/OpenPlan`
      (command line over profile over defaults) and `app/ProfileCommands`. Unknown profile: exit 2.
      Banner and title show the profile name; `Ctrl+] i` shows the profile.
- [x] Tests: 109 CTest tests (profiles, history, plan, migration with a test Registry key, CLI);
      e2e `profile-session` (`#! before: --save ...` in `run.ps1`, profile settings over the test
      pipe, `expect-file` on profiles.json) and `no-profile`. On a Linux board: a profile for COM3
      opened, `basic-shell` steps passed, history recorded with the profile id. `docs/profiles.md`.

**PR 2 — picker and dialog (done):**

- [x] TUI picker (`picker/PickerModel`, `PickerView`, `PickerLoop` from WinSSH) with a **Ports**
      section: driver name and USB id per port, refreshed every second while the picker is open
      (hot plug); profiles and recent entries whose port is not plugged in are dimmed. Keys as in
      WinSSH: type to filter (any word, incl. USB ids), Enter opens, `Ctrl+N` new (pre-filled from
      the selected port), `Ctrl+E`/`F2` edit, `Ctrl+S` save a port or recent entry as a profile,
      `Delete` with confirmation, Esc clears the filter then quits. Quick open: `COM5:9600[:7E1]`
      + Enter, or a port that matches nothing (D9).
- [x] Enter on a port opens the connect dialog, filled with the settings it had the last time it
      was opened without a profile (history), else 115200 8N1. Enter on a profile or a recent entry
      opens it directly.
- [x] Win32 dialog (`picker/ProfileDialog`, `ProfileForm`) with two modes. Port first (driver
      names, editable, refreshed on `WM_DEVICECHANGE`), then **Save as profile** with Name (follows
      the port) and Profile ID (follows the name, lower case, `port-com3` for a port name), Baud
      rate, Data bits (5-8), Parity, Stop bits, Flow control, Enter sends, Local echo, Highlight
      sets; validation in the dialog (fixes B6). Connect mode: Save as profile off, Connect /
      Cancel. Profile mode: Save as profile on, Save / Save & Connect / Cancel (unchecked: Connect
      without saving). Placement and focus as in WinSSH.
- [x] `--dialog` (D10): the connect dialog first, filled with the last connection; Cancel quits.
- [x] The 1.x settings dialog (`ui/Dialogs`, `IDD_SETTING_DIALOG`) and `config/RegistrySettings` are
      gone; `config/Migration` reads the 1.x values itself. With them the last files with
      upstream (Apache-2.0) code are gone (9.1): every source file is MIT now.
- [x] `app/Session` (open, history, run) shared by the command line, the picker and the dialog.
- [x] Tests: 127 CTest tests (picker model and view, form, CLI); e2e `picker` (filter, no match,
      delete with confirm/cancel, open a profile), `picker-quick` (quick open, type-ahead keys reach
      the session), `picker-quit` (hidden `--picker` flag + `--test-pipe` for CI). On the PC with the
      board: picker shows COM3 (FTDI, serial FT12AB34), COM6, two Bluetooth ports; opening a
      profile from the picker opened COM3 and recorded history (the board console was at its login
      prompt, so the shell steps did not run).
- [x] Manual: the dialog (layout, Tab order, mnemonics, validation, focus back to the terminal).
- **Done when:** new tab → pick or create a profile → connected, keyboard only.

### M4 — Windows Terminal + installer

**PR 1 — Windows Terminal fragment:**

- [x] `wt/Fragment` (from WinSSH; own UUID namespace, `winserial:picker` / `winserial:profile:<id>`),
      `--wt-install` / `--wt-uninstall`, sync after `--save` / `--delete` and the picker's save and
      delete (only when the fragment is installed). `WINSERIAL_WT_FRAGMENTS_DIR` for tests.
- [x] `wt/LegacyProfile`: `--wt-install` removes the profile 1.x added to `settings.json` (7.2
      step 2): only list entries named exactly "WinSerial" whose command line runs a
      `WinSerial.exe`; the object is cut out of the text (comments, formatting, BOM, CRLF kept);
      backup `settings.json.winserial-1x.bak`; a file it cannot parse is left alone. Store,
      Preview and unpackaged WT; `WINSERIAL_WT_SETTINGS` for tests. WT's own stubs for fragment
      profiles (no command line) and the user's entries (e.g. "WinSerial-dev") are kept.
- [x] Tests: unit (GUIDs, fragment, cleanup cases: last/only item, trailing comma, quoted path,
      older `profiles` array, invalid JSON, BOM/CRLF); e2e `wt-install`, `wt-sync`, `wt-uninstall`
      with per-script WT folders (`run.ps1` sets them for every script, so `--save` in a test
      never updates the real menu). Checked on a copy of this PC's `settings.json`: only the
      8 lines of the 1.x entry removed.

**PR 2 — installer:**

- [x] Per-user installer (7.2, from WinSSH): `%LOCALAPPDATA%\Programs\WinSerial`, no admin, same
      `AppId` as 1.x; tasks "add to PATH" and "Windows Terminal menu" (`--wt-install` on install,
      `--wt-uninstall` on uninstall); Start menu entries; docs installed next to the exe; "Open
      WinSerial in Windows Terminal" at the end.
- [x] 1.x installed for all users: setup offers to run its uninstaller (UAC) and stops if the user
      says no or it is still installed afterwards (waits up to 2 minutes for its uninstall key to go).
- [x] `scripts/Add-TerminalProfile.ps1` and `Remove-TerminalProfile.ps1` removed (fixes B9).
- [x] README: installation and upgrade from 1.x.
- [x] `--wt-install` puts back the picker's stub that 1.x's uninstaller removed (7.2 step 3):
      `AddFragmentStub`, `StateRemembersProfile`; unit tests and e2e `wt-restore-picker`
      (`#! wt-state:` in `run.ps1`).
- [x] Terminal's stubs follow WinSSH (7.1): `WriteFragment` puts back stubs of GUIDs entering the
      fragment and renames stubs of entries whose name changed (`wt/TerminalSettings`, parser moved
      to `wt/Jsonc`); #33's "WinSerial's name always wins" removed. Unit tests from WinSSH; e2e
      `wt-sync-names`, `wt-sync-keeps-name`, `wt-install-names`, `wt-restore-entry`,
      `wt-restore-picker(-installed)` (`#! wt-fragment:` in `run.ps1`).
- [x] Manual: upgrade over 1.7.2 on a PC (UAC, 1.x removed, WT menu, PATH), uninstall, reinstall.
      Declining the 1.x removal stops setup; accepting it removes 1.x and installs 2.x. Found and
      fixed the hidden picker entry (7.2 step 3).
- [x] `v2.0.0-rc1` (`scripts/tag.ps1 -Version 2.0.0-rc1` after `develop` was merged into `main`,
      PR #20). Released 2026-12-02; installed from GitHub, uninstall, reinstall and PATH checked.

### M6 — 2.0.0

**Decided (2026-12-02): M6 before M5.** rc1 already has every breaking change (`Ctrl+]`, settings
in files, per-user install) and passed the upgrade test; M5 only adds features (`feat:`, a minor
version), so it ships as **2.1.0** instead of holding 2.0.0 back.

- [x] Docs review against the code: README (default colors, exit code 1, tab color), profiles
      (`wtTab.color`, connect dialog filled from the recent list), highlight rules (dialog field).
- [x] Hardware and installer checklist: `docs/release-checklist.md` (from 8.2), run for every
      final release.
- [x] Demo GIF (`assets/screenshots/WinSerial-Demo.gif`, recorded on rc1): Windows Terminal menu →
      picker → connect dialog → highlighted `ifconfig` on a Linux board → a profile from the menu.
      59 s, 991x684 at 10 fps, 64 colors: 1.6 MB (the recording was 32 MB).
- [x] Run `docs/release-checklist.md` on `v2.0.0-rc1` (or a later candidate) and record it here.
      2026-12-02, rc1 from GitHub: H1–H6 and I1–I6 pass. H4 on a Linux board printed
      `sysrq: HELP` after the replug: the unplug looks like a BREAK to the board's console and the
      first Enter became a SysRq key (kernel behavior; WinSerial sends no BREAK). Noted in the
      checklist.
- [x] `v2.0.0-rc2` (docs only since rc1, PR #23) and `v2.0.0` from the same commit on `main`,
      released 2026-12-02; downloaded, installed and checked.

### M5 — Lab extras (2.1.0)

- [x] Auto-reconnect (port reappears; same COM or USB match D8), `Ctrl+] r` (M5 PR 1):
      `app/Reconnect` (from WinSSH): on by default, `--reconnect` / `--no-reconnect`, profile
      `autoReconnect`, dialog check box. After a loss: terminal reset, then the port is tried every
      second until it opens (Enter / `Ctrl+] r`: now, Esc / `Ctrl+] x`: stop, exit 255); same
      settings, highlighter and echo state, same tab. D8 without a profile field: the USB VID:PID +
      serial number seen when the port opened finds it under a new COM number ("COM3 is back as
      COM7"); adapters without a serial number are only matched by name. `Ctrl+] i` shows the
      reopen count. Tests: unit (`test_reconnect`), e2e `reconnect` (fake device `reboot`, then
      `Ctrl+] r`), `reconnect-stop`; `port-lost` runs with `--no-reconnect`.
- [x] Manual (2026-12-02), FTDI adapter on a Linux board console (COM3), during `journalctl -f`:
      unplug, replug: "reopened COM3 after 8 s", output goes on in the same tab; unplug, Esc:
      "stopped waiting for COM3 after 2 s", exit; `--no-reconnect`: exits at once. A first run
      showed no trace of the ~70 s gap, so the reopened line now says how long the port was gone.
- [ ] Manual: H4b (adapter back under another COM number) and a board that resets over USB.
      Skipped for now (2026-12-02): here the FTDI adapter keeps its COM number on every USB port
      and hub, and no board that resets over USB is at hand.
- [x] Session log, timestamps (`Ctrl+] l`, `Ctrl+] t`), on-connect commands (M5 PR 2):
      `log/LogText` and `log/SessionLog` from WinSSH. The log is the device's bytes as plain text
      lines (escape sequences dropped, full-screen apps noted), with `[HH:MM:SS.mmm]` on each line
      unless `--log-no-timestamps`, in `%LOCALAPPDATA%\WinSerial\logs\<profile or port>-<time>.log`
      (`WINSERIAL_LOG_DIR` for tests); it and the screen timestamps live across reconnects, and
      the loss and reopen are noted in the file. `--log` / `--no-log`, `--timestamps`,
      `--on-connect <cmd>` (repeatable) / `--no-on-connect`; profile `log`, `screenTimestamps`,
      `onConnect`; dialog check boxes and a "Type after opening" box. On-connect commands are typed
      (each + Enter, not through line mode) once the device has been quiet 500 ms, at most 3 s after
      opening, on the first open only (after a reconnect the console is usually still in the same
      state; typing into a running command or a fresh SysRq could do harm). Tests: unit
      (`test_log`), e2e `session-log`, `on-connect-reconnect`.
- [x] Manual (2026-12-02): `--log` + `--on-connect` on the Linux board (COM3), unplug / replug
      while logging: same tab, same log file (checklist H7).
- [x] Break, DTR/RTS, paste delay, `Ctrl+] p` settings dialog in the session (M5 PR 3):
      `serial::Link` `SetBreak` / `SetDtr` / `SetRts` (`EscapeCommFunction`) and `Reconfigure`
      (`SetCommState` on the open handle); on the test pipe they change nothing. `Ctrl+] b`: break
      for 250 ms, typed keys wait for it. `Ctrl+] d` / `s`: toggle DTR / RTS (RTS refused with
      RTS/CTS). `--dtr` / `--rts on|off`, profile `dtr` / `rts`: state on open (DCB
      `fDtrControl` / `fRtsControl`). `--paste-delay <ms>`, profile `pasteDelayMs` (0-1000): one
      byte per write, then a pause. `Ctrl+] p`: `picker/PortSettingsDialog` (shared helpers moved to
      `picker/DialogUtil`) runs on its own thread so the port is still read; its result is posted to
      the session's thread and dropped if the connection ended meanwhile. Changes last for the
      session (kept across reconnects), not saved to the profile. `Ctrl+] i` shows the control
      lines and paste delay. Not in the profile dialog yet (profile JSON and command line only).
      Tests: unit (`test_line_control`), e2e `line-control`, `rts-flow`.
- [x] Manual (2026-12-02), Linux board console on COM3 (FTDI), checklist H8: `Ctrl+] b` then
      `h` prints `sysrq: HELP` (twice); DTR and RTS toggle and report (the board ignores them);
      `Ctrl+] p`: Apply without changes says "not changed", 115200 -> 9600 -> 115200 without a
      reopen, the shell answers again; paste delay 5 ms: a ~1,000-character pasted `echo` line
      comes back complete. Bash redraws the long command line out of place (its idea of the width
      is not Windows Terminal's), which is the board's readline, not lost bytes.
- [x] Review of `develop` before 2.1.0-rc1 (independent review, findings checked in the code):
      log file shared for reading (`_wfsopen`, `_SH_DENYWR`); a failed log write closes the log
      and says so; log lines capped at 16 KB; keys typed as a session ends are run (and dropped)
      before the bridge is destroyed (`io_.poll()`), not by the next connection's loop; a
      `Ctrl+] p` Apply while the port is gone is kept for the reopened port (`PortSettingsInbox`,
      one per session); rules may share group names (`PCRE2_DUPNAMES`), backreferences are refused
      (the joined pattern renumbers groups); the FTDI channel letter is part of the port identity
      (an FT2232's two UARTs share a serial number); Windows error texts via `FormatMessageW`, so
      Windows 10 1809 (LTSC 2019, still allowed by the installer) shows them right; top-level keys
      of `profiles.json` kept on save (comments are not; documented); `--delete` of an unknown
      profile exits 2; the "Tag release" workflow leaves its own job out of the CI check.
- [x] 2.1.1: the 2.1.0 fix for keys typed as a session ends did nothing: `io_.poll()` on a stopped
      io_context runs no handler, so it is restarted first (`RunLeftoverHandlers`, with a test).
      Boost.System error texts in UTF-8 (`BOOST_SYSTEM_USE_UTF8`), as WinSSH does.
- [ ] Manual: a board that resets on DTR/RTS (ESP32 / Arduino), `--dtr off --rts off` on open.
      Skipped for now (2026-12-02): no such board at hand.
- **Done when:** Board reset / USB replug during `Ctrl+] l` logging continues in the same tab and file.

### Backlog

Hex view / hex send, search mode (show only matching lines), `~.`-style escapes, configurable
escape key, shared library with WinSSH (D1 b), XMODEM send for bootloaders.
