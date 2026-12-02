// SPDX-License-Identifier: MIT
// Waiting for a lost port to come back (docs/PLAN.md, M5; adapted from WinSSH's Reconnect).
// A serial port has no server to retry against: the port is tried again every second until it
// opens, or the user stops.
#pragma once

#include "serial/PortList.h"

#include <optional>
#include <string>
#include <vector>

namespace winserial::app
{

constexpr int kRetryIntervalMs = 1000;

enum class WaitChoice
{
    RetryNow, // the interval ran out, or the user pressed Enter / r / Ctrl+] r
    Stop,     // Esc, q, Ctrl+C, or Ctrl+] x
};

// Shows `status` on one line (replaced on every call) and waits up to `milliseconds` for a key.
// The console must be in raw input mode. Keys pressed here are consumed.
WaitChoice WaitBeforeRetry(const std::string &status, int milliseconds);

// The waiting line: "[winserial] waiting for COM3 (12 s) - Enter: try now, Esc: stop - COM3 does not exist"
std::string WaitingText(const std::string &port, int seconds, const std::string &reason);

// " after 68 s" for the reopened and stopped lines (the waiting line itself is erased); empty under
// a second, e.g. after Ctrl+] r on a port that opened at once.
std::string AfterText(int seconds);

// `text` cut to at most `columns` characters, ending in "..." when cut.
std::string FitWidth(const std::string &text, int columns);

// Puts the terminal back to normal after the device went away in the middle of something: resets
// colors, shows the cursor, turns off mouse reporting, bracketed paste and app keypad modes.
// `leaveAltScreen` adds "leave the alternate screen"; only pass true when the device was in it
// (vi, less), because that sequence also restores the cursor saved when it was entered.
std::string TerminalResetSequence(bool leaveAltScreen);

// The USB device behind a port, to find it again under another COM number (D8). Only devices
// with a serial number can be told apart from others of the same model.
struct PortIdentity
{
    std::string usbId;  // "0403:6015"
    std::string serial; // "FT12AB34"
    std::string usbInterface; // "B": the second UART of an FT2232 has the same serial number
    bool Known() const { return !usbId.empty() && !serial.empty(); }
};
PortIdentity IdentityOf(const std::vector<serial::PortInfo> &ports, const std::string &portName);

// The port the same USB device has now, if it is back under another name ("COM3" -> "COM7").
std::optional<std::string> FindMovedPort(const std::vector<serial::PortInfo> &ports, const PortIdentity &identity,
                                         const std::string &portName);

} // namespace winserial::app
