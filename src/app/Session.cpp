// SPDX-License-Identifier: MIT
#include "app/Session.h"

#include "app/Bridge.h"
#include "app/Help.h"
#include "app/Reconnect.h"
#include "app/RulesSource.h"
#include "config/HighlightConfig.h"
#include "config/JsonFile.h"
#include "console/Console.h"
#include "console/InputReader.h"
#include "console/OutputWriter.h"
#include "highlight/Highlighter.h"
#include "log/SessionLog.h"
#include "serial/Link.h"
#include "serial/PortList.h"
#include "util/Utf8.h"

#include <chrono>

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
    return serial::Link::OpenPort(io, plan.port, plan.settings, error, plan.lines);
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

namespace
{

// Opens the plan's port again after it was lost, trying every second until it opens or the user
// stops (Esc). A USB adapter that comes back under another COM number is found by its serial
// number. Returns nullptr when the user stopped; `plan.port` follows a moved port. `*seconds` is
// how long it took (whole seconds).
std::unique_ptr<serial::Link> Reopen(boost::asio::io_context &io, OpenPlan &plan, const PortIdentity &identity,
                                     std::string *note, int *seconds)
{
    const std::string label = plan.testPipe.empty() ? plan.port : "pipe:" + plan.testPipe;
    const auto start = std::chrono::steady_clock::now();
    const auto elapsed = [&] {
        return static_cast<int>(
            std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - start).count());
    };
    bool waited = false;
    for (;;)
    {
        std::string error;
        auto link = OpenLink(io, plan, &error);
        if (!link && plan.testPipe.empty())
        {
            if (const auto moved = FindMovedPort(serial::ListPorts(), identity, plan.port))
            {
                OpenPlan movedPlan = plan;
                movedPlan.port = *moved;
                std::string movedError;
                if ((link = OpenLink(io, movedPlan, &movedError)))
                {
                    *note = plan.port + " is back as " + *moved;
                    plan.port = *moved;
                }
            }
        }
        *seconds = elapsed();
        if (link)
        {
            if (waited)
                console::Print("\r\x1b[K"); // the waiting line; the reopened line says how long it took
            return link;
        }
        waited = true;
        if (WaitBeforeRetry(WaitingText(label, *seconds, error), kRetryIntervalMs) == WaitChoice::Stop)
        {
            *seconds = elapsed();
            console::Print("\r\x1b[K");
            return nullptr;
        }
    }
}

} // namespace

