// SPDX-License-Identifier: MIT
#include "app/PickerFlow.h"

#include "app/OpenPlan.h"
#include "app/Session.h"
#include "config/JsonFile.h"
#include "config/Profiles.h"
#include "console/Console.h"
#include "picker/PickerLoop.h"
#include "picker/ProfileDialog.h"
#include "picker/ProfileForm.h"
#include "serial/Link.h"
#include "serial/PortList.h"
#include "wt/Fragment.h"

#include <windows.h>

#include <cctype>
#include <cstring>

namespace winserial::app
{
namespace
{

void Write(const char *bytes)
{
    DWORD written = 0;
    ::WriteFile(::GetStdHandle(STD_OUTPUT_HANDLE), bytes, static_cast<DWORD>(std::strlen(bytes)), &written, nullptr);
}

// A profile-shaped copy of a recent entry, so MakePlan can put the command-line options on top.
config::Profile FromRecent(const config::RecentEntry &r)
{
    config::Profile p;
    p.port = r.port;
    p.settings = r.settings;
    p.localEcho = r.localEcho;
    return p;
}

OpenPlan PlanForProfile(const cli::Options &flags, const config::Profile &profile)
{
    return MakePlan(flags, &profile);
}

// Not a saved profile: no profile name or id in the plan (history records the plain port).
OpenPlan PlanForUnsaved(const cli::Options &flags, const config::Profile &temp)
{
    OpenPlan plan = MakePlan(flags, &temp);
    plan.profileId.clear();
    plan.profileName.clear();
    return plan;
}

// The dialog's first values for a port: its settings from the last time it was opened without a
// profile, else the defaults (115200 8N1).
picker::ProfileForm FormForPort(const std::string &port, const std::vector<config::RecentEntry> &recent,
                                const std::vector<config::Profile> &existing)
{
    for (const auto &r : recent)
    {
        if (r.port == port && r.profileId.empty())
            return picker::FormFromRecent(r, existing);
    }
    return picker::FormFromPort(port, {}, existing);
}

// The last connection without a profile, for the dialog's first values (--dialog).
picker::ProfileForm FirstForm(const std::vector<config::RecentEntry> &recent,
                              const std::vector<serial::PortInfo> &ports,
                              const std::vector<config::Profile> &existing)
{
    for (const auto &r : recent)
    {
        if (r.profileId.empty())
            return picker::FormFromRecent(r, existing);
    }
    return picker::FormFromPort(ports.empty() ? std::string("COM1") : ports.front().name, {}, existing);
}

// The Windows Terminal menu follows the profiles (only after --wt-install). A problem, or an entry
// put back or renamed in Terminal's settings, is added to the status message; the profile itself is
// saved.
std::string SyncTerminal(const std::vector<config::Profile> &profiles)
{
    std::string note = wt::SyncIfInstalled(profiles);
    if (note.empty())
        return {};
    note[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(note[0])));
    return " " + note + ".";
}

// Saves the dialog's profile. Returns a status message; `saved` is the profile as written.
std::string SaveFromForm(const picker::ProfileForm &form, config::Profile &saved)
{
    config::SettingsLock lock; // another tab may save at the same time
    auto pf = config::LoadProfiles(config::ProfilesPath());
    if (!pf.errors.empty())
        return "profiles.json has errors; it was not changed (winserial --list shows them).";
    config::Profile *original = form.originalId.empty() ? nullptr : config::FindProfile(pf.profiles, form.originalId);
    saved = picker::ProfileFromForm(form, original);
    if (original)
        *original = saved;
    else
        pf.profiles.push_back(saved);
    std::string error;
    if (!config::SaveProfiles(config::ProfilesPath(), pf.profiles, &error))
        return "Could not save: " + error;
    return "Saved profile '" + saved.id + "'." + SyncTerminal(pf.profiles);
}

std::string DeleteProfile(const std::string &id)
{
    config::SettingsLock lock;
    auto pf = config::LoadProfiles(config::ProfilesPath());
    if (!pf.errors.empty())
        return "profiles.json has errors; it was not changed (winserial --list shows them).";
    const config::Profile *p = config::FindProfile(pf.profiles, id);
    if (!p)
        return {};
    const std::string name = p->id;
    pf.profiles.erase(pf.profiles.begin() + (p - pf.profiles.data()));
    std::string error;
    if (!config::SaveProfiles(config::ProfilesPath(), pf.profiles, &error))
        return "Could not delete: " + error;
    return "Deleted profile '" + name + "'." + SyncTerminal(pf.profiles);
}

} // namespace

