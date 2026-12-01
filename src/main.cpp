// SPDX-License-Identifier: MIT
// WinSerial entry point: command line, settings dialog (no port given), session.
#include "Version.h"
#include "app/Bridge.h"
#include "app/Help.h"
#include "app/RulesCommands.h"
#include "app/RulesSource.h"
#include "cli/CommandLine.h"
#include "config/RegistrySettings.h"
#include "console/Console.h"
#include "console/InputReader.h"
#include "console/OutputWriter.h"
#include "config/HighlightConfig.h"
#include "highlight/Highlighter.h"
#include "serial/Link.h"
#include "serial/PortList.h"
#include "ui/Dialogs.h"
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

using winserial::cli::Options;
namespace console = winserial::console;
namespace serial = winserial::serial;

// The dialog's Registry settings as command-line options.
Options FromRegistry(const winserial::config::SerialConfig &cfg)
{
    Options o;
    o.action = winserial::cli::Action::Connect;
    o.port = "COM" + std::to_string(cfg.Serial);
    o.settings.baud = cfg.BaudRate;
    o.settings.dataBits = static_cast<int>(cfg.WordLength);
    o.settings.stopBits = cfg.StopBit == 1   ? serial::StopBits::OnePointFive
                          : cfg.StopBit == 2 ? serial::StopBits::Two
                                             : serial::StopBits::One;
    o.settings.parity = cfg.Parity == 1 ? serial::Parity::Odd : cfg.Parity == 2 ? serial::Parity::Even : serial::Parity::None;
    o.settings.flow = cfg.FlowControl == 1   ? serial::FlowControl::XonXoff
                      : cfg.FlowControl == 2 ? serial::FlowControl::RtsCts
                                             : serial::FlowControl::None;
    o.echo = cfg.EchoMode == 1;
    o.highlight = cfg.KeywordHighlighting == 1;
    return o;
}

std::unique_ptr<serial::Link> Open(boost::asio::io_context &io, const Options &o, std::string *error)
{
    if (!o.testPipe.empty())
        return serial::Link::OpenPipe(io, o.testPipe, error);
    return serial::Link::OpenPort(io, o.port, o.settings, error);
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

int RunSession(boost::asio::io_context &io, serial::Link &link, const Options &o)
{
    console::ConsoleModeGuard guard;
    guard.EnableVtOutput();
    guard.EnableRawInput();

    const std::string settings = o.testPipe.empty() ? serial::Describe(o.settings) : "(test pipe)";
    console::SetTitle("WinSerial: " + link.Name());
    console::OutputWriter output;
    output.Write(winserial::app::BannerText(link.Name(), settings));

    // Rules from highlight.json (built-in ones without it). The highlighter always exists, so
    // Ctrl+] f can turn it on after --no-highlight.
    winserial::app::RulesSource rules(winserial::config::HighlightConfigPath(), o.highlightSets);
    const auto loaded = rules.Load();
    for (const auto &m : loaded.messages)
        output.Write("[winserial] highlight " + m + "\r\n");
    winserial::highlight::Highlighter highlighter(loaded.compiled.matcher, loaded.compiled.styles);
    highlighter.SetEnabled(o.highlight);

    winserial::app::SessionOptions so;
    so.portText = PortText(link);
    so.settingsText = settings;
    so.echo = o.echo;
    so.enter = o.enter;
    so.flushDelay = winserial::app::FlushDelay(o.testPipe.empty() ? std::optional(o.settings) : std::nullopt);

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

int Connect(const Options &o)
{
    if (!console::StdinIsConsole())
    {
        console::PrintError("winserial: needs a console (run it in Windows Terminal or a console window)\n");
        return kExitError;
    }
    boost::asio::io_context io;
    std::string error;
    auto link = Open(io, o, &error);
    if (!link)
    {
        console::PrintError("winserial: " + error + "\n");
        return kExitPortError;
    }
    return RunSession(io, *link, o);
}

// No port on the command line: the 1.x flow. The dialog comes back when the port cannot be opened.
int RunDialog()
{
    for (;;)
    {
        HWND parent = ::GetForegroundWindow();
        if (parent == nullptr)
            parent = ::GetConsoleWindow();
        if (!winserial::ui::ShowSettingsDialog(parent))
            return kExitOk;

        const Options o = FromRegistry(winserial::config::ReadSerialConfig());
        boost::asio::io_context io;
        std::string error;
        auto link = Open(io, o, &error);
        if (!link)
        {
            console::PrintError("\x1b[31mwinserial: " + error + "\x1b[0m\n");
            continue;
        }
        return RunSession(io, *link, o);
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
    case winserial::cli::Action::InitRules:
        return winserial::app::RunInitRules();
    case winserial::cli::Action::Dialog:
        return RunDialog();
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
