# WinSerial

[![Build Status](https://github.com/winserial/WinSerial/actions/workflows/ci.yml/badge.svg)](https://github.com/winserial/WinSerial/actions)
[![GitHub Release](https://img.shields.io/github/v/release/winserial/WinSerial?color=success&logo=github)](https://github.com/winserial/WinSerial/releases/latest)
[![License](https://img.shields.io/github/license/winserial/WinSerial?color=blue)](https://github.com/winserial/WinSerial/blob/main/LICENSE)
[![Platform](https://img.shields.io/badge/platform-Windows-lightgrey?logo=windows)](#)

<img src="assets/icons/WinSerial.png" alt="WinSerial icon" width="100">

**Serial port terminal for Windows.**

A tool for connecting to a serial port for Windows, which can be integrated as a tab in the Windows Terminal.

## ✨ Features

* **Windows Terminal Integration**: Seamlessly runs as a native tab within Windows Terminal for a modern and unified command-line experience.
* **Auto Keyword Highlighting**: Automatically detects and colorizes crucial information in the serial data stream to significantly improve readability:
  * **Red**: Errors and warnings (e.g., `error`, `failed`, `shutdown`).
  * **Green**: Success and operational statuses (e.g., `enabled`, `connected`, `ok`).
  * **Yellow/Cyan**: Network identifiers (IPs, MAC addresses) and network configuration terms.
  * Your own rule sets (keywords or regular expressions) in `highlight.json`, reloaded while a session is open.
* **On-the-Fly Hotkeys**: Quickly manage your active session using convenient shortcuts (press `Ctrl + ]`, then `e` for local echo, `i` for port info, or `h` for the help menu).
* **Session Logs and Timestamps**: Log what the device sends to a plain text file, with the time on each line, and show the time at the start of each line on screen (`Ctrl + ]` then `l` or `t`).
* **On-Connect Commands**: Type a few commands to the device once the port is open (e.g. `dmesg -n 8`), from a profile or `--on-connect`.
* **Line Control**: Send a break, toggle DTR and RTS, slow down pastes for devices with a small receive buffer, and change the baud rate or frame without closing the port (`Ctrl + ]` then `b`, `d`, `s` or `p`).
* **Command Line**: Open a port directly, e.g. `winserial COM5:115200`, and list the ports with their names and USB ids.
* **High Performance & Stability**: Built with C++ and utilizes the `boost::asio` library for reliable, asynchronous serial port communication.
* **Profiles and a Port Picker**: Save each device's port and settings as a profile; pick a profile, a plugged-in port (with its driver name and USB id) or a recent connection from a keyboard-driven list that updates when adapters are plugged in.
* **Easy Installation**: A portable zip, or an installer (`WinSerial-setup-x.x.x.exe`) for your account only (no administrator rights) that can add WinSerial to your `PATH` and your profiles to the Windows Terminal menu.

![WinSerial-Demo](assets/screenshots/WinSerial-Demo.gif)

## 📖 Usage

### Installation

Choose one of the following installation methods that best suits your needs:

#### **Installer (Recommended)**

1. Install [Windows Terminal](https://github.com/microsoft/terminal/releases) (already there on Windows 11) or get it from the Microsoft Store.
2. Download and run the latest WinSerial installer (`WinSerial-setup-x.x.x.exe`) from the [Releases](https://github.com/winserial/WinSerial/releases) page.
   It installs for your account only, in `%LOCALAPPDATA%\Programs\WinSerial`, without administrator
   rights. Options: add WinSerial to your `PATH`, add WinSerial and your profiles to the Windows
   Terminal menu (`--wt-install`).
3. Open Windows Terminal and choose **WinSerial** from the menu, or run `winserial` in PowerShell or Command Prompt.

**Upgrading from WinSerial 1.x:** 1.x was installed for all users in `Program Files`. The installer
finds it and offers to remove it first (Windows asks for administrator rights); if you say no, setup
stops, so that two `WinSerial.exe` never end up on your `PATH`. Your 1.x settings become the first
recent connection in the picker, and the old **WinSerial** entry in Windows Terminal's settings is
replaced by the new menu entries. Uninstalling WinSerial 2 keeps your profiles and settings
(`%APPDATA%\WinSerial`).

#### **Portable**

1. Download the latest portable package (`WinSerial-portable-x.x.x.zip`) from the [Releases](https://github.com/winserial/WinSerial/releases) page.
2. Extract the archive and run `WinSerial.exe`.
3. Optional: `WinSerial.exe --wt-install` adds it to the Windows Terminal menu (see below).

### Command line

```text
winserial                               Choose a profile, a port or a recent connection
winserial --dialog                      Start with the connect dialog (as WinSerial 1.x)
winserial [options] COM5[:baud[:frame]] Open a port, e.g. COM5, COM5:115200, COM5:9600:7E1
winserial [options] <profile>           Open a saved profile; options override its values

  -b, --baud <n>          Baud rate (default 115200)
  --frame <8N1>           Data bits (5-8), parity (N, O, E, M, S), stop bits (1, 1.5, 2); default 8N1
  --flow <mode>           Flow control: none (default), xonxoff, rtscts
  --echo                  Local echo: edit a line locally, send it with Enter; --no-echo
  --enter <cr|lf|crlf>    What the Enter key sends (default cr)
  --no-reconnect          Exit when the port is lost, instead of waiting for it to come back
                          and reopening it (the default); --reconnect
  --dtr <on|off>          DTR when the port opens (default on; Ctrl+] d toggles it)
  --rts <on|off>          RTS when the port opens (default on; Ctrl+] s toggles it)
  --paste-delay <ms>      Pause after each character sent, for devices that lose bytes
                          when you paste (0-1000, default 0)
  --highlight <sets>      Highlight rule sets, comma separated (default: default)
  --no-highlight          Turn off keyword highlighting (Ctrl+] f turns it on)
  --log                   Log the session to %LOCALAPPDATA%\WinSerial\logs (--no-log: off;
                          Ctrl+] l turns it on and off)
  --log-no-timestamps     Leave out the time on each log file line (on by default)
  --timestamps            Show the time at the start of each line on screen (Ctrl+] t)
  --on-connect <command>  Type a command to the device once the port is open; repeat for
                          more (--no-on-connect: skip the profile's)
  --list-ports            List the COM ports with their names and USB ids
  -V, --version           Show version
  -h, --help              Show this help
```

```text
> winserial --list-ports
COM3    USB Serial Port   USB 0403:6015 serial FT12AB34
COM6    Prolific USB-to-Serial Comm Port   USB 067B:2303
```

Exit codes: `0` after `Ctrl+]` `x` (or Esc / Cancel in the picker and the dialog), `1` for other
errors (e.g. a file that cannot be saved), `2` for a wrong command line or an unknown profile
(also `--delete` of one), `255` when the port cannot be opened, or is lost and does not come back
(see below; also when you stop waiting for it with Esc or `Ctrl+]` `x`).

### When the port goes away

When the device goes away (USB adapter unplugged, a board with a USB serial port that reboots),
WinSerial waits for it to come back and opens it again with the same settings, in the same tab:

```text
[winserial] connection to COM3 lost: the device was unplugged or the port was closed
[winserial] waiting for COM3 (4 s) - Enter: try now, Esc: stop - COM3 does not exist
[winserial] reopened COM3 after 6 s (115200 8N1)
```

The port is tried every second; the waiting line is replaced by the reopened one, which says how
long the port was gone. A USB adapter with a serial number (e.g. FTDI) that comes back
under another COM number is found there (`COM3 is back as COM7`). **Esc** stops waiting (exit
code `255`). `--no-reconnect` (or **Auto-reconnect** off in a profile) exits at once instead.
`Ctrl+]` `r` closes the port and opens it again at any time, e.g. after a driver hiccup.

> **Linux boards:** unplugging the adapter looks like a BREAK to the board's serial console, so
> the first key typed after it may be taken as a Magic SysRq command (`b` reboots the board).
> Wait a few seconds before typing, or turn SysRq off (`sysctl kernel.sysrq=0`).

### Windows Terminal

```powershell
winserial --wt-install      # add WinSerial and your profiles to the Windows Terminal menu
winserial --wt-uninstall    # remove them
```

`--wt-install` writes a [JSON fragment](https://learn.microsoft.com/windows/terminal/json-fragment-extensions)
(`%LOCALAPPDATA%\Microsoft\Windows Terminal\Fragments\WinSerial\winserial.json`): a **WinSerial**
entry that opens the picker, and a **WinSerial: &lt;name&gt;** entry for each profile, which
follows your profiles when you save or delete them (a profile can set its tab color, see
[docs/profiles.md](docs/profiles.md)). Open a new Windows Terminal window to see them.

Windows Terminal keeps a small entry for each of these in its `settings.json`, and WinSerial
changes those entries in two cases only (a backup is saved next to it as
`settings.json.winserial.bak`; the rest of the file is left as it is):

- Terminal remembers every entry it has seen. If a profile id comes back after it was deleted
  (added again, imported, or another profile renamed to it), Terminal would take the entry as
  deleted by you and hide it, so WinSerial puts Terminal's entry back. An entry you delete in
  Terminal's settings stays deleted.
- Terminal keeps the name an entry had when it first saw it, and that copy wins over the fragment.
  So when you change a profile's name, WinSerial sets the new name there too. A name you give an
  entry in Terminal's settings stays until you change the WinSerial profile's name.

If an entry is still missing from the menu or has an old name, run `winserial --wt-uninstall` and
then `winserial --wt-install` (with no fragment before, every name is set again).

Apart from those entries, `settings.json` is changed only once: the **WinSerial** entry
that WinSerial 1.x added there is removed (only that entry; a backup is saved next to it as
`settings.json.winserial-1x.bak`), so the menu does not show WinSerial twice. If 1.x's
uninstaller also removed the line Windows Terminal keeps for the new **WinSerial** entry (Windows
Terminal then hides that entry for good), `--wt-install` puts that line back.

### Profiles

```powershell
winserial --save pi4 COM3 --baud 115200 --name "Pi4 console"   # save a port and its settings
winserial pi4                                                   # open it
winserial --list                                                # profiles and recent connections
winserial --delete pi4
```

Profiles are kept in `%APPDATA%\WinSerial\profiles.json`, recent connections in `history.json`
next to it. On the first start, the settings WinSerial 1.x saved in the Registry become the first
recent connection. See [docs/profiles.md](docs/profiles.md).

### The picker

Run `winserial` with no port (or open the **WinSerial** tab in Windows Terminal) to choose what to open:

```text
 WinSerial — select a port                                                    Filter: _

  PROFILES
  > Pi4 console   COM3  115200 8N1                  [default,kernel]
    modem         COM9  9600 8N1                    not plugged in
  PORTS
    COM3          USB Serial Port                   USB 0403:6015 FT12AB34
    COM6          Prolific USB-to-Serial Comm Port  USB 067B:2303
  RECENT
    COM6          57600 8N1  2026-12-01T10:00:00Z

 ↑/↓ move  Enter open  type to filter  Ctrl+N new  Ctrl+E edit  Ctrl+S save as profile  Del delete  Esc quit
```

- **Enter** on a profile opens it with its saved settings; on a recent connection, opens it as it
  was last time; on a port, opens the connect dialog to choose the settings first (filled with the
  settings that port had last time, 115200 8N1 the first time).
- **Type to filter** by any word (name, port, driver name, USB id). Type a port such as
  `COM5:9600:7E1` and press Enter to open it directly. The first **Esc** clears the filter, the
  second quits.
- The port list updates by itself when a USB adapter is plugged in or removed; profiles whose
  port is not plugged in are dimmed.
- **Ctrl+N** (new, pre-filled from the selected port), **Ctrl+E** / **F2** (edit a profile) and
  **Ctrl+S** (save the selected port or recent connection as a profile) open the profile dialog.
- **Delete** removes a profile (asks first).

The connect dialog and the profile dialog have the same fields:

| Field | |
|---|---|
| Port | Choose from the list (driver names) or type, e.g. `COM5` |
| Save as profile: Name, Profile ID | The name follows the port (`COM3`) and the ID follows the name (`port-com3`) until you change them: `winserial <ID>` opens the profile. An ID cannot look like a port name (`com3`), so `winserial com3` always means the port |
| Baud rate, Data bits, Parity, Stop bits, Flow control | Checked in the dialog (e.g. 1.5 stop bits need 5 data bits) |
| Enter sends, Local echo | What Enter sends (CR, LF, CR LF); line mode for devices that do not echo |
| Auto-reconnect | Wait for the port to come back when it is lost (on by default) |
| Show timestamps on screen | The time at the start of each line (`Ctrl+]` `t`) |
| Log the session to a file, with times on each line | Session log from the start (`Ctrl+]` `l`) |
| Highlight sets | Rule sets from `highlight.json`, e.g. `default,kernel` |
| Type after opening | Commands typed to the device once the port is open, one per line (first open only) |

DTR/RTS on open and the paste delay are not in the dialog: set them in `profiles.json` or on the
command line, or for the session with `Ctrl+]` `p`. Saving a profile from the dialog keeps them.

- **Connect dialog** (Enter on a port, `--dialog`): **Save as profile** is off, so Name and Profile
  ID are not used. **Connect** (Enter) opens the port; with **Save as profile** checked, it saves
  the profile first.
- **Profile dialog** (Ctrl+N, Ctrl+E, Ctrl+S): **Save as profile** is on. **Save** goes back to the
  picker, **Save & Connect** (Enter) saves and opens it. Unchecking **Save as profile** turns it
  into a connect: Save is disabled and Save & Connect becomes Connect (nothing is saved).

`winserial --dialog` starts with the connect dialog, filled with the last connection, as
WinSerial 1.x started with its settings dialog; Cancel there quits.

### Break, DTR/RTS and port settings in a session

- `Ctrl+]` `b` sends a break (TX held low for 250 ms), e.g. for Magic SysRq on a Linux console
  (`Ctrl+]` `b` then `h` shows the SysRq help) or a bootloader that waits for one.
- `Ctrl+]` `d` / `Ctrl+]` `s` toggle DTR / RTS. Many boards with a USB serial bridge (ESP32,
  Arduino) reset or enter their bootloader on these lines; `--dtr off` / `--rts off` (or
  `"dtr": false` in a profile) opens the port with them off. With RTS/CTS flow control the driver
  drives RTS.
- `--paste-delay 5` (or `"pasteDelayMs": 5`) waits 5 ms after each character sent, for devices
  that lose characters when you paste a long command.
- `Ctrl+]` `p` opens a dialog with the baud rate, frame, flow control, Enter, DTR/RTS and paste
  delay of the open port; **Apply** changes them without closing it (the port keeps being read
  while the dialog is open). The changes last for the session, also after a reconnect; an Apply
  while the port is gone is applied when it is reopened. The profile is not changed.

### Session log, timestamps and on-connect commands

`--log` (or **Log the session to a file** in a profile, or `Ctrl+]` `l` at any time) writes what
the device sends, including the echo of what you type, to
`%LOCALAPPDATA%\WinSerial\logs\<profile or port>-YYYYMMDD-HHMMSS.log`. The log is plain text:
colors and other escape sequences are left out, full-screen apps (`vi`, `less`) are only noted,
and each line starts with the time it arrived (`--log-no-timestamps` leaves it out). Each
`Ctrl+]` `l` that turns the log on starts a new file. The file can be read while it is written
(`Get-Content -Wait`, an editor). A line longer than 16 KB (binary data, no line ends) is written in
pieces. When the file cannot be written (disk full, drive removed), the log stops and the session
says so. A lost and reopened port is noted in the same file:

```text
# WinSerial session log: Pi4 console (COM3) 115200 8N1, started 2026-12-02 15:40:10
[15:40:10.840] U-Boot 2024.01
[15:40:11.390] --- connection to COM3 lost: the device was unplugged or the port was closed ---
[15:40:13.410] --- reopened COM3 after 2 s ---
```

`--timestamps` (or `Ctrl+]` `t`) shows `[HH:MM:SS.mmm]` in gray at the start of each line on
screen, never inside a full-screen app.

`--on-connect "dmesg -n 8"` (repeat it for more commands, or list them in a profile) types each
command and Enter to the device once the port is open and the device has been quiet for half a
second (at most 3 seconds after opening). It runs on the first open only, not after a reconnect:
the device's console is usually still where it was, e.g. in a running command.

### Hotkeys

Press `Ctrl+]`, then one of these keys, with or without `Ctrl` (`Ctrl+]` `i` and `Ctrl+]` `Ctrl+I`
both show the info):

| Key | Action |
|---|---|
| `h` or `?` | Help |
| `f` | Toggle keyword highlighting |
| `e` | Toggle local echo (line mode: edit a line locally, send it with Enter) |
| `l` | Session log to a file on/off (each time on: a new file) |
| `t` | Timestamps on screen on/off |
| `b` | Send a break (250 ms) |
| `d` / `s` | Toggle DTR / RTS |
| `p` | Port settings (baud rate, frame, flow control, Enter, DTR/RTS, paste delay) without closing the port |
| `i` | Port and session info (port name, settings, control lines, auto-reconnect, log file, bytes received and sent) |
| `r` | Close the port and open it again (while waiting for a lost port: try now) |
| `x` | Close the port and exit |
| `Ctrl+]` | Send `Ctrl+]` to the device |

Toggles last for the session; saved profiles are not changed.

> **Note:** WinSerial 1.x used `Ctrl+A` instead of `Ctrl+]`.

### Highlight Keywords

WinSerial features an **Auto Keyword Highlighting** system that intelligently scans the incoming serial data stream and colorizes specific keywords on the fly. This helps you quickly identify critical system states, network parameters, and potential errors without manually parsing walls of text.

*Note: Keyword matching is case-insensitive.*

| Color | Description | Keywords |
| :--- | :--- | :--- |
| 🔴 **Red** <br>*(Errors & Failures)* | Highlights warning states, errors, and disconnections. | `error`, `failed`, `no`, `down`, `disabled`, `unknown`, `fault`, `shutdown`, `disconnected`, `denied`, `refused`, `problem`, `failure` |
| 🟢 **Green** <br>*(Success & Enabled)* | Highlights successful operations and active states. | `enabled`, `connected`, `up`, `yes`, `ok`, `success` |
| 🟡 **Yellow** <br>*(Network Identifiers)* | Highlights network addresses and topology terms for easy tracking. | `localhost`, `vlan`<br>**Patterns:** IPv4 Addresses, MAC Addresses |
| 🔵 **Cyan** <br>*(Config & Commands)* | Highlights common network equipment commands and configuration terms. | `ip address`, `show`, `interface`, `route`, `spanning-tree` |

Highlighting never breaks the device's own colors or escape sequences, adds no visible typing
delay, and pauses while a full-screen app (vim, less, htop) uses the alternate screen.

### Custom rules

Put your own rule sets in `%APPDATA%\WinSerial\highlight.json`; WinSerial reloads the file while
a session is open. See [docs/highlight-rules.md](docs/highlight-rules.md).

```powershell
winserial --init-rules                          # create a commented starter file
winserial --check-rules                         # validate it and preview the colors
winserial --highlight default,kernel COM5       # 'kernel' (boot messages) is in the starter file
```

## 👨‍💻 Development

See [docs/PLAN.md](docs/PLAN.md) for the 2.x plan, decisions and milestones.

### Prerequisites

- **Visual Studio 2022 or newer** with the "Desktop development with C++" workload
- **CMake** 3.21 or newer on `PATH`
- **vcpkg**, with the `VCPKG_ROOT` environment variable set to its folder

### Build and test

```powershell
git clone https://github.com/winserial/WinSerial.git
cd WinSerial
cmake --preset default          # first run builds dependencies with vcpkg
cmake --build --preset release
ctest --preset release
.\build\Release\WinSerial.exe --version
```

The build uses the `x64-windows-static` vcpkg triplet and the static MSVC runtime, so
`WinSerial.exe` runs without extra DLLs. Local builds report version `0.0.0-dev`.

### Release

Merge `develop` into `main`, then tag `main`; the release workflow builds, tests and publishes
the installer, the portable zip and `SHA256SUMS.txt`. The version comes from the tag. Before a
final release, run the manual checks in [docs/release-checklist.md](docs/release-checklist.md)
on the release candidate.

`scripts\tag.ps1` picks the next tag from the [Conventional Commits](https://www.conventionalcommits.org)
since the last release (`feat:` → minor, otherwise patch; `!` / `BREAKING CHANGE` → major) and checks
that the commit is on `main` and its CI is green:

```powershell
.\scripts\tag.ps1 -DryRun                    # show the tag that would be created, and why
.\scripts\tag.ps1 -Version 2.0.0-rc1 -Push   # choose the version yourself
```

Without `-Push` the tag is only created locally. The same is available on GitHub: Actions →
**Tag release** → Run workflow (dry run by default); it creates the tag and runs the release.

To package locally (needs Inno Setup 6):

```powershell
cmake --preset default "-DWINSERIAL_VERSION=2.0.0-rc1"   # quotes needed in PowerShell
cmake --build --preset release
.\scripts\package.ps1 -Version 2.0.0-rc1                 # -> build\dist
```

`WINSERIAL_VERSION` is a CMake cache variable: reconfigure with `"-DWINSERIAL_VERSION=0.0.0-dev"` afterwards.

### End-to-end tests

`ctest` also runs the scripts in `tests\e2e`: each starts a fake device (`fake-device.ps1`) on a
named pipe and drives WinSerial (`--test-pipe`) in a pseudo console, so no serial port is needed.
Each script gets its own settings, log and Windows Terminal folders under `build\e2e`, so your
own profiles, logs and Windows Terminal are never touched. Scripts in `tests\e2e\device` need a real
Linux serial console:

```powershell
.\tests\e2e\run.ps1 -Script tests\e2e\basic-session.txt
.\tests\e2e\run.ps1 -Script tests\e2e\device\basic-shell.txt -Port COM3
```

### Layout

```text
src/
  main.cpp          entry point
  app/              session (port <-> console bridge, Ctrl+] commands, reconnect), picker flow, open plan, commands
  cli/              command-line parsing
  config/           profiles.json, history.json, highlight.json, import of the 1.x Registry settings
  console/          console modes, raw input thread, UTF-8 safe output
  highlight/        VT scanner, PCRE2 rule engine, highlighter
  log/              session log files (plain text lines) and on-screen timestamps
  serial/           port or test pipe, line settings, port list, local echo (line mode)
  picker/           picker (TUI), the Win32 profile and port settings dialogs
  util/             UTF-8 helpers, folders
  wt/               Windows Terminal fragment, removal of the 1.x settings.json entry
  resources/        icon, profile dialog, version info, application manifest
tests/              Catch2 unit tests and PowerShell checks (run with CTest)
tests/e2e/          end-to-end scripts: WinSerial against a fake device on a named pipe
tools/conpty-run/   test driver: runs WinSerial in a pseudo console and checks its output
cmake/              Version.h template
installer/          Inno Setup script
scripts/            packaging, release tagging
docs/PLAN.md        plan, decisions, milestones
```

## License

MIT, see [LICENSE](LICENSE).

WinSerial 1.x (up to v1.7.2) and the git history before 2.0 contain code from
[SerialPortForWindowsTerminal](https://github.com/Zhou-zhi-peng/SerialPortForWindowsTerminal)
under the Apache License 2.0. WinSerial 2.x no longer contains any of it.

## Acknowledgements

This project started as a fork of [SerialPortForWindowsTerminal](https://github.com/Zhou-zhi-peng/SerialPortForWindowsTerminal);
2.x is a rewrite. Many thanks to the original author for the excellent foundation.
