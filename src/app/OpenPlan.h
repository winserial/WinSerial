// SPDX-License-Identifier: MIT
// What to open and how: command-line values over a profile's values over the defaults
// (like WinSSH's ConnectPlan).
#pragma once

#include "cli/CommandLine.h"
#include "config/Profiles.h"

#include <string>
#include <vector>

namespace winserial::app
{

struct OpenPlan
{
    std::string port;     // "COM5"; empty with a test pipe
    std::string testPipe; // --test-pipe
    serial::LineSettings settings;
    bool echo = false;
    serial::EnterMode enter = serial::EnterMode::Cr;
    bool reconnect = true; // wait for the port to come back when it is lost
    serial::ControlLines lines; // DTR and RTS when the port opens
    unsigned pasteDelayMs = 0;  // pause after each character sent
    bool logEnabled = false;            // session log from the start
    bool logTimestamps = true;          // times in the log file
    bool screenTimestamps = false;      // times on screen from the start
    std::vector<std::string> onConnect; // typed to the device once the port is open
    bool highlight = true;
    std::vector<std::string> highlightSets{"default"};
    std::string profileId;   // empty without a profile
    std::string profileName; // display name, empty without a profile
};

// `profile` is the profile named on the command line (options.profileId), or null.
OpenPlan MakePlan(const cli::Options &options, const config::Profile *profile);

// The plan for a recent entry (picker, later) or the 1.x dialog: its settings, defaults for the rest.
OpenPlan PlanFromRecent(const config::RecentEntry &recent);

// The profile `--save <id> COM5 [options]` writes: `existing` (same id) with the given values
// changed, or a new profile with the defaults for values not given.
config::Profile ProfileFromOptions(const cli::Options &options, const config::Profile *existing);

// What --on-connect / "onConnect" type: each command followed by what Enter sends.
std::string OnConnectInput(const std::vector<std::string> &commands, serial::EnterMode enter);

// The recent entry recorded after the port opened.
config::RecentEntry RecentFromPlan(const OpenPlan &plan);

// "Pi4 console (COM3)" with a profile, else "COM3"; "pipe:<name>" for the test transport.
std::string PlanLabel(const OpenPlan &plan, const std::string &linkName);

} // namespace winserial::app
