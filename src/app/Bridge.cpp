// SPDX-License-Identifier: MIT
#include "app/Bridge.h"

#include "Version.h"
#include "console/InputReader.h"
#include "app/RulesSource.h"
#include "console/OutputWriter.h"
#include "highlight/Highlighter.h"
#include "picker/PortSettingsDialog.h"
#include "serial/Link.h"
#include "util/Utf8.h"

#include <boost/asio/error.hpp>
#include <boost/asio/post.hpp>

#include <algorithm>
#include <cctype>
#include <atomic>
#include <cmath>
#include <mutex>
#include <thread>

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
      lineMode_(options_.enter), flushTimer_(io), rulesTimer_(io), onConnectTimer_(io), breakTimer_(io),
      pasteTimer_(io)
{
}

namespace
{
std::atomic<bool> g_portDialogOpen{false}; // one dialog at a time, across reconnects

// "CR", "LF", "CRLF" (Ctrl+] i and the port settings line)
std::string EnterText(serial::EnterMode mode)
{
    std::string text = serial::ToString(mode);
    for (auto &c : text)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return text;
}
} // namespace

Bridge::~Bridge()
{
    if (inbox_)
    {
        std::lock_guard<std::mutex> lock(inbox_->m);
        if (inbox_->bridge == this)
            inbox_->bridge = nullptr;
    }
}

// On the session's thread: to the running bridge, else kept for the next one.
void Bridge::Deliver(const std::shared_ptr<PortSettingsInbox> &inbox, const picker::PortSettings &p)
{
    std::lock_guard<std::mutex> lock(inbox->m);
    if (inbox->bridge && !inbox->bridge->done_)
        inbox->bridge->ApplyPortSettings(p);
    else
        inbox->pending = p;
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
    if (inbox_)
    {
        std::lock_guard<std::mutex> lock(inbox_->m);
        inbox_->bridge = this;
        inbox_->io = &io_;
        if (inbox_->pending)
        {
            // Applied while the port was gone: apply to the reopened one.
            asio::post(io_, [this, p = *inbox_->pending] {
                if (!done_)
                    ApplyPortSettings(p, true);
            });
            inbox_->pending.reset();
        }
    }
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
    // Keys typed between the end of run() and Stop() were posted after the loop ended. Run them
    // now, while this bridge exists (done_ is set: they are dropped); left in the queue, the next
    // bridge's run() would call them on this destroyed object.
    RunLeftoverHandlers(io_);
    if (inbox_)
    {
        std::lock_guard<std::mutex> lock(inbox_->m);
        if (inbox_->bridge == this)
            inbox_->bridge = nullptr;
    }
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
    if (log_)
    {
        if (const std::string failure = log_->TakeFailure(); !failure.empty())
            WriteLocal("[winserial] log stopped: " + failure + "\r\n");
    }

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
    case Command::Break:
        SendBreak();
        break;
    case Command::ToggleDtr:
        ToggleDtr();
        break;
    case Command::ToggleRts:
        ToggleRts();
        break;
    case Command::PortSettings:
        OpenPortSettings();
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
    const std::string enter = EnterText(options_.enter);
    return std::string("WinSerial ") + APP_VERSION_FULL + "\r\n" +
           (options_.profileText.empty() ? std::string() : "Profile: " + options_.profileText + "\r\n") +
           "Port: " + options_.portText + "\r\n" +
           "Settings: " + options_.settingsText + "\r\n" +
           "Control lines: " + serial::Describe(options_.lines, options_.settings.flow) + "\r\n" +
           "Paste delay: " + (options_.pasteDelayMs ? std::to_string(options_.pasteDelayMs) + " ms" : std::string("off")) +
           "\r\n" +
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
    if (writing_ || pendingOut_.empty() || done_ || breaking_)
        return;
    writing_ = true;
    const bool paced = options_.pasteDelayMs > 0;
    if (paced)
    {
        // One byte, then a pause: for devices with a small receive buffer.
        writeBuffer_ = pendingOut_.substr(0, 1);
        pendingOut_.erase(0, 1);
    }
    else
    {
        writeBuffer_ = std::move(pendingOut_);
        pendingOut_.clear();
    }
    link_.AsyncWrite(asio::buffer(writeBuffer_), [this, paced](const boost::system::error_code &ec, std::size_t n) {
        if (done_)
            return;
        if (ec)
        {
            writing_ = false;
            Finish(End::Lost, "connection to " + link_.Name() + " lost: " + serial::DescribeLostError(ec));
            return;
        }
        sent_ += n;
        if (!paced)
        {
            writing_ = false;
            StartWrite();
            return;
        }
        pasteTimer_.expires_after(std::chrono::milliseconds(options_.pasteDelayMs));
        pasteTimer_.async_wait([this](const boost::system::error_code &error) {
            writing_ = false;
            if (!error && !done_)
                StartWrite();
        });
    });
}

