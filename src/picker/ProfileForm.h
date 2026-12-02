// SPDX-License-Identifier: MIT
// Data behind the profile dialog: text fields as typed, validation, conversion to a Profile
// (same design as WinSSH's ProfileForm).
#pragma once

#include "config/Profiles.h"
#include "serial/PortList.h"

#include <optional>
#include <string>
#include <vector>

namespace winserial::picker
{

struct ProfileForm
{
    std::string name;
    std::string id;
    std::string port = "COM1"; // "COM5", or a port list entry "USB Serial Port (COM5)"
    std::string baud = "115200";
    int dataBits = 8;
    serial::Parity parity = serial::Parity::None;
    serial::StopBits stopBits = serial::StopBits::One;
    serial::FlowControl flow = serial::FlowControl::None;
    serial::EnterMode enter = serial::EnterMode::Cr;
    bool localEcho = false;
    bool autoReconnect = true;
    bool screenTimestamps = false;
    bool logEnabled = false;
    bool logTimestamps = true;
    std::string onConnect; // one command per line (CRLF or LF)
    std::string highlight; // comma-separated rule sets; empty = default
    std::string originalId; // id of the profile being edited; empty for a new one
};

ProfileForm FormFromProfile(const config::Profile &profile);
// A new profile from a recent entry or a port, with a suggested id.
ProfileForm FormFromRecent(const config::RecentEntry &recent, const std::vector<config::Profile> &existing);
ProfileForm FormFromPort(const std::string &port, const serial::LineSettings &settings,
                         const std::vector<config::Profile> &existing);

struct FormError
{
    int field = 0; // which field to focus (see FormField); 0 = none
    std::string message;
};

enum FormField
{
    kFieldId = 1,
    kFieldPort,
    kFieldBaud,
    kFieldDataBits,
    kFieldStopBits,
    kFieldHighlight,
    kFieldPasteDelay,
};

// "COM5", "com5" or "USB Serial Port (COM5)" -> "COM5"; empty when there is no port name.
std::string PortFromText(const std::string &text);

// Checks the form. `forSave` also requires a valid, unused id. Returns the first problem, if any.
std::optional<FormError> ValidateForm(const ProfileForm &form, const std::vector<config::Profile> &existing,
                                      bool forSave);

// Builds the profile from a valid form. `original` keeps fields the dialog does not show.
config::Profile ProfileFromForm(const ProfileForm &form, const config::Profile *original);

// The "Type after opening" box: one command per line, blank lines dropped.
std::vector<std::string> SplitCommands(const std::string &text);

// Ctrl+] p: the settings of the open port, changed without closing it.
struct PortSettings
{
    serial::LineSettings settings;
    serial::ControlLines lines;
    serial::EnterMode enter = serial::EnterMode::Cr;
    unsigned pasteDelayMs = 0;
};

struct PortSettingsForm
{
    std::string baud = "115200";
    int dataBits = 8;
    serial::Parity parity = serial::Parity::None;
    serial::StopBits stopBits = serial::StopBits::One;
    serial::FlowControl flow = serial::FlowControl::None;
    serial::EnterMode enter = serial::EnterMode::Cr;
    bool dtr = true;
    bool rts = true;
    std::string pasteDelay = "0"; // milliseconds
};

PortSettingsForm FormFromPortSettings(const PortSettings &current);
std::optional<FormError> ValidatePortSettings(const PortSettingsForm &form);
// From a valid form.
PortSettings PortSettingsFromForm(const PortSettingsForm &form);

// A unique profile id from a name or port: "Pi4 console" -> "pi4-console", "COM5" -> "port-com5"
// (an id cannot look like a port name: `winserial com5` opens the port).
std::string SuggestId(const std::string &nameOrPort, const std::vector<config::Profile> &existing);

} // namespace winserial::picker
