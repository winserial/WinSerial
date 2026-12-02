// SPDX-License-Identifier: MIT
#include "app/Bridge.h"

#include "Version.h"
#include "console/InputReader.h"
#include "app/RulesSource.h"
#include "console/OutputWriter.h"
#include "highlight/Highlighter.h"
#include "serial/Link.h"
#include "util/Utf8.h"

#include <boost/asio/error.hpp>
#include <boost/asio/post.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>

namespace winserial::app
{
namespace asio = boost::asio;

std::chrono::milliseconds FlushDelay(const std::optional<serial::LineSettings> &settings)
{
    if (!settings)
        return std::chrono::milliseconds(50);
    const double ms = serial::CharTimeMicroseconds(*settings) * 16 / 1000.0;
    return std::chrono::milliseconds(std::clamp(static_cast<long long>(std::ceil(ms)), 20LL, 200LL));
}

Bridge::Bridge(asio::io_context &io, serial::Link &link, console::OutputWriter &output,
               highlight::Highlighter &highlighter, RulesSource *rules, SessionOptions options)
    : io_(io), link_(link), output_(output), highlighter_(highlighter), rules_(rules), options_(std::move(options)),
      lineMode_(options_.enter), flushTimer_(io), rulesTimer_(io), onConnectTimer_(io)
{
}

void Bridge::ArmOnConnect(std::chrono::steady_clock::time_point when)
{
    onConnectTimer_.expires_at(when); // cancels a previous wait
    onConnectTimer_.async_wait([this](const boost::system::error_code &ec) {
        if (ec || done_ || onConnect_.empty())
            return;
        std::string input;
        input.swap(onConnect_);
        SendToDevice(std::move(input)); // as typed, not through line mode
    });
}

Bridge::End Bridge::Run(console::InputReader &input)
{
    io_.restart();
    work_.emplace(asio::make_work_guard(io_));
    input.Start([this](std::string keys) {
        asio::post(io_, [this, keys = std::move(keys)] {
            if (!done_)
                OnKeys(keys);
        });
    });
    ReadDevice();
    ScheduleRulesCheck();
    if (!onConnect_.empty())
    {
        const auto now = std::chrono::steady_clock::now();
        onConnectDeadline_ = now + kOnConnectMaxWait;
        ArmOnConnect(now + kOnConnectQuiet);
    }
    io_.run();
    input.Stop();
    FlushPending();
    return end_;
}

void Bridge::ReadDevice()
{
    link_.AsyncRead(asio::buffer(readBuffer_),
                    [this](const boost::system::error_code &ec, std::size_t n) { OnDevice(ec, n); });
}

void Bridge::OnDevice(const boost::system::error_code &ec, std::size_t n)
{
    if (done_)
        return;
    if (ec)
    {
        Finish(End::Lost, "connection to " + link_.Name() + " lost: " + serial::DescribeLostError(ec));
        return;
    }
    received_ += n;
    const std::string_view bytes(readBuffer_.data(), n);
    if (log_)
        log_->Write(bytes); // the device's own bytes, before our colors
    if (!onConnect_.empty())
        ArmOnConnect((std::min)(std::chrono::steady_clock::now() + kOnConnectQuiet, onConnectDeadline_));
    WriteScreen(stamper_->Process(highlighter_.Process(bytes)));

    // Show a held-back partial line (e.g. a prompt) when no more data comes soon. Starting a new
    // wait cancels the previous one.
    flushTimer_.expires_after(options_.flushDelay);
    flushTimer_.async_wait([this](const boost::system::error_code &error) {
        if (!error && !done_)
            FlushPending();
    });
    ReadDevice();
}

void Bridge::FlushPending()
{
    WriteScreen(stamper_->Process(highlighter_.Flush()));
    output_.Flush();
}

void Bridge::WriteScreen(std::string_view bytes)
{
    if (bytes.empty())
        return;
    output_.Write(bytes);
    const char last = bytes.back();
    atLineStart_ = last == '\n' || last == '\r';
}

void Bridge::WriteLocal(const std::string &text)
{
    FlushPending(); // the device's partial line first
    WriteScreen(atLineStart_ ? text : "\r\n" + text);
}

void Bridge::OnKeys(const std::string &keys)
{
    EscapeResult r = escape_.Feed(keys);
    if (!r.toDevice.empty())
    {
        if (options_.echo)
        {
            auto out = lineMode_.Feed(r.toDevice);
            if (!out.toScreen.empty())
            {
                FlushPending();
                WriteScreen(out.toScreen);
            }
            SendToDevice(std::move(out.toDevice));
        }
        else
        {
            // Enter arrives as CR in VT input mode.
            std::string bytes;
            const std::string enter = serial::EnterBytes(options_.enter);
            for (char c : r.toDevice)
            {
                if (c == '\r')
                    bytes += enter;
                else
                    bytes += c;
            }
            SendToDevice(std::move(bytes));
        }
    }
    for (Command c : r.commands)
    {
        Execute(c);
        if (done_)
            return;
    }
}

void Bridge::Execute(Command command)
{
    switch (command)
    {
    case Command::Help:
        WriteLocal(EscapeKeys::HelpText());
        break;
    case Command::ToggleHighlight:
        FlushPending();
        highlighter_.SetEnabled(!highlighter_.Enabled());
        WriteLocal(std::string("[winserial] highlighting ") + (highlighter_.Enabled() ? "on" : "off") + "\r\n");
        break;
    case Command::ToggleEcho:
        options_.echo = !options_.echo;
        lineMode_.Clear();
        WriteLocal(std::string("[winserial] local echo ") + (options_.echo ? "on (line mode)" : "off") + "\r\n");
        break;
    case Command::ToggleLog:
        ToggleLog();
        break;
    case Command::ToggleTimestamps:
        stamper_->SetEnabled(!stamper_->Enabled());
        WriteLocal(std::string("[winserial] timestamps on screen ") + (stamper_->Enabled() ? "on" : "off") + "\r\n");
        break;
    case Command::Info:
        WriteLocal(InfoText());
        break;
    case Command::Reconnect:
        Finish(End::Reconnect, {});
        break;
    case Command::Exit:
        Finish(End::UserExit, {});
        break;
    case Command::Unknown:
        WriteLocal("[winserial] unknown command. Press Ctrl+] h for help\r\n");
        break;
    }
}

std::string Bridge::InfoText() const
{
    std::string enter = serial::ToString(options_.enter);
    for (auto &c : enter)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return std::string("WinSerial ") + APP_VERSION_FULL + "\r\n" +
           (options_.profileText.empty() ? std::string() : "Profile: " + options_.profileText + "\r\n") +
           "Port: " + options_.portText + "\r\n" +
           "Settings: " + options_.settingsText + "\r\n" +
           "Enter sends: " + enter + "\r\n" +
           "Local echo: " + (options_.echo ? "on" : "off") + "\r\n" +
           "Auto-reconnect: " + (options_.reconnect ? "on" : "off (Ctrl+] r reopens the port)") +
           (options_.reconnects > 0 ? ", reopened " + std::to_string(options_.reconnects) + " time(s)"
                                    : std::string()) +
           "\r\n" +
           "Highlighting: " + (highlighter_.Enabled() ? "on" : "off") +
           (highlighter_.Enabled() && highlighter_.InAltScreen() ? " (paused: full-screen app)" : "") +
           (rules_ ? " (sets: " + SetsText() + ")" : std::string()) + "\r\n" +
           "Log: " + (log_ && log_->IsOn() ? util::WideToUtf8(log_->Path().wstring()) : std::string("off")) + "\r\n" +
           "Timestamps on screen: " + (stamper_->Enabled() ? "on" : "off") + "\r\n" +
           "Received: " + std::to_string(received_) + " bytes, sent: " + std::to_string(sent_) + " bytes\r\n";
}

void Bridge::SendToDevice(std::string bytes)
{
    if (bytes.empty())
        return;
    pendingOut_ += bytes;
    StartWrite();
}

void Bridge::StartWrite()
{
    if (writing_ || pendingOut_.empty() || done_)
        return;
    writing_ = true;
    writeBuffer_ = std::move(pendingOut_);
    pendingOut_.clear();
    link_.AsyncWrite(asio::buffer(writeBuffer_), [this](const boost::system::error_code &ec, std::size_t n) {
        writing_ = false;
        if (done_)
            return;
        if (ec)
        {
            Finish(End::Lost, "connection to " + link_.Name() + " lost: " + serial::DescribeLostError(ec));
            return;
        }
        sent_ += n;
        StartWrite();
    });
}

std::string Bridge::SetsText() const
{
    std::string text;
    for (const auto &s : rules_->Sets())
        text += (text.empty() ? "" : ",") + s;
    return text;
}

void Bridge::ScheduleRulesCheck()
{
    if (!rules_)
        return;
    rulesTimer_.expires_after(kRulesCheckInterval);
    rulesTimer_.async_wait([this](const boost::system::error_code &ec) {
        if (ec || done_)
            return;
        if (rules_->Changed())
            ReloadRules();
        ScheduleRulesCheck();
    });
}

void Bridge::ReloadRules()
{
    auto loaded = rules_->Load();
    std::string text = "[winserial] highlight rules reloaded: " + std::to_string(loaded.ruleCount) + " rules (" +
                       (loaded.fileFound ? "" : "file removed, built-in ") + "sets: " + SetsText() + ")\r\n";
    for (const auto &m : loaded.messages)
        text += "  " + m + "\r\n";
    FlushPending();
    highlighter_.SetRules(loaded.compiled.matcher, loaded.compiled.styles);
    WriteLocal(text);
}

void Bridge::ToggleLog()
{
    if (!log_)
    {
        WriteLocal("[winserial] the session log is not available here\r\n");
        return;
    }
    if (log_->IsOn())
    {
        const std::string path = util::WideToUtf8(log_->Path().wstring());
        log_->Stop();
        WriteLocal("[winserial] log closed: " + path + "\r\n");
        return;
    }
    std::string error;
    if (!log_->Start(&error))
    {
        WriteLocal("[winserial] cannot start the log: " + error + "\r\n");
        return;
    }
    WriteLocal("[winserial] logging " + link_.Name() + " to " + util::WideToUtf8(log_->Path().wstring()) +
               "\r\n  (what the device sends, including the echo of what you type)\r\n");
}

void Bridge::Finish(End end, std::string error)
{
    if (done_)
        return;
    done_ = true;
    end_ = end;
    error_ = std::move(error);
    flushTimer_.cancel();
    rulesTimer_.cancel();
    onConnectTimer_.cancel();
    link_.Close(); // cancels the pending read
    work_.reset();
}

} // namespace winserial::app