int RunPicker(const cli::Options &flags, bool dialogFirst)
{
    if (!NeedConsole())
        return kExitError;
    console::ConsoleModeGuard guard;
    guard.EnableVtOutput();
    console::SetTitle("WinSerial");

    picker::PickerModel model;
    picker::PickerView view;
    std::string status;
    bool openDialog = dialogFirst;

    for (;;)
    {
        const auto pf = config::LoadProfiles(config::ProfilesPath());
        const auto recent = config::LoadHistory(config::HistoryPath());
        const auto ports = serial::ListPorts();
        model.SetData(pf.profiles, ports, recent);
        if (!pf.errors.empty())
            status = "profiles.json has errors (" + pf.errors.front() + "); winserial --list shows them.";

        picker::Action a;
        picker::Item item;
        std::optional<picker::ProfileForm> form; // set: show the dialog with these values
        picker::DialogMode mode = picker::DialogMode::Connect;
        if (openDialog)
        {
            // --dialog: straight to the connect dialog, as the 1.x settings dialog was.
            form = FirstForm(recent, ports, pf.profiles);
        }
        else
        {
            model.SetStatus(status);
            guard.EnableRawInput();
            Write(picker::PickerView::kEnter);
            a = picker::RunPickerLoop(model, view, [&model] { return model.SetPorts(serial::ListPorts()); });
            // Copy what we need: `a.item` points into the model, which is rebuilt next round.
            item = a.item ? *a.item : picker::Item{};
            Write(picker::PickerView::kLeave);
            guard.RestoreInput();
        }
        status.clear();

        // Keys typed right after Enter belong to the session that starts now (not when Enter on a
        // port opens the dialog first).
        const bool portDialog = a.kind == picker::ActionKind::Open && item.kind == picker::Item::Kind::Port;
        if ((a.kind == picker::ActionKind::Open && !portDialog) || a.kind == picker::ActionKind::QuickOpen)
            picker::PushBackKeys(a.rest);

        std::optional<OpenPlan> plan;
        switch (a.kind)
        {
        case picker::ActionKind::Quit:
            return kExitOk;

        case picker::ActionKind::Open:
            if (portDialog)
            {
                // A port: choose the settings first (Connect, optionally saving a profile).
                form = FormForPort(item.port, recent, pf.profiles);
                mode = picker::DialogMode::Connect;
                break;
            }
            if (item.kind == picker::Item::Kind::Profile || !item.profileId.empty())
            {
                if (const config::Profile *p = config::FindProfile(pf.profiles, item.profileId))
                {
                    plan = PlanForProfile(flags, *p);
                    break;
                }
            }
            // A recent entry: as it was opened last time.
            plan = PlanForUnsaved(flags, FromRecent(item.recent));
            break;

        case picker::ActionKind::QuickOpen:
        {
            cli::Options o = flags;
            std::string error;
            if (!cli::ParsePortTarget(a.text, o, &o.baudGiven, &o.frameGiven, &error))
            {
                status = error;
                break;
            }
            plan = MakePlan(o, nullptr);
            break;
        }

        case picker::ActionKind::DeleteProfile:
            status = DeleteProfile(item.profileId);
            break;

        case picker::ActionKind::NewProfile:
        case picker::ActionKind::EditProfile:
        case picker::ActionKind::SaveAsProfile:
        {
            if (!pf.errors.empty())
            {
                status = "Fix profiles.json first; it was not changed.";
                break;
            }
            mode = picker::DialogMode::New;
            if (a.kind == picker::ActionKind::EditProfile)
            {
                const config::Profile *p = config::FindProfile(pf.profiles, item.profileId);
                if (!p)
                    break;
                form = picker::FormFromProfile(*p);
                mode = picker::DialogMode::Edit;
            }
            else if (item.kind == picker::Item::Kind::Recent && a.item)
                form = picker::FormFromRecent(item.recent, pf.profiles);
            else if (item.kind == picker::Item::Kind::Port && a.item)
                form = FormForPort(item.port, recent, pf.profiles);
            else if (model.FilterIsQuickTarget())
            {
                // Ctrl+N after typing COM5:9600: start from it.
                cli::Options o;
                bool b = false;
                bool f = false;
                std::string error;
                if (cli::ParsePortTarget(model.Filter(), o, &b, &f, &error))
                    form = picker::FormFromPort(o.port, o.settings, pf.profiles);
            }
            if (!form)
                form = FirstForm({}, ports, pf.profiles);
            break;
        }

        case picker::ActionKind::None:
            break;
        }

        if (form)
        {
            const bool wasDialogFirst = openDialog;
            openDialog = false;
            const picker::DialogResult result = picker::ShowProfileDialog(*form, pf.profiles, mode);
            if (result == picker::DialogResult::Cancel)
            {
                if (wasDialogFirst)
                    return kExitOk; // as the 1.x dialog: Cancel quits
            }
            else if (result == picker::DialogResult::Connect)
            {
                // Open with the dialog's values without saving them.
                plan = PlanForUnsaved(flags, picker::ProfileFromForm(*form, nullptr));
            }
            else
            {
                // A save that fails (e.g. profiles.json has errors) goes back to the picker with the reason.
                config::Profile saved;
                status = SaveFromForm(*form, saved);
                if (result == picker::DialogResult::SaveAndConnect && status.rfind("Saved", 0) == 0)
                    plan = PlanForProfile(flags, saved);
            }
        }

        if (!plan)
            continue;
        boost::asio::io_context io;
        std::string error;
        auto link = OpenLink(io, *plan, &error);
        if (!link)
        {
            status = error; // back to the picker with the reason (e.g. the port is in use)
            continue;
        }
        RecordHistory(*plan);
        return RunSession(io, std::move(link), *plan);
    }
}

} // namespace winserial::app
