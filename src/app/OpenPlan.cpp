// SPDX-License-Identifier: MIT
#include "app/OpenPlan.h"

namespace winserial::app
{
namespace
{

// Copies the values typed on the command line over `settings` and the other fields.
void ApplyGiven(const cli::Options &o, serial::LineSettings &settings, bool &echo, serial::EnterMode &enter)
{
    if (o.baudGiven)
        settings.baud = o.settings.baud;
    if (o.frameGiven)
    {
        settings.dataBits = o.settings.dataBits;
        settings.parity = o.settings.parity;
        settings.stopBits = o.settings.stopBits;
    }
    if (o.flowGiven)
        settings.flow = o.settings.flow;
    if (o.echoGiven)
        echo = o.echo;
    if (o.enterGiven)
        enter = o.enter;
}

// The session options typed on the command line, over a profile's (or the defaults).
void ApplySessionFlags(const cli::Options &o, bool &logEnabled, bool &logTimestamps, bool &screenTimestamps,
                       std::vector<std::string> &onConnect)
{
    if (o.log)
        logEnabled = *o.log;
    if (o.logNoTimestamps)
        logTimestamps = false;
    if (o.screenTimestamps)
        screenTimestamps = true;
    if (!o.onConnect.empty())
        onConnect = o.onConnect; // replaces the profile's commands
    if (o.noOnConnect)
        onConnect.clear();
}

// --dtr, --rts, --paste-delay over a profile's values (or the defaults).
void ApplyLineFlags(const cli::Options &o, serial::ControlLines &lines, unsigned &pasteDelayMs)
{
    if (o.dtr)
        lines.dtr = *o.dtr;
    if (o.rts)
        lines.rts = *o.rts;
    if (o.pasteDelayMs)
        pasteDelayMs = *o.pasteDelayMs;
}

} // namespace

std::string OnConnectInput(const std::vector<std::string> &commands, serial::EnterMode enter)
{
    std::string input;
    for (const std::string &c : commands)
        if (!c.empty())
            input += c + serial::EnterBytes(enter);
    return input;
}

OpenPlan MakePlan(const cli::Options &o, const config::Profile *profile)
{
    OpenPlan plan;
    plan.testPipe = o.testPipe;
    if (!profile)
    {
        plan.port = o.port;
        plan.settings = o.settings;
        plan.echo = o.echo;
        plan.enter = o.enter;
        plan.reconnect = o.reconnect;
        plan.highlight = o.highlight;
        plan.highlightSets = o.highlightSets;
        ApplySessionFlags(o, plan.logEnabled, plan.logTimestamps, plan.screenTimestamps, plan.onConnect);
        ApplyLineFlags(o, plan.lines, plan.pasteDelayMs);
        return plan;
    }

    plan.port = o.testPipe.empty() ? profile->port : std::string();
    plan.settings = profile->settings;
    plan.echo = profile->localEcho;
    plan.enter = profile->enter;
    plan.reconnect = profile->autoReconnect;
    plan.lines = profile->lines;
    plan.pasteDelayMs = profile->pasteDelayMs;
    plan.logEnabled = profile->logEnabled;
    plan.logTimestamps = profile->logTimestamps;
    plan.screenTimestamps = profile->screenTimestamps;
    plan.onConnect = profile->onConnect;
    if (!profile->highlight.empty())
        plan.highlightSets = profile->highlight;
    plan.profileId = profile->id;
    plan.profileName = profile->name;

    ApplyGiven(o, plan.settings, plan.echo, plan.enter);
    if (o.reconnectGiven)
        plan.reconnect = o.reconnect;
    ApplySessionFlags(o, plan.logEnabled, plan.logTimestamps, plan.screenTimestamps, plan.onConnect);
    ApplyLineFlags(o, plan.lines, plan.pasteDelayMs);
    if (o.highlightGiven)
        plan.highlight = o.highlight;
    if (o.highlightSetsGiven)
        plan.highlightSets = o.highlightSets;
    return plan;
}

OpenPlan PlanFromRecent(const config::RecentEntry &recent)
{
    OpenPlan plan;
    plan.port = recent.port;
    plan.settings = recent.settings;
    plan.echo = recent.localEcho;
    return plan;
}

config::Profile ProfileFromOptions(const cli::Options &o, const config::Profile *existing)
{
    config::Profile p = existing ? *existing : config::Profile{};
    if (!existing)
    {
        p.id = o.profileId;
        p.settings = o.settings; // defaults for what was not given
        p.localEcho = o.echo;
        p.enter = o.enter;
    }
    p.port = o.port;
    if (!o.name.empty())
        p.name = o.name;
    if (p.name.empty())
        p.name = p.id;
    ApplyGiven(o, p.settings, p.localEcho, p.enter);
    if (o.reconnectGiven)
        p.autoReconnect = o.reconnect;
    ApplySessionFlags(o, p.logEnabled, p.logTimestamps, p.screenTimestamps, p.onConnect);
    ApplyLineFlags(o, p.lines, p.pasteDelayMs);
    if (o.highlightSetsGiven)
        p.highlight = o.highlightSets;
    return p;
}

config::RecentEntry RecentFromPlan(const OpenPlan &plan)
{
    config::RecentEntry e;
    e.port = plan.port;
    e.settings = plan.settings;
    e.localEcho = plan.echo;
    e.profileId = plan.profileId;
    e.lastConnected = config::NowUtcIso();
    return e;
}

std::string PlanLabel(const OpenPlan &plan, const std::string &linkName)
{
    if (plan.profileName.empty())
        return linkName;
    return plan.profileName + " (" + linkName + ")";
}

} // namespace winserial::app