void Bridge::SendBreak()
{
    if (breaking_)
        return;
    std::string error;
    if (!link_.SetBreak(true, &error))
    {
        WriteLocal("[winserial] " + error + "\r\n");
        return;
    }
    breaking_ = true;
    WriteLocal("[winserial] break sent (" + std::to_string(kBreakTime.count()) + " ms)\r\n");
    breakTimer_.expires_after(kBreakTime);
    breakTimer_.async_wait([this](const boost::system::error_code &ec) {
        if (ec || done_)
            return;
        breaking_ = false;
        std::string clearError;
        if (!link_.SetBreak(false, &clearError))
            WriteLocal("[winserial] " + clearError + "\r\n");
        StartWrite(); // what was typed during the break
    });
}

void Bridge::ToggleDtr()
{
    const bool on = !options_.lines.dtr;
    std::string error;
    if (!link_.SetDtr(on, &error))
    {
        WriteLocal("[winserial] " + error + "\r\n");
        return;
    }
    options_.lines.dtr = on;
    WriteLocal(std::string("[winserial] DTR ") + (on ? "on" : "off") + "\r\n");
}

void Bridge::ToggleRts()
{
    if (options_.settings.flow == serial::FlowControl::RtsCts)
    {
        WriteLocal("[winserial] RTS is driven by RTS/CTS flow control (Ctrl+] p changes it)\r\n");
        return;
    }
    const bool on = !options_.lines.rts;
    std::string error;
    if (!link_.SetRts(on, &error))
    {
        WriteLocal("[winserial] " + error + "\r\n");
        return;
    }
    options_.lines.rts = on;
    WriteLocal(std::string("[winserial] RTS ") + (on ? "on" : "off") + "\r\n");
}

void Bridge::OpenPortSettings()
{
    if (g_portDialogOpen.exchange(true))
    {
        WriteLocal("[winserial] the port settings dialog is already open\r\n");
        return;
    }
    if (!inbox_)
    {
        inbox_ = std::make_shared<PortSettingsInbox>();
        inbox_->bridge = this;
        inbox_->io = &io_;
    }
    picker::PortSettings current;
    current.settings = options_.settings;
    current.lines = options_.lines;
    current.enter = options_.enter;
    current.pasteDelayMs = options_.pasteDelayMs;
    WriteLocal("[winserial] port settings: see the dialog (the port stays open)\r\n");
    output_.Flush();

    // Its own thread, so the port is still read while the dialog is open (a modal dialog on this
    // thread would stop the session, and the driver's buffer would overflow on a busy device).
    std::thread([inbox = inbox_, form = picker::FormFromPortSettings(current), name = link_.Name()]() mutable {
        const bool applied = picker::ShowPortSettingsDialog(form, name);
        g_portDialogOpen = false;
        if (!applied)
            return;
        const picker::PortSettings p = picker::PortSettingsFromForm(form);
        std::lock_guard<std::mutex> lock(inbox->m);
        if (!inbox->bridge)
        {
            inbox->pending = p; // the port is gone for now: the next bridge applies it
            return;
        }
        // A bridge is registered, so its io_context exists; the session's thread applies it.
        asio::post(*inbox->io, [inbox, p] { Deliver(inbox, p); });
    }).detach();
}

void Bridge::ApplyPortSettings(const picker::PortSettings &p, bool afterReconnect)
{
    if (afterReconnect)
        WriteLocal("[winserial] applying the port settings from the dialog (applied while the port was gone)\r\n");
    if (p.settings == options_.settings && p.lines == options_.lines && p.enter == options_.enter &&
        p.pasteDelayMs == options_.pasteDelayMs)
    {
        WriteLocal("[winserial] port settings not changed\r\n");
        return;
    }
    std::string error;
    if (!link_.Reconfigure(p.settings, p.lines, &error))
    {
        WriteLocal("[winserial] " + error + " (settings not changed)\r\n");
        return;
    }
    options_.settings = p.settings;
    options_.lines = p.lines;
    options_.enter = p.enter;
    options_.pasteDelayMs = p.pasteDelayMs;
    lineMode_.SetEnter(p.enter);
    if (link_.IsPort())
    {
        options_.settingsText = serial::Describe(p.settings);
        options_.flushDelay = FlushDelay(p.settings);
    }
    WriteLocal("[winserial] " + link_.Name() + ": " + serial::Describe(p.settings) + ", " +
               serial::Describe(p.lines, p.settings.flow) + ", Enter sends " + EnterText(p.enter) +
               ", paste delay " + (p.pasteDelayMs ? std::to_string(p.pasteDelayMs) + " ms" : std::string("off")) +
               "\r\n");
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
    pasteTimer_.cancel();
    breakTimer_.cancel();
    if (breaking_)
    {
        std::string ignored;
        link_.SetBreak(false, &ignored);
        breaking_ = false;
    }
    link_.Close(); // cancels the pending read
    work_.reset();
}

} // namespace winserial::app
