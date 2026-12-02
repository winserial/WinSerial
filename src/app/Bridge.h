// SPDX-License-Identifier: MIT
// Moves bytes between the console and the device until the user exits or the port is lost
// (design from WinSSH's Bridge; serial ports need no PTY, keepalive or resize).
#pragma once

#include "app/EscapeKeys.h"
#include "log/SessionLog.h"
#include "picker/ProfileForm.h"
#include "serial/LineMode.h"
#include "serial/Settings.h"

#include <boost/asio/executor_work_guard.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/steady_timer.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

namespace winserial::console
{
class InputReader;
class OutputWriter;
} // namespace winserial::console

namespace winserial::highlight
{
class Highlighter;
}

namespace winserial::serial
{
class Link;
}

namespace winserial::app
{
class RulesSource;

// Runs the handlers still queued on `io` after its run() returned (e.g. keys posted as a session
// ended). A run() that returns leaves the io_context stopped, and a stopped io_context runs
// nothing, so it is restarted first.
inline void RunLeftoverHandlers(boost::asio::io_context &io)
{
    io.restart();
    io.poll();
}

struct SessionOptions
{
    std::string portText;     // "COM6 (Prolific USB-to-Serial Comm Port)", shown by Ctrl+] i
    std::string profileText;  // "pi4 (Pi4 console)", empty without a profile
    std::string settingsText; // "115200 8N1"
    bool echo = false;
    serial::EnterMode enter = serial::EnterMode::Cr;
    serial::LineSettings settings; // Ctrl+] p starts from these (not applied to a test pipe)
    serial::ControlLines lines;    // DTR and RTS now
    unsigned pasteDelayMs = 0;     // pause after each character sent
    bool reconnect = true; // wait for the port to come back when it is lost (shown by Ctrl+] i)
    int reconnects = 0;    // times the port was opened again in this session
    // How long to wait for more data before showing a held-back partial line (FlushDelay()).
    std::chrono::milliseconds flushDelay{10};
};

// Wait before showing a partial line, so a keyword split across two reads is still matched:
// long enough for 16 more characters at this baud rate, at least 20 ms and at most 200 ms.
// The 20 ms floor covers USB adapters that send partial packets on a timer (FTDI's latency timer
// is 16 ms by default). 115200 baud -> 20 ms, 9600 -> 20 ms, 1200 -> 134 ms.
// No settings (test pipe): 50 ms. The fake device is a PowerShell script; on a busy CI runner it
// can pause longer than 10 ms between two writes, which made the split-keyword test flaky.
std::chrono::milliseconds FlushDelay(const std::optional<serial::LineSettings> &settings);

class Bridge;

// Hands the result of the Ctrl+] p dialog (it runs on its own thread) to the bridge that is
// running, or keeps it for the next one when the port was lost while the dialog was open. One per
// session, so an Apply after a reconnect still reaches the port.
struct PortSettingsInbox
{
    std::mutex m;
    Bridge *bridge = nullptr;               // the running bridge (set and cleared on its thread)
    boost::asio::io_context *io = nullptr;  // its event loop
    std::optional<picker::PortSettings> pending; // applied when the next bridge starts
};

class Bridge
{
public:
    enum class End
    {
        UserExit,  // Ctrl+] x
        Lost,      // read or write error (port unplugged, pipe closed); see Error()
        Reconnect, // Ctrl+] r: close the port and open it again
    };

    // `highlighter` is always given (it may be switched off); `rules`, if set, is checked every
    // second and the highlighter gets the new rules when the file changes.
    Bridge(boost::asio::io_context &io, serial::Link &link, console::OutputWriter &output,
           highlight::Highlighter &highlighter, RulesSource *rules, SessionOptions options);

    // Runs the event loop until the session ends.
    End Run(console::InputReader &input);
    const std::string &Error() const { return error_; }

    // Both live across reconnects (owned by the session). Without SetTimestamper the bridge uses
    // its own (off); without SetSessionLog, Ctrl+] l says the log is not available.
    void SetSessionLog(log::SessionLog *sessionLog) { log_ = sessionLog; }
    void SetTimestamper(log::ScreenTimestamper *stamper) { stamper_ = stamper ? stamper : &ownStamper_; }

    // Typed to the device once it is ready: when it has been quiet for kOnConnectQuiet (a device
    // that is already at its prompt sends nothing when the port opens; a booting one does), at the
    // latest kOnConnectMaxWait after Run() starts. `input` already ends each command with Enter.
    void SetOnConnect(std::string input) { onConnect_ = std::move(input); }
    static constexpr std::chrono::milliseconds kOnConnectQuiet{500};
    static constexpr std::chrono::milliseconds kOnConnectMaxWait{3000};
    ~Bridge();
    Bridge(const Bridge &) = delete;
    Bridge &operator=(const Bridge &) = delete;

    // Without it, the bridge makes its own (Apply after the bridge ended is then dropped).
    void SetPortSettingsInbox(std::shared_ptr<PortSettingsInbox> inbox) { inbox_ = std::move(inbox); }

    // Ctrl+] e, d, s and p may have changed them; the next connection of the session keeps them.
    const SessionOptions &Options() const { return options_; }

    static constexpr std::chrono::milliseconds kBreakTime{250};

    static constexpr std::chrono::milliseconds kRulesCheckInterval{1000};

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
    void ScheduleRulesCheck();
    void ReloadRules();
    void Finish(End end, std::string error);
    void ToggleLog();
    void SendBreak();
    void ToggleDtr();
    void ToggleRts();
    void OpenPortSettings();
    void ApplyPortSettings(const picker::PortSettings &p, bool afterReconnect = false);
    void ArmOnConnect(std::chrono::steady_clock::time_point when);
    std::string InfoText() const;
    std::string SetsText() const; // "default,kernel"

    boost::asio::io_context &io_;
    serial::Link &link_;
    console::OutputWriter &output_;
    highlight::Highlighter &highlighter_;
    RulesSource *rules_;
    SessionOptions options_;
    EscapeKeys escape_;
    serial::LineMode lineMode_;
    boost::asio::steady_timer flushTimer_;
    boost::asio::steady_timer rulesTimer_;
    boost::asio::steady_timer onConnectTimer_;
    boost::asio::steady_timer breakTimer_;
    boost::asio::steady_timer pasteTimer_;
    bool breaking_ = false; // a break is on: writes wait
    std::shared_ptr<PortSettingsInbox> inbox_;
    static void Deliver(const std::shared_ptr<PortSettingsInbox> &inbox, const picker::PortSettings &p);
    std::chrono::steady_clock::time_point onConnectDeadline_;
    std::string onConnect_; // not sent yet
    log::ScreenTimestamper ownStamper_;
    log::ScreenTimestamper *stamper_ = &ownStamper_;
    log::SessionLog *log_ = nullptr;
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
