// SPDX-License-Identifier: MIT
// WinSerial entry point: command line, settings dialog (no port given), session.
#include "Version.h"
#include "app/Bridge.h"
#include "app/Help.h"
#include "app/OpenPlan.h"
#include "app/ProfileCommands.h"
#include "app/RulesCommands.h"
#include "app/RulesSource.h"
#include "cli/CommandLine.h"
#include "config/JsonFile.h"
#include "config/Migration.h"
#include "config/RegistrySettings.h"
#include "console/Console.h"
#include "console/InputReader.h"
#include "console/OutputWriter.h"
#include "config/HighlightConfig.h"
#include "highlight/Highlighter.h"
#include "serial/Link.h"
#include "serial/PortList.h"
#include "ui/Dialogs.h"
#include "util/Paths.h"
#include "util/Utf8.h"

#include <windows.h>

#include <boost/asio/io_context.hpp>

#include <exception>
#include <string>
#include <vector>

namespace
{

// Exit codes
constexpr int kExitOk = 0;
constexpr int kExitError = 1;
constexpr int kExitUsage = 2;
constexpr int kExitPortError = 255; // port could not be opened, or was lost

using winserial::app::OpenPlan;
using winserial::cli::Options;
namespace config = winserial::config;
namespace console = winserial::console;
namespace serial = winserial::serial;

std::unique_ptr<serial::Link> Open(boost::asio::io_context &io, const OpenPlan &plan, std::string *error)
{
    if (!plan.testPipe.empty())
        return serial::Link::OpenPipe(io, plan.testPipe, error);
    return serial::Link::OpenPort(io, plan.port, plan.settings, error);
}

std::string PortText(const serial::Link &link)
{
    for (const auto &p : serial::ListPorts())
    {
        if (p.name == link.Name())
            return serial::DisplayName(p);
    }
    return link.Name();
}

// The port opened: move it to the front of the recent list (not for the test pipe).
void RecordHistory(const OpenPlan &plan)
{
    if (!plan.testPipe.empty())
        return;
    config::SettingsLock lock; // several tabs may open ports at the same time
    auto recent = config::LoadHistory(config::HistoryPath());
    config::RecordRecent(recent, winserial::app::RecentFromPlan(plan));
    std::string error;
    if (!config::SaveHistory(config::HistoryPath(), recent, &error))
        console::PrintError("winserial: " + error + "\n");
}

int RunSession(boost::asio::io_context &io, serial::Link &link, const OpenPlan &plan)
{
    console::ConsoleModeGuard guard;
    guard.EnableVtOutput();
    guard.EnableRawInput();

    const std::string settings = plan.testPipe.empty() ? serial::Describe(plan.settings) : "(test pipe)";
    const std::string label = winserial::app::PlanLabel(plan, link.Name());
    console::SetTitle("WinSerial: " + (plan.profileName.empty() ? link.Name() : plan.profileName));
    console::OutputWriter output;
    output.Write(winserial::app::BannerText(label, settings));

    // Rules from highlight.json (built-in ones without it). The highlighter always exists, so
    // Ctrl+] f can turn it on after --no-highlight.
    winserial::app::RulesSource rules(config::HighlightConfigPath(), plan.highlightSets);
    const auto loaded = rules.Load();
    for (const auto &m : loaded.messages)
        output.Write("[winserial] highlight " + m + "\r\n");
    winserial::highlight::Highlighter highlighter(loaded.compiled.matcher, loaded.compiled.styles);
    highlighter.SetEnabled(plan.highlight);

    winserial::app::SessionOptions so;
    so.portText = PortText(link);
    so.profileText = plan.profileId.empty() ? std::string() : plan.profileId + " (" + plan.profileName + ")";
    so.settingsText = settings;
    so.echo = plan.echo;
    so.enter = plan.enter;
    so.flushDelay = winserial::app::FlushDelay(plan.testPipe.empty() ? std::optional(plan.settings) : std::nullopt);

    winserial::app::Bridge bridge(io, link, output, highlighter, &rules, so);
    console::InputReader input;
    const auto end = bridge.Run(input);
    output.Flush();
    if (end == winserial::app::Bridge::End::Lost)
    {
        console::PrintError("\r\n[winserial] " + bridge.Error() + "\r\n");
        return kExitPortError;
    }
    console::Print("\r\n[winserial] closed " + link.Name() + "\r\n");
    return kExitOk;
}

bool NeedConsole()
{
    if (console::StdinIsConsole())
        return true;
    console::PrintError("winserial: needs a console (run it in Windows Terminal or a console window)\n");
    return false;
}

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
    const OpenPlan plan = winserial::app::MakePlan(o, profile);

    boost::asio::io_context io;
    std::string error;
    auto link = Open(io, plan, &error);
    if (!link)
    {
        console::PrintError("winserial: " + error + "\n");
        return kExitPortError;
    }
    RecordHistory(plan);
    return RunSession(io, *link, plan);
}

// No port on the command line: the 1.x flow. The dialog comes back when the port cannot be opened.
int RunDialog(const Options &o)
{
    if (!NeedConsole())
        return kExitError;
    for (;;)
    {
        HWND parent = ::GetForegroundWindow();
        if (parent == nullptr)
            parent = ::GetConsoleWindow();
        if (!winserial::ui::ShowSettingsDialog(parent))
            return kExitOk;

        const auto cfg = config::ReadSerialConfig();
        OpenPlan plan;
        plan.port = "COM" + std::to_string(cfg.Serial);
        plan.settings = config::ToLineSettings(cfg);
        plan.echo = cfg.EchoMode == 1;
        plan.highlight = cfg.KeywordHighlighting == 1;
        plan.highlightSets = o.highlightSets;

        boost::asio::io_context io;
        std::string error;
        auto link = Open(io, plan, &error);
        if (!link)
        {
            console::PrintError("\x1b[31mwinserial: " + error + "\x1b[0m\n");
            continue;
        }
        RecordHistory(plan);
        return RunSession(io, *link, plan);
    }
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
    case winserial::cli::Action::ShowHelp:
        console::Print(std::string(APP_NAME) + " " + APP_VERSION_STR + " - serial port terminal for Windows\n\n" +
                       winserial::cli::UsageText());
        return kExitOk;
    case winserial::cli::Action::ShowVersion:
        console::Print(std::string(APP_NAME) + " " + APP_VERSION_FULL + "\n");
        return kExitOk;
    case winserial::cli::Action::ListPorts:
        return ListPorts();
    case winserial::cli::Action::Connect:
        return Connect(o);
    case winserial::cli::Action::CheckRules:
        return winserial::app::RunCheckRules(o);
    case winserial::cli::Action::TestRules:
        return winserial::app::RunTestRules(o);
    case winserial::cli::Action::SaveProfile:
        return winserial::app::RunSaveProfile(o);
    case winserial::cli::Action::DeleteProfile:
        return winserial::app::RunDeleteProfile(o);
    case winserial::cli::Action::ListProfiles:
        return winserial::app::RunListProfiles();
    case winserial::cli::Action::InitRules:
        return winserial::app::RunInitRules();
    case winserial::cli::Action::Dialog:
        return RunDialog(o);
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