int RunSession(boost::asio::io_context &io, std::unique_ptr<serial::Link> link, const OpenPlan &startPlan)
{
    console::ConsoleModeGuard guard;
    guard.EnableVtOutput();
    guard.EnableRawInput();

    OpenPlan plan = startPlan; // the port may move to another COM number; echo may be toggled
    std::string settings = plan.testPipe.empty() ? serial::Describe(plan.settings) : "(test pipe)";
    console::SetTitle("WinSerial: " + (plan.profileName.empty() ? link->Name() : plan.profileName));
    console::OutputWriter output;
    output.Write(BannerText(PlanLabel(plan, link->Name()), settings));

    // Rules from highlight.json (built-in ones without it). The highlighter always exists, so
    // Ctrl+] f can turn it on after --no-highlight. Both live across reconnects.
    RulesSource rules(config::HighlightConfigPath(), plan.highlightSets);
    const auto loaded = rules.Load();
    for (const auto &m : loaded.messages)
        output.Write("[winserial] highlight " + m + "\r\n");
    highlight::Highlighter highlighter(loaded.compiled.matcher, loaded.compiled.styles);
    highlighter.SetEnabled(plan.highlight);

    // The session log and the screen timestamps also live across reconnects.
    log::SessionLog sessionLog(plan.profileId.empty() ? (plan.testPipe.empty() ? link->Name() : "pipe") : plan.profileId,
                               PlanLabel(plan, link->Name()) + " " + settings, plan.logTimestamps);
    if (plan.logEnabled)
    {
        std::string error;
        if (sessionLog.Start(&error))
            output.Write("[winserial] logging " + link->Name() + " to " +
                         util::WideToUtf8(sessionLog.Path().wstring()) + " (Ctrl+] l stops)\r\n");
        else
            output.Write("[winserial] cannot start the log: " + error + "\r\n");
    }
    log::ScreenTimestamper stamper;
    stamper.SetEnabled(plan.screenTimestamps);

    // The USB device behind the port, to find it again if it comes back under another number.
    const PortIdentity identity = plan.testPipe.empty() ? IdentityOf(serial::ListPorts(), link->Name()) : PortIdentity{};
    console::InputReader input;
    auto inbox = std::make_shared<PortSettingsInbox>(); // Ctrl+] p results, across reconnects
    // A marker in the log; says so when writing it failed (the log is then closed).
    const auto mark = [&sessionLog](const std::string &text) {
        if (!sessionLog.IsOn())
            return;
        sessionLog.Marker(text);
        if (const std::string failure = sessionLog.TakeFailure(); !failure.empty())
            console::PrintError("[winserial] log stopped: " + failure + "\r\n");
    };
    int reconnects = 0;
    for (;;)
    {
        SessionOptions so;
        so.portText = PortText(*link);
        so.profileText = plan.profileId.empty() ? std::string() : plan.profileId + " (" + plan.profileName + ")";
        so.settingsText = settings;
        so.echo = plan.echo;
        so.enter = plan.enter;
        so.settings = plan.settings;
        so.lines = plan.lines;
        so.pasteDelayMs = plan.pasteDelayMs;
        so.reconnect = plan.reconnect;
        so.reconnects = reconnects;
        so.flushDelay = FlushDelay(plan.testPipe.empty() ? std::optional(plan.settings) : std::nullopt);

        Bridge bridge(io, *link, output, highlighter, &rules, so);
        bridge.SetSessionLog(&sessionLog);
        bridge.SetTimestamper(&stamper);
        bridge.SetPortSettingsInbox(inbox);
        // Only on the first connection: after a reconnect the device's console is usually still
        // where it was (a shell, a running command), and typing into it could do harm.
        if (reconnects == 0)
            bridge.SetOnConnect(OnConnectInput(plan.onConnect, plan.enter));
        const auto end = bridge.Run(input);
        output.Flush();
        // Ctrl+] e, d, s and p: the next connection keeps what was changed.
        const SessionOptions &now = bridge.Options();
        plan.echo = now.echo;
        plan.enter = now.enter;
        plan.lines = now.lines;
        plan.pasteDelayMs = now.pasteDelayMs;
        if (!(now.settings == plan.settings))
        {
            plan.settings = now.settings;
            if (plan.testPipe.empty())
                settings = serial::Describe(plan.settings);
        }
        const std::string name = link->Name();
        if (end == Bridge::End::UserExit)
        {
            console::Print("\r\n[winserial] closed " + name + "\r\n");
            return kExitOk;
        }
        if (end == Bridge::End::Lost)
        {
            // The device may have gone away in the middle of a full-screen app or a color.
            console::Print(TerminalResetSequence(highlighter.InAltScreen()));
            console::PrintError("\r\n[winserial] " + bridge.Error() + "\r\n");
            mark(bridge.Error());
            if (!plan.reconnect)
                return kExitPortError;
        }
        else
        {
            console::Print("\r\n[winserial] reopening " + name + "\r\n");
        }
        link.reset(); // closed: a device that resets over USB can only come back once it is
        highlighter.Reset();
        stamper.Reset();

        std::string note;
        int seconds = 0;
        link = Reopen(io, plan, identity, &note, &seconds);
        if (!link)
        {
            console::PrintError("[winserial] stopped waiting for " + name + AfterText(seconds) + "\r\n");
            mark("stopped waiting for " + name + AfterText(seconds));
            return kExitPortError;
        }
        ++reconnects;
        mark((note.empty() ? "reopened " + link->Name() : note) + AfterText(seconds));
        if (plan.profileName.empty())
            console::SetTitle("WinSerial: " + link->Name());
        console::Print("\x1b[36m[winserial] " + (note.empty() ? "reopened " + link->Name() : note) +
                       AfterText(seconds) + (plan.testPipe.empty() ? " (" + settings + ")" : std::string()) +
                       "\x1b[0m\r\n");
    }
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
    return RunSession(io, std::move(link), plan);
}

} // namespace winserial::app
