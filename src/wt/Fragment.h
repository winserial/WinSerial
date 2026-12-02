// SPDX-License-Identifier: MIT
// Windows Terminal integration through a JSON fragment (from WinSSH): one "WinSerial" profile
// (opens the picker) plus one WT profile per WinSerial profile, so they show up in the WT menu.
// settings.json only gets Terminal's own stubs for those entries fixed when they enter the fragment
// or their name changes (see WriteFragment, wt/TerminalSettings) and the one-time 1.x cleanup
// (wt/LegacyProfile).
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

// Name of the WT entry for a profile: "WinSerial: <name, or id when it has none>".
std::string EntryName(const config::Profile &profile);

// Fragment JSON for the given profiles, launching `exePath`.
std::string BuildFragment(const std::vector<config::Profile> &profiles, const std::filesystem::path &exePath);

// Full path of the running WinSerial.exe.
std::filesystem::path CurrentExePath();

// Writes the fragment for these profiles with the running exe's path. Then, in Windows Terminal's
// settings.json (wt::UpdateTerminalStubs), puts back the stubs of entries entering the fragment that
// Terminal would hide, and renames those whose entry name changed; without an old fragment
// (--wt-install, or after --wt-uninstall) every entry counts as renamed. That step never fails the
// write: its outcome goes to `note` (entries put back or renamed, or why settings.json could not be
// changed), empty when there is nothing to say.
bool WriteFragment(const std::vector<config::Profile> &profiles, std::string *error, std::string *note = nullptr);
bool RemoveFragment(std::string *error);
bool IsInstalled();

// After profiles change: rewrites the fragment only if it is installed (--wt-install or the
// installer). Returns an error message (or the note from WriteFragment), or empty.
std::string SyncIfInstalled(const std::vector<config::Profile> &profiles);

} // namespace winserial::wt
