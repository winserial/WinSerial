// SPDX-License-Identifier: MIT
// One-time cleanup of the profile WinSerial 1.x added to Windows Terminal's settings.json
// (docs/PLAN.md, section 7.2). 2.x adds its entries through a fragment (wt/Fragment), so the old
// entry would show up as a second "WinSerial" in the menu, starting the old exe.
//
// Only objects in "profiles"."list" (or a "profiles" array) whose "name" is exactly "WinSerial" and
// whose "commandline" runs a WinSerial.exe are removed. The rest of the file is kept byte for byte
// (comments, formatting, order): the object is cut out of the text, not re-serialized
// (wt/Jsonc). The stubs Windows Terminal keeps for WinSerial's fragment entries are handled in
// wt/TerminalSettings.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace winserial::wt
{

struct LegacyRemoval
{
    bool ok = false;
    std::string text;  // the new file content (ok == true)
    int removed = 0;   // number of profiles removed
    std::string error; // ok == false: why the file was not understood (it must not be changed)
};

LegacyRemoval RemoveLegacyProfiles(std::string_view settingsJson);

struct LegacyCleanup
{
    std::filesystem::path path;
    int removed = 0;
    bool restoredPicker = false;  // the picker's stub was put back (see below)
    std::filesystem::path backup; // copy of the file before the change
    std::string error;
};

// Removes the 1.x profile from every settings.json found, and puts back the stub of 2.x's picker
// ("WinSerial") when 1.x's uninstaller removed it while Terminal's state.json still remembers it
// (Terminal would hide the picker for good otherwise). A file is only rewritten when something
// changed, after a backup next to it (settings.json.winserial-1x.bak). wt::WriteFragment puts the
// picker's stub back too when the picker enters the fragment (wt/TerminalSettings); whichever runs
// first adds it, the other finds it there.
std::vector<LegacyCleanup> RemoveLegacyProfilesFromSettings();

} // namespace winserial::wt
