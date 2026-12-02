// SPDX-License-Identifier: MIT
// One-time cleanup of the profile WinSerial 1.x added to Windows Terminal's settings.json
// (docs/PLAN.md, section 7.2). 2.x adds its entries through a fragment (wt/Fragment), so the old
// entry would show up as a second "WinSerial" in the menu, starting the old exe.
//
// Only objects in "profiles"."list" (or a "profiles" array) whose "name" is exactly "WinSerial" and
// whose "commandline" runs a WinSerial.exe are removed. The rest of the file is kept byte for byte
// (comments, formatting, order): the object is cut out of the text, not re-serialized.
//
// Also the other changes WinSerial makes to settings.json, with the same text surgery: putting back
// the picker's stub, and keeping the names of Terminal's stubs for WinSerial entries in step.
#pragma once

#include "config/Profiles.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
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

// Adds the stub Windows Terminal itself writes for a fragment profile ({"guid", "hidden": false,
// "name", "source": "WinSerial"}) at the end of the profile list, unless an entry with that guid is
// there already. removed == 1 when it was added. Same text surgery as above.
LegacyRemoval AddFragmentStub(std::string_view settingsJson, std::string_view guid, std::string_view name);

// True if Windows Terminal's state.json lists guid in "generatedProfiles": Terminal has seen that
// fragment profile, so a missing stub in settings.json means "deleted by the user" (hidden).
bool StateRemembersProfile(std::string_view stateJson, std::string_view guid);

// settings.json of each Windows Terminal variant that exists (Store, Preview, unpackaged), or only
// %WINSERIAL_WT_SETTINGS% when set (tests).
std::vector<std::filesystem::path> SettingsPaths();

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
// changed, after a backup next to it (settings.json.winserial-1x.bak).
std::vector<LegacyCleanup> RemoveLegacyProfilesFromSettings();

// Windows Terminal copies a fragment profile's name into its stub in settings.json ({"guid",
// "hidden", "name", "source": "WinSerial"}) the first time it sees it, and from then on the stub's
// name wins over the fragment's. So a renamed WinSerial profile would keep its old name in the menu.
//
// Sets "name" of every stub with "source": "WinSerial" whose guid (any case) is in `names` to the
// name given there, also when the user renamed it in Terminal: WinSerial's name always wins. Stubs
// without a "name" and other entries are left alone; nothing is added. removed = names changed.
LegacyRemoval SyncStubNames(std::string_view settingsJson,
                            const std::vector<std::pair<std::string, std::string>> &names);

struct StubSync
{
    std::filesystem::path path;
    int renamed = 0;
    std::filesystem::path backup; // copy of the file before the change
    std::string error;
};

// SyncStubNames for the picker and these profiles (names as in the fragment) in every settings.json
// found. A file is only rewritten when a name changed, after a backup next to it
// (settings.json.winserial.bak). Files without a change are not listed.
std::vector<StubSync> SyncStubNamesInSettings(const std::vector<config::Profile> &profiles);

} // namespace winserial::wt
