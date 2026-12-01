// SPDX-License-Identifier: MIT
#include "app/Session.h"

#include "app/Bridge.h"
#include "app/Help.h"
#include "app/RulesSource.h"
#include "config/HighlightConfig.h"
#include "config/JsonFile.h"
#include "console/Console.h"
#include "console/InputReader.h"
#include "console/OutputWriter.h"
#include "highlight/Highlighter.h"
#include "serial/Link.h"
#include "serial/PortList.h"

namespace winserial::app
{
namespace
{

std::string PortText(const serial::Link &link)
{
    for (const auto &p : serial::ListPorts())
    {
        if (p.name == link.Name())
            return serial::DisplayName(p);
    }
    return link.Name();
}

} // namespace

bool NeedConsole()
{
    if (console::StdinIsConsole())
        return true;
    console::PrintError("winserial: needs a console (run it in Windows Terminal or a console window)\n");
    return false;
}

std::unique_ptr<serial::Link> OpenLink(boost::asio::io_context &io, const OpenPlan &plan, std::string *error)
{
    if (!plan.testPipe.empty())
        return serial::Link::OpenPipe(io, plan.testPipe, error);
    return serial::Link::OpenPort(io, plan.port, plan.settings, error);
}

void RecordHistory(const OpenPlan &plan)
{
    if (!plan.testPipe.empty())
        return;
    config::SettingsLock lock; // several tabs may open ports at the same time
    auto recent = config::LoadHistory(config::HistoryPath());
    config::RecordRecent(recent, RecentFromPlan(plan));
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
    console::SetTitle("WinSerial: " + (plan.profileName.empty() ? link.Name() : plan.profileName));
    console::OutputWriter output;
    output.Write(BannerText(PlanLabel(plan, link.Name()), settings));

    // Rules from highlight.json (built-in ones without it). The highlighter always exists, so
    // Ctrl+] f can turn it on after --no-highlight.
    RulesSource rules(config::HighlightConfigPath(), plan.highlightSets);
    const auto loaded = rules.Load();
    for (const auto &m : loaded.messages)
        output.Write("[winserial] highlight " + m + "\r\n");
    highlight::Highlighter highlighter(loaded.compiled.matcher, loaded.compiled.styles);
    highlighter.SetEnabled(plan.highlight);

    SessionOptions so;
    so.portText = PortText(link);
    so.profileText = plan.profileId.empty() ? std::string() : plan.profileId + " (" + plan.profileName + ")";
    so.settingsText = settings;
    so.echo = plan.echo;
    so.enter = plan.enter;
    so.flushDelay = FlushDelay(plan.testPipe.empty() ? std::optional(plan.settings) : std::nullopt);

    Bridge bridge(io, link, output, highlighter, &rules, so);
    console::InputReader input;
    const auto end = bridge.Run(input);
    output.Flush();
    if (end == Bridge::End::Lost)
    {
        console::PrintError("\r\n[winserial] " + bridge.Error() + "\r\n");
        return kExitPortError;
    }
    console::Print("\r\n[winserial] closed " + link.Name() + "\r\n");
    return kExitOk;
}

int OpenAndRun(const OpenPlan &plan)
{
    boost::asio::io_context io;
    std::string error;
    auto link = OpenLink(io, plan, &error);
    if (!link)
    {
        console::PrintError("winserial: " + error + "\n");
        return kExitPortError;
    }
    RecordHistory(plan);
    return RunSession(io, *link, plan);
}

} // namespace winserial::app
