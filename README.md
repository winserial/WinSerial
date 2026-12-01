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
  * **Yellow/Cyan/Magenta**: Network identifiers (IPs, MAC addresses) and system configuration terms.
* **On-the-Fly Hotkeys**: Quickly manage your active session using convenient shortcuts (press `Ctrl + A` to enter command mode, then press `Ctrl + E` for echo mode, or `Ctrl + H` for the help menu).
* **High Performance & Stability**: Built with C++ and utilizes the `boost::asio` library for reliable, asynchronous serial port communication.
* **Smart Configuration Management**: Automatically saves your serial port settings (Baud Rate, Stop Bits, Word Length, etc.) to the Windows Registry, remembering your preferences for the next session.
* **Easy Installation**: Available as a portable application or a fully automated installer (`WinSerial-setup-x.x.x.exe`) that configures your system `PATH` and adds the WinSerial profile directly to your Windows Terminal settings.

![WinSerial-Demo](assets/screenshots/WinSerial-Demo.gif)

## 📖 Usage

### Installation

Choose one of the following installation methods that best suits your needs:

#### **Installer (Recommended)**

1. Download and install the latest [Windows Terminal](https://github.com/microsoft/terminal/releases) or from Microsoft Store.
2. Download and run the latest WinSerial installer (`WinSerial-setup-x.x.x.exe`) from the [Releases](https://github.com/winserial/WinSerial/releases) page.
3. Open Windows Terminal and launch a new **WinSerial** tab, or simply run the `WinSerial` command in PowerShell or Command Prompt.

#### **Portable**

1. Download the latest portable package (`WinSerial-portable-x.x.x.zip`) from the [Releases](https://github.com/winserial/WinSerial/releases) page.
2. Extract the archive and run `WinSerial.exe`.

### Connecting to a Serial Port

When launching WinSerial (either standalone or via Windows Terminal), a configuration dialog prompts you to set up the connection parameters:

![WinSerial Settings](assets/screenshots/WinSerial-Settings.png)

* **Port:** Select the target COM port from the dropdown menu.
* **Baud Rate:** Choose the communication speed (e.g., `9600`, `115200`).
* **Data Bits, Stop Bits, Parity, Flow Control:** Configure these settings based on your target device's specifications.
* **Echo Mode:** Toggle local echo `On` or `Off`.
* **Highlight:** Enable or disable automatic keyword color highlighting (e.g., green for successes, red for errors).

Click **OK** to establish the connection and launch the terminal session.

### Hotkeys

WinSerial features built-in hotkeys for on-the-fly configurations during an active session.

**Note:** You must press `Ctrl+A` first to enter **Command Mode**, followed by one of the action keys below:

* `Ctrl+A, Ctrl+F`: Toggle automatic Keyword Highlighting (`On` / `Off`).
* `Ctrl+A, Ctrl+E`: Toggle local Echo mode (`On` / `Off`).
* `Ctrl+A, Ctrl+I`: Display application version and information dialog.
* `Ctrl+A, Ctrl+H`: Display the help menu.
* `Ctrl+A, Ctrl+X`: Safely disconnect and exit the application.

### Highlight Keywords

WinSerial features an **Auto Keyword Highlighting** system that intelligently scans the incoming serial data stream and colorizes specific keywords on the fly. This helps you quickly identify critical system states, network parameters, and potential errors without manually parsing walls of text.

*Note: Keyword matching is case-insensitive.*

| Color | Description | Keywords |
| :--- | :--- | :--- |
| 🔴 **Red** <br>*(Errors & Failures)* | Highlights warning states, errors, and disconnections. | `error`, `failed`, `no`, `down`, `disabled`, `unknown`, `fault`, `shutdown`, `disconnected`, `denied`, `refused`, `problem`, `failure` |
| 🟢 **Green** <br>*(Success & Enabled)* | Highlights successful operations and active states. | `enabled`, `connected`, `up`, `yes`, `ok`, `success` |
| 🟡 **Yellow** <br>*(Network Identifiers)* | Highlights network addresses and topology terms for easy tracking. | `localhost`, `vlan`<br>**Patterns:** IPv4 Addresses, MAC Addresses |
| 🔵 **Cyan** <br>*(Config & Commands)* | Highlights common network equipment commands and configuration terms. | `ip address`, `show`, `interface`, `route`, `spanning-tree` |

## 👨‍💻 Development

WinSerial 2.0 is in progress: see [docs/PLAN.md](docs/PLAN.md) for the plan, decisions and milestones.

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
the installer, the portable zip and `SHA256SUMS.txt`. The version comes from the tag.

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

### Layout

```text
src/
  main.cpp          entry point
  app/              session (serial port <-> console, hotkeys), help texts
  config/           settings in the Registry (HKCU\SOFTWARE\WinSerial)
  highlight/        keyword highlighting
  serial/           port settings, port list
  ui/               settings and About dialogs
  resources/        icon, dialogs, version info, application manifest
tests/              Catch2 unit tests and PowerShell checks (run with CTest)
cmake/              Version.h template
installer/          Inno Setup script
scripts/            packaging, release tagging, Windows Terminal profile scripts
docs/PLAN.md        plan, decisions, milestones
```

## License

MIT, see [LICENSE](LICENSE), except the files marked `SPDX-License-Identifier: Apache-2.0`, which
contain code from [SerialPortForWindowsTerminal](https://github.com/Zhou-zhi-peng/SerialPortForWindowsTerminal)
and stay under the Apache License 2.0 ([LICENSES/Apache-2.0.txt](LICENSES/Apache-2.0.txt)).

## Acknowledgements

This project is a fork of [SerialPortForWindowsTerminal](https://github.com/Zhou-zhi-peng/SerialPortForWindowsTerminal).
Many thanks to the original author for the excellent foundation.
