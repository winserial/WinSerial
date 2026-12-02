// SPDX-License-Identifier: MIT
// WinSerial entry point: command line, then the picker, a port or profile, or a command.
#include "Version.h"
#include "app/OpenPlan.h"
#include "app/PickerFlow.h"
#include "app/ProfileCommands.h"
#include "app/RulesCommands.h"
#include "app/Session.h"
#include "cli/CommandLine.h"
#include "config/Migration.h"
#include "console/Console.h"
#include "picker/ProfileDialog.h"
#include "serial/PortList.h"
#include "util/Utf8.h"

#include <windows.h>

#include <exception>
#include <string>
#include <vector>

namespace
{

using namespace winserial::app; // exit codes
using winserial::cli::Action;
using winserial::cli::Options;
namespace config = winserial::config;
namespace console = winserial::console;
namespace serial = winserial::serial;

// A port or a profile from the command line.
int Connect(const Options &o)
{
    if (!NeedConsole())
        return kExitError;

    config::ProfileFile profiles;
    const config::Profile *profile = nullptr;
    if (!o.profileId.empty())
    {
        profiles = config::LoadProfiles(config::ProfilesPath());
        for (const auto &e : profiles.errors)
            console::PrintError("winserial: profiles.json: " + e + "\n");
        profile = config::FindProfile(profiles.profiles, o.profileId);
        if (!profile)
        {
            console::PrintError("winserial: no profile '" + o.profileId + "' (winserial --list shows them)\n");
            return kExitUsage;
        }
    }
    return OpenAndRun(MakePlan(o, profile));
}

int ListPorts()
{
    const auto ports = serial::ListPorts();
    if (ports.empty())
    {
        console::Print("No serial ports found.\n");
        return kExitOk;
    }
    for (const auto &p : ports)
        console::Print(serial::FormatPortLine(p) + "\n");
    return kExitOk;
}

int Run(int argc, wchar_t *argv[])
{
    // First thing: the window with focus now is the terminal (used to place the profile dialog).
    winserial::picker::CaptureTerminalWindow();
    ::SetConsoleOutputCP(CP_UTF8);

    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i)
        args.push_back(winserial::util::WideToUtf8(argv[i]));

    const auto result = winserial::cli::ParseCommandLine(args);
    if (!result.ok)
    {
        console::PrintError("winserial: " + result.error + "\n\n" + winserial::cli::UsageText());
        return kExitUsage;
    }
    const Options &o = result.options;

    // First start of 2.x: the 1.x Registry settings become the first recent connection. Not with
    // WINSERIAL_CONFIG_DIR (tests, portable use), which must not depend on the Registry.
    if (::GetEnvironmentVariableW(L"WINSERIAL_CONFIG_DIR", nullptr, 0) == 0)
        config::ImportRegistryHistory(config::HistoryPath());

    switch (o.action)
    {
    case Action::ShowHelp:
        console::Print(std::string(APP_NAME) + " " + APP_VERSION_STR + " - serial port terminal for Windows\n\n" +
                       winserial::cli::UsageText());
        return kExitOk;
    case Action::ShowVersion:
        console::Print(std::string(APP_NAME) + " " + APP_VERSION_FULL + "\n");
        return kExitOk;
    case Action::ListPorts:
        return ListPorts();
    case Action::Connect:
        return Connect(o);
    case Action::Picker:
        return RunPicker(o, false);
    case Action::Dialog:
        return RunPicker(o, true);
    case Action::CheckRules:
        return RunCheckRules(o);
    case Action::TestRules:
        return RunTestRules(o);
    case Action::InitRules:
        return RunInitRules();
    case Action::SaveProfile:
        return RunSaveProfile(o);
    case Action::DeleteProfile:
        return RunDeleteProfile(o);
    case Action::ListProfiles:
        return RunListProfiles();
    case Action::WtInstall:
        return RunWtInstall();
    case Action::WtUninstall:
        return RunWtUninstall();
    }
    return kExitError;
}

} // namespace

int wmain(int argc, wchar_t *argv[])
{
    // Catching here unwinds the stack, so the console mode guard restores the terminal; an uncaught
    // exception would end the process with the console still in raw mode.
    try
    {
        return Run(argc, argv);
    }
    catch (const std::exception &e)
    {
        console::PrintError(std::string("\nwinserial: unexpected error: ") + e.what() + "\n");
    }
    catch (...)
    {
        console::PrintError("\nwinserial: unexpected error\n");
    }
    return kExitError;
}
