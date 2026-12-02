// SPDX-License-Identifier: MIT
#include "app/ProfileCommands.h"

#include "app/OpenPlan.h"
#include "config/JsonFile.h"
#include "config/Profiles.h"
#include "console/Console.h"
#include "util/Utf8.h"
#include "wt/Fragment.h"
#include "wt/LegacyProfile.h"

namespace winserial::app
{
namespace
{
using console::Print;
using console::PrintError;

std::string PathText(const std::filesystem::path &p)
{
    return util::WideToUtf8(p.wstring());
}

std::string Pad(const std::string &s, size_t width)
{
    return s.size() >= width ? s + " " : s + std::string(width - s.size(), ' ');
}

// Loads profiles; prints problems. Returns false when the file exists but has errors that would be
// lost by rewriting it (WinSerial refuses to save over a file it could not fully read).
bool LoadForEdit(config::ProfileFile &pf)
{
    pf = config::LoadProfiles(config::ProfilesPath());
    for (const auto &e : pf.errors)
        PrintError("winserial: " + PathText(config::ProfilesPath()) + ": " + e + "\n");
    if (!pf.errors.empty())
    {
        PrintError("winserial: fix profiles.json first; it was not changed.\n");
        return false;
    }
    return true;
}

bool Save(const std::vector<config::Profile> &profiles)
{
    std::string error;
    if (!config::SaveProfiles(config::ProfilesPath(), profiles, &error))
    {
        PrintError("winserial: " + error + "\n");
        return false;
    }
    // The Windows Terminal menu follows the profiles (only after --wt-install); not fatal.
    if (const std::string wtError = wt::SyncIfInstalled(profiles); !wtError.empty())
        PrintError("winserial: " + wtError + "\n");
    return true;
}

std::string Notes(const config::Profile &p)
{
    std::string notes;
    if (p.localEcho)
        notes += "  local echo";
    if (p.enter != serial::EnterMode::Cr)
        notes += "  enter " + serial::ToString(p.enter);
    if (!p.highlight.empty())
    {
        notes += "  highlight ";
        for (size_t i = 0; i < p.highlight.size(); ++i)
            notes += (i ? "," : "") + p.highlight[i];
    }
    return notes;
}

} // namespace

int RunSaveProfile(const cli::Options &options)
{
    if (!config::IsValidProfileId(options.profileId))
    {
        PrintError("winserial: '" + options.profileId +
                   "' is not a valid profile id (1-64 letters, digits, '.', '_' or '-'; not a port name).\n");
        return 2;
    }
    config::SettingsLock lock; // another tab may save at the same time
    config::ProfileFile pf;
    if (!LoadForEdit(pf))
        return 1;
    config::Profile *existing = config::FindProfile(pf.profiles, options.profileId);
    const config::Profile p = ProfileFromOptions(options, existing);
    const bool updated = existing != nullptr;
    if (existing)
        *existing = p;
    else
        pf.profiles.push_back(p);
    if (!Save(pf.profiles))
        return 1;
    Print(std::string(updated ? "Updated" : "Saved") + " profile '" + p.id + "': " + p.port + " " +
          serial::Describe(p.settings) + Notes(p) + "\nOpen it with: winserial " + p.id + "\n");
    return 0;
}

int RunDeleteProfile(const cli::Options &options)
{
    config::SettingsLock lock;
    config::ProfileFile pf;
    if (!LoadForEdit(pf))
        return 1;
    const config::Profile *p = config::FindProfile(pf.profiles, options.profileId);
    if (!p)
    {
        PrintError("winserial: no profile '" + options.profileId + "' (winserial --list shows them)\n");
        return 2; // like opening an unknown profile
    }
    const std::string id = p->id;
    pf.profiles.erase(pf.profiles.begin() + (p - pf.profiles.data()));
    if (!Save(pf.profiles))
        return 1;
    Print("Deleted profile '" + id + "'.\n");
    return 0;
}

int RunListProfiles()
{
    const auto pf = config::LoadProfiles(config::ProfilesPath());
    for (const auto &e : pf.errors)
        PrintError("winserial: profiles.json: " + e + "\n");
    Print("Profiles (" + PathText(config::ProfilesPath()) + "):\n");
    if (pf.profiles.empty())
        Print("  (none) - add one with: winserial --save <id> COM5 --baud 115200\n");
    for (const auto &p : pf.profiles)
    {
        Print("  " + Pad(p.id, 18) + Pad(p.port, 7) + Pad(serial::Describe(p.settings), 18) +
              (p.name != p.id ? "\"" + p.name + "\"" : "") + Notes(p) + "\n");
    }

    const auto recent = config::LoadHistory(config::HistoryPath());
    Print("\nRecent:\n");
    if (recent.empty())
        Print("  (none)\n");
    for (const auto &r : recent)
    {
        Print("  " + Pad(r.port, 7) + Pad(serial::Describe(r.settings), 18) + Pad(r.lastConnected, 22) +
              (r.profileId.empty() ? "" : "profile " + r.profileId) + (r.localEcho ? "  local echo" : "") + "\n");
    }
    return pf.errors.empty() ? 0 : 1;
}

int RunWtInstall()
{
    const auto pf = config::LoadProfiles(config::ProfilesPath());
    for (const auto &e : pf.errors)
        PrintError("winserial: profiles.json: " + e + " (profile skipped)\n");
    std::string error;
    if (!wt::WriteFragment(pf.profiles, &error))
    {
        PrintError("winserial: " + error + "\n");
        return 1;
    }
    Print("Windows Terminal profiles written to " + PathText(wt::FragmentPath()) + "\n" + "  WinSerial" +
          (pf.profiles.empty() ? "" : " + " + std::to_string(pf.profiles.size()) + " profile(s)") +
          ", started with " + PathText(wt::CurrentExePath()) + "\n");

    // The entry WinSerial 1.x added to settings.json would show up as a second "WinSerial".
    int failed = 0;
    for (const auto &c : wt::RemoveLegacyProfilesFromSettings())
    {
        if (!c.error.empty())
        {
            ++failed;
            PrintError("winserial: " + PathText(c.path) + ": " + c.error +
                       "\n  Remove the old \"WinSerial\" profile in Windows Terminal's settings by hand.\n");
        }
        else
        {
            if (c.removed > 0)
                Print("Removed the WinSerial 1.x profile from " + PathText(c.path) + "\n");
            if (c.restoredPicker)
                Print("Restored the \"WinSerial\" entry in " + PathText(c.path) +
                      "\n  (WinSerial 1.x's uninstaller had removed it, so Windows Terminal hid it)\n");
            Print("  (backup: " + PathText(c.backup) + ")\n");
        }
    }

    // Terminal keeps the name an entry had when it first saw it; set them all to WinSerial's names.
    for (const auto &s : wt::SyncStubNamesInSettings(pf.profiles))
    {
        if (!s.error.empty())
        {
            ++failed;
            PrintError("winserial: " + PathText(s.path) + ": " + s.error +
                       "\n  Rename the WinSerial entries in Windows Terminal's settings by hand.\n");
        }
        else
            Print("Updated " + std::to_string(s.renamed) + " WinSerial entry name(s) in " + PathText(s.path) +
                  "\n  (backup: " + PathText(s.backup) + ")\n");
    }
    Print("Open a new Windows Terminal window to see them in the menu.\n"
          "They update automatically when you add, change or delete WinSerial profiles.\n");
    return failed ? 1 : 0;
}

int RunWtUninstall()
{
    const bool was = wt::IsInstalled();
    std::string error;
    if (!wt::RemoveFragment(&error))
    {
        PrintError("winserial: " + error + "\n");
        return 1;
    }
    Print(was ? "Removed the WinSerial profiles from Windows Terminal.\n"
              : "WinSerial was not added to Windows Terminal.\n");
    return 0;
}

} // namespace winserial::app
