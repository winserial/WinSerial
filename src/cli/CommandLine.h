// SPDX-License-Identifier: MIT
// Command-line parsing (docs/PLAN.md, section 6.2; profiles and rules options come in M2-M4).
#pragma once

#include "serial/Settings.h"

#include <string>
#include <string_view>
#include <vector>

namespace winserial::cli
{

enum class Action
{
    Dialog,    // no port: the settings dialog (as in 1.x)
    Connect,   // a port (or --test-pipe) was given
    ListPorts, // --list-ports
    ShowHelp,
    ShowVersion,
    CheckRules, // --check-rules
    TestRules,  // --test-rules <text>
    InitRules,  // --init-rules
};

struct Options
{
    Action action = Action::Dialog;
    std::string port;     // "COM5" (normalized), empty with --test-pipe
    std::string testPipe; // --test-pipe <name>: named pipe instead of a port (end-to-end tests)
    serial::LineSettings settings;
    bool echo = false;                                 // --echo: local echo (line mode)
    serial::EnterMode enter = serial::EnterMode::Cr;   // --enter
    bool highlight = true;                             // --no-highlight
    std::vector<std::string> highlightSets{"default"}; // --highlight a,b
    std::string testText;                              // --test-rules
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
