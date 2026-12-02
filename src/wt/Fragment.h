// SPDX-License-Identifier: MIT
// Windows Terminal integration through a JSON fragment (from WinSSH): one "WinSerial" profile
// (opens the picker) plus one WT profile per WinSerial profile, so they show up in the WT menu.
// settings.json is never edited for this; see wt/LegacyProfile for the one-time 1.x cleanup.
// https://learn.microsoft.com/windows/terminal/json-fragment-extensions
#pragma once

#include "config/Profiles.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace winserial::wt
{

// Name-based UUID (version 5, SHA-1) in WinSerial's own namespace, as "{xxxxxxxx-xxxx-...}".
// Stable for the same name, so WT keeps a user's per-profile overrides across rewrites.
std::string GuidV5(std::string_view name);

// GUID of the WT profile for a WinSerial profile id (ids are not case-sensitive), or of the base
// "WinSerial" profile when `profileId` is empty.
std::string ProfileGuid(std::string_view profileId);

// %LOCALAPPDATA%\Microsoft\Windows Terminal\Fragments\WinSerial (or %WINSERIAL_WT_FRAGMENTS_DIR%).
std::filesystem::path FragmentDir();
std::filesystem::path FragmentPath(); // ...\winserial.json

// Fragment JSON for the given profiles, launching `exePath`.
std::string BuildFragment(const std::vector<config::Profile> &profiles, const std::filesystem::path &exePath);

// Full path of the running WinSerial.exe.
std::filesystem::path CurrentExePath();

// Writes the fragment for these profiles with the running exe's path.
bool WriteFragment(const std::vector<config::Profile> &profiles, std::string *error);
bool RemoveFragment(std::string *error);
bool IsInstalled();

// After profiles change: rewrites the fragment only if it is installed (--wt-install or the
// installer). Returns an error message, or empty.
std::string SyncIfInstalled(const std::vector<config::Profile> &profiles);

} // namespace winserial::wt
