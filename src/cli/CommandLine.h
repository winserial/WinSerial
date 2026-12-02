// SPDX-License-Identifier: MIT
// Command-line parsing (docs/PLAN.md, section 6.2).
#pragma once

#include "serial/Settings.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace winserial::cli
{

enum class Action
{
    Picker,        // no port or profile: the picker (profiles, ports, recent)
    Dialog,        // --dialog: the connect dialog first, as WinSerial 1.x started
    Connect,       // a port, a profile, or --test-pipe
    ListPorts,     // --list-ports
    ShowHelp,
    ShowVersion,
    CheckRules,    // --check-rules
    TestRules,     // --test-rules <text>
    InitRules,     // --init-rules
    SaveProfile,   // --save <id> COM5 [options]
    DeleteProfile, // --delete <id>
    ListProfiles,  // --list
    WtInstall,     // --wt-install: Windows Terminal entries (fragment)
    WtUninstall,   // --wt-uninstall
};

struct Options
{
    Action action = Action::Picker;
    std::string port;      // "COM5" (normalized) when a port was given
    std::string profileId; // profile to open (Connect), save or delete
    std::string name;      // --name (with --save)
    std::string testPipe;  // --test-pipe <name>: named pipe instead of a port (end-to-end tests)

    // Values from the command line. The *Given flags say which were typed: those override a
    // profile's values; the rest come from the profile, or are the defaults below.
    serial::LineSettings settings;
    bool baudGiven = false;
    bool frameGiven = false;
    bool flowGiven = false;
    bool echo = false; // --echo: local echo (line mode)
    bool echoGiven = false;
    serial::EnterMode enter = serial::EnterMode::Cr; // --enter
    bool enterGiven = false;
    bool reconnect = true; // --no-reconnect: exit when the port is lost
    bool reconnectGiven = false;
    bool highlight = true; // --no-highlight
    bool highlightGiven = false;
    std::vector<std::string> highlightSets{"default"}; // --highlight a,b
    bool highlightSetsGiven = false;

    std::optional<bool> dtr;            // --dtr on|off: DTR when the port opens
    std::optional<bool> rts;            // --rts on|off
    std::optional<unsigned> pasteDelayMs; // --paste-delay <ms>
    std::optional<bool> log;            // --log / --no-log: session log to a file
    bool logNoTimestamps = false;       // --log-no-timestamps: no times in the log file
    bool screenTimestamps = false;      // --timestamps: time at the start of each line on screen
    std::vector<std::string> onConnect; // --on-connect <command>, may be repeated
    bool noOnConnect = false;           // --no-on-connect: skip the profile's commands

    std::string testText; // --test-rules
};

struct ParseResult
{
    bool ok = false;
    Options options;
    std::string error; // set when ok == false
};

// args: command-line arguments without the program name, UTF-8.
ParseResult ParseCommandLine(const std::vector<std::string> &args);

// "COM5", "com5:115200", "COM5:9600:7E1" -> port, baud and frame into `options`.
// Returns false and sets *error on invalid input.
bool ParsePortTarget(std::string_view text, Options &options, bool *baudGiven, bool *frameGiven, std::string *error);

std::string UsageText();

} // namespace winserial::cli
