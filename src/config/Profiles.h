// SPDX-License-Identifier: MIT
// Saved ports in %APPDATA%\WinSerial\profiles.json and recent connections in history.json
// (docs/PLAN.md, section 5; file handling from WinSSH).
#pragma once

#include "serial/Settings.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace winserial::config
{

struct Profile
{
    std::string id;   // what you type: winserial <id>
    std::string name; // display name (defaults to id)
    std::string port; // "COM5"
    serial::LineSettings settings;
    bool localEcho = false;
    serial::EnterMode enter = serial::EnterMode::Cr;
    bool autoReconnect = true;          // wait for the port to come back when it is lost
    serial::ControlLines lines;         // "dtr", "rts": state when the port opens
    unsigned pasteDelayMs = 0;          // pause after each character sent
    bool logEnabled = false;            // "log": { "enabled": ... } session log to a file
    bool logTimestamps = true;          // "log": { "timestamps": ... } time at the start of each logged line
    bool screenTimestamps = false;      // time at the start of each output line on screen
    std::vector<std::string> onConnect; // commands typed to the device once the port is open
    std::vector<std::string> highlight; // rule sets; empty = "default"
    std::string extraJson;              // fields WinSerial does not know yet, kept when saving
};

// 1-64 characters: letters, digits, '.', '_', '-'; must not start with '-' or look like a port
// name ("COM" + digit), so `winserial <id>` and `winserial COM5` are never ambiguous.
bool IsValidProfileId(std::string_view id);

struct ProfileFile
{
    std::vector<Profile> profiles;
    std::vector<std::string> errors; // invalid entries are skipped
    bool fileFound = false;
};

// Comments allowed; errors name the entry ("profiles[1] ('pi4'): ...").
ProfileFile ParseProfiles(std::string_view json);
ProfileFile LoadProfiles(const std::filesystem::path &path);
// `previous`: the file's current text; its top-level keys other than "version" and "profiles"
// (e.g. "$schema") are kept. Comments are not: the file is written as plain JSON.
std::string SerializeProfiles(const std::vector<Profile> &profiles, std::string_view previous = {});
bool SaveProfiles(const std::filesystem::path &path, const std::vector<Profile> &profiles, std::string *error);

// Profile ids are not case-sensitive.
bool SameProfileId(std::string_view a, std::string_view b);
const Profile *FindProfile(const std::vector<Profile> &profiles, std::string_view id);
Profile *FindProfile(std::vector<Profile> &profiles, std::string_view id);

std::filesystem::path ProfilesPath();

// ---- Recent connections (history.json) ----

struct RecentEntry
{
    std::string port; // "COM5"
    serial::LineSettings settings;
    bool localEcho = false;
    std::string profileId;     // empty when opened without a profile
    std::string lastConnected; // UTC, ISO 8601 ("2026-12-01T10:30:00Z")
};

constexpr size_t kMaxRecent = 20;

std::vector<RecentEntry> ParseHistory(std::string_view json);
std::vector<RecentEntry> LoadHistory(const std::filesystem::path &path);
std::string SerializeHistory(const std::vector<RecentEntry> &recent);
bool SaveHistory(const std::filesystem::path &path, const std::vector<RecentEntry> &recent, std::string *error);

// Moves the entry to the front (same profile; or, without a profile, the same port: its settings
// are replaced) and keeps at most kMaxRecent entries.
void RecordRecent(std::vector<RecentEntry> &recent, RecentEntry entry);

std::string NowUtcIso();
std::filesystem::path HistoryPath();

} // namespace winserial::config
