// SPDX-License-Identifier: MIT
// Opening a plan's port and running the session on it (used by the command line, the picker and
// the dialog).
#pragma once

#include "app/OpenPlan.h"

#include <boost/asio/io_context.hpp>

#include <memory>
#include <string>

namespace winserial::serial
{
class Link;
}

namespace winserial::app
{

// Exit codes
constexpr int kExitOk = 0;
constexpr int kExitError = 1;
constexpr int kExitUsage = 2;       // wrong command line, unknown profile
constexpr int kExitPortError = 255; // port could not be opened, or was lost (and did not come back)

// True when stdin is a console; prints why not otherwise.
bool NeedConsole();

// Opens the plan's port (or the test pipe). Returns nullptr and sets *error on failure.
std::unique_ptr<serial::Link> OpenLink(boost::asio::io_context &io, const OpenPlan &plan, std::string *error);

// The port opened: moves it to the front of the recent list (not for the test pipe).
void RecordHistory(const OpenPlan &plan);

// Runs the session on an open link until Ctrl+] x (exit code 0), or until the port is lost (255)
// without auto-reconnect or the user stops waiting for it to come back. With auto-reconnect,
// and after Ctrl+] r, the port is opened again with the same settings in the same tab.
int RunSession(boost::asio::io_context &io, std::unique_ptr<serial::Link> link, const OpenPlan &plan);

// OpenLink + RecordHistory + RunSession; prints "winserial: <error>" and returns 255 when the port
// cannot be opened.
int OpenAndRun(const OpenPlan &plan);

} // namespace winserial::app
