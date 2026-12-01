// SPDX-License-Identifier: MIT
// Moves bytes between the console and the device until the user exits or the port is lost
// (design from WinSSH's Bridge; serial ports need no PTY, keepalive or resize).
#pragma once

#include "app/EscapeKeys.h"
#include "highlight/Colorize.h"
#include "serial/LineMode.h"
#include "serial/Settings.h"

#include <boost/asio/executor_work_guard.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/steady_timer.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

namespace winserial::console
{
class InputReader;
class OutputWriter;
} // namespace winserial::console

namespace winserial::serial
{
class Link;
}

namespace winserial::app
{

struct SessionOptions
{
    std::string portText; // "COM6 (Prolific USB-to-Serial Comm Port)", shown by Ctrl+] i
    std::string settingsText; // "115200 8N1"
    bool echo = false;
    serial::EnterMode enter = serial::EnterMode::Cr;
    bool highlight = true;
};

class Bridge
{
public:
    enum class End
    {
        UserExit, // Ctrl+] x
        Lost,     // read or write error (port unplugged, pipe closed); see Error()
    };

    Bridge(boost::asio::io_context &io, serial::Link &link, console::OutputWriter &output, SessionOptions options);

    // Runs the event loop until the session ends.
    End Run(console::InputReader &input);
    const std::string &Error() const { return error_; }

    // Time to wait for more data before showing a partial line (1.x: 50 ms).
    static constexpr std::chrono::milliseconds kFlushDelay{50};

private:
    void ReadDevice();
    void OnDevice(const boost::system::error_code &ec, std::size_t n);
    void OnKeys(const std::string &keys);
    void Execute(Command command);
    void SendToDevice(std::string bytes);
    void StartWrite();
    void WriteScreen(std::string_view bytes);
    void WriteLocal(const std::string &text); // status text, on its own line
    void FlushPending();
    void Finish(End end, std::string error);
    std::string InfoText() const;

    boost::asio::io_context &io_;
    serial::Link &link_;
    console::OutputWriter &output_;
    SessionOptions options_;
    EscapeKeys escape_;
    serial::LineMode lineMode_;
    highlight::LineColorizer colorizer_;
    boost::asio::steady_timer flushTimer_;
    std::optional<boost::asio::executor_work_guard<boost::asio::io_context::executor_type>> work_;

    std::array<char, 4096> readBuffer_{};
    std::string writeBuffer_; // being written
    std::string pendingOut_;  // waiting for the current write
    bool writing_ = false;
    bool atLineStart_ = true; // last byte on screen was a line end
    std::uint64_t received_ = 0;
    std::uint64_t sent_ = 0;
    bool done_ = false;
    End end_ = End::UserExit;
    std::string error_;
};

} // namespace winserial::app
