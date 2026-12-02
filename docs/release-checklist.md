# Release checklist

Manual checks before a final release (`vX.Y.Z`), on the installer of the release candidate
(`vX.Y.Z-rcN`) downloaded from GitHub. CI already runs the unit and end-to-end tests; these are
the checks it cannot do: real ports, real boards, the installer and Windows Terminal.

Record the result (date, candidate, hardware, anything odd) in the milestone of `docs/PLAN.md`.

## Hardware

| | Setup | Check |
|---|---|---|
| H1 | USB-UART adapter with TX and RX wired together (loopback) | Typed text comes back once; `Ctrl+]` `e` (local echo) shows each line twice; `Ctrl+]` `i` counts the bytes sent and received |
| H2 | MCU board debug UART (e.g. 115200 8N1) | Boot log readable, highlighting on (`errors` red, IPs yellow); `Ctrl+]` `f` turns it off and on |
| H3 | Linux board serial console | Shell prompt and colors (`ls --color`) kept; `less` and `vi` open, scroll and quit without leftover colors or broken lines; `--highlight default,kernel` colors the boot messages after a `reboot` |
| H4 | Any adapter, during a session | Unplug the USB cable: the session says the device was unplugged and waits; plug it back: the session goes on in the same tab. Unplug again and press Esc: exit code `255`. With `--no-reconnect`: exits with `255` at once. In the picker, the port leaves and comes back in the Ports list without restarting it |
| H4b | Adapter with a serial number (FTDI), during a session | Unplug it and plug it into another USB port so it gets another COM number: `COM3 is back as COM7`, the session goes on |
| H5 | Board at 921600 baud | A long log dump (e.g. `dmesg` a few times, or a 1 MB file with `cat`) shows no lost or mixed-up lines and no lag after it ends |
| H7 | Linux board console, `--log --timestamps --on-connect "uname -a"` | `uname -a` is typed once the port opens; times on screen in gray; unplug and replug while logging: same tab, same log file with `--- connection to COM3 lost ... ---` and `--- reopened COM3 after N s ---`, and `uname -a` is not typed again. `Ctrl+]` `l` closes the file and `Ctrl+]` `l` starts a new one; the file has no escape sequences |
| H8 | Linux board console; a board that resets on DTR/RTS (ESP32 / Arduino) | `Ctrl+]` `b` then `h`: the kernel prints `sysrq: HELP`. `Ctrl+]` `d` / `s` reset the ESP32 (or not, with `--dtr off --rts off` on open). `Ctrl+]` `p`: change 115200 to 9600 and Apply: garbage until the device is also at 9600, back to 115200: readable again, without a reopen; output keeps coming while the dialog is open; `Ctrl+]` `i` shows the new settings. `--paste-delay 5`: a long pasted line arrives complete |
| H6 | Two adapters | Picker lists both with driver names and USB ids; a profile whose port is not plugged in is dimmed; two WinSerial tabs on two ports at once |

**H4 and Linux boards:** unplugging the adapter pulls the board's RX line low, which a Linux
serial console reads as a BREAK. The next character typed within about 5 seconds is then taken as
a Magic SysRq command: Enter only prints `sysrq: HELP : ...`, but `b` reboots, `c` crashes and `o`
powers off the board. This is the kernel, not WinSerial (it never sends a BREAK). Wait a few
seconds after plugging back in before typing, or turn SysRq off on lab boards
(`sysctl kernel.sysrq=0`).

## Installer and Windows Terminal

| | Check |
|---|---|
| I1 | Upgrade over the last 1.x release: setup offers to remove 1.x (UAC); **No** stops setup, **Yes** removes 1.x and installs |
| I2 | Upgrade over the previous 2.x release: no question, profiles and history kept |
| I3 | Windows Terminal menu: one **WinSerial** entry (opens the picker) and one **WinSerial: &lt;name&gt;** per profile; saving or deleting a profile updates it (new Terminal window); renaming a profile that Terminal already showed changes its name in the menu too; a name given to an entry in Terminal's settings stays when other profiles are saved; a deleted profile id saved again shows up again. Names already out of step are fixed by `--wt-uninstall` then `--wt-install`, not by saving |
| I4 | `winserial --version` in a new PowerShell window shows the release version (PATH task) |
| I5 | Uninstall: the Terminal entries and the PATH entry are gone, `%APPDATA%\WinSerial` is kept; reinstall works |
| I6 | Portable zip: `WinSerial.exe` runs from the extracted folder without installing anything |

## Release

1. All checks pass, or the problems found are fixed and released as a new candidate (`-rcN+1`)
   and the affected checks are run again.
2. `develop` merged into `main` (merge commit, not squash), CI green.
3. `.\scripts\tag.ps1 -Version X.Y.Z -DryRun`, then `-Push`.
4. Download the release, check `SHA256SUMS.txt`, install it once more.
