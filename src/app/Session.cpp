// SPDX-License-Identifier: Apache-2.0
// Derived from SerialPortForWindowsTerminal by Zhou-zhi-peng
// (https://github.com/Zhou-zhi-peng/SerialPortForWindowsTerminal), with changes by wjdready
// (echo mode, Ctrl+A hotkeys).
// Modified by winserial: moved out of WinSerial.cpp; keyword highlighting, help, line buffer with
// a 50 ms flush timer; the two stream directions are methods of one class instead of a template
// with global flags.
#include "app/Session.h"

#include "app/Help.h"
#include "highlight/Colorize.h"
#include "ui/Dialogs.h"

#include <windows.h>

#include <boost/asio/read.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/windows/stream_handle.hpp>
#include <boost/asio/write.hpp>

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace winserial::app
{

namespace
{

constexpr char kCtrlA = 1;
constexpr char kCtrlE = 5;
constexpr char kCtrlF = 6;
constexpr char kCtrlH = 8;
constexpr char kCtrlI = 9;
constexpr char kCtrlX = 24;
constexpr size_t kBufferSize = 1024;
constexpr size_t kMaxLine = 4096;
constexpr auto kFlushDelay = std::chrono::milliseconds(50);

void PrintError(const boost::system::error_code &ec)
{
    std::cerr << "\033[31m" << "error : " << ec.message() << "\033[0m" << std::endl;
}

class Session
{
public:
    Session(boost::asio::io_context &io, boost::asio::serial_port &port, config::SerialConfig &cfg)
        : port_(port), cfg_(cfg), keyboard_(io), flushTimer_(io)
    {
        recvBuffer_.resize(kBufferSize);
        sendBuffer_.resize(kBufferSize);
    }

    boost::system::error_code Start()
    {
        boost::system::error_code ec;
        auto conin = CreateFileW(L"CONIN$", FILE_GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                 FILE_FLAG_OVERLAPPED, nullptr);
        if (keyboard_.assign(conin, ec))
            return ec;
        ReadSerial();
        ReadKeyboard();
        return ec;
    }

private:
    // ---- serial port -> console (with coloring) ----

    void ReadSerial()
    {
        port_.async_read_some(boost::asio::buffer(recvBuffer_),
                              [this](const boost::system::error_code &ec, std::size_t n) { OnSerial(ec, n); });
    }

    void OnSerial(const boost::system::error_code &ec, std::size_t n)
    {
        if (ec)
        {
            PrintError(ec);
            return;
        }
        for (size_t i = 0; i < n; i++)
        {
            uint8_t ch = recvBuffer_[i];
            recvLine_.push_back(ch);
            // Print on a line end, or when the buffer is full
            if (ch == '\n' || ch == '\r' || recvLine_.size() > kMaxLine)
                PrintRecvLine();
        }

        // Print a partial line once no more data has come for a while (starting a new wait
        // cancels the previous one).
        flushTimer_.expires_after(kFlushDelay);
        flushTimer_.async_wait([this](const boost::system::error_code &error) {
            if (!error && !recvLine_.empty())
                PrintRecvLine();
        });

        ReadSerial();
    }

    void PrintRecvLine()
    {
        std::string line(recvLine_.begin(), recvLine_.end());
        std::cout << (cfg_.KeywordHighlighting == 1 ? highlight::ColorizeString(line) : line);
        std::cout.flush();
        recvLine_.clear();
    }

    // ---- keyboard -> serial port ----

    void ReadKeyboard()
    {
        keyboard_.async_read_some(boost::asio::buffer(sendBuffer_),
                                  [this](const boost::system::error_code &ec, std::size_t n) { OnKeyboard(ec, n); });
    }

    void OnKeyboard(const boost::system::error_code &ec, std::size_t n)
    {
        if (ec)
        {
            PrintError(ec);
            return;
        }

        bool handled = HandleHotkeys(n);
        if (!handled && cfg_.EchoMode == 1)
        {
            LineMode(n);
            handled = true;
        }

        if (handled)
        {
            ReadKeyboard();
            return;
        }

        // Char mode: send the keys as they are
        boost::asio::async_write(port_, boost::asio::const_buffer(sendBuffer_.data(), n),
                                 [this](const boost::system::error_code &error, std::size_t) {
                                     if (error)
                                         PrintError(error);
                                     else
                                         ReadKeyboard();
                                 });
    }

    // Ctrl+A starts command mode; the next key is the command. Returns true when the keys were
    // used for this (then nothing of this read is sent).
    bool HandleHotkeys(std::size_t n)
    {
        for (size_t i = 0; i < n; i++)
        {
            char ch = static_cast<char>(sendBuffer_[i]);
            if (ch == kCtrlA)
            {
                ctrlAPressed_ = true;
                return true;
            }
            if (ctrlAPressed_)
            {
                ctrlAPressed_ = false;
                RunCommand(ch);
                return true;
            }
        }
        return false;
    }

    void RunCommand(char ch)
    {
        switch (ch)
        {
        case kCtrlX:
            if (MessageBoxW(nullptr, L"Are you sure you want to exit?", L"Exit Confirmation",
                            MB_YESNO | MB_ICONQUESTION) == IDYES)
            {
                keyboard_.cancel();
                port_.cancel();
                std::exit(0);
            }
            break;
        case kCtrlE:
            ToggleEchoMode();
            break;
        case kCtrlF:
            ToggleKeywordHighlighting();
            break;
        case kCtrlH:
            std::cout << HelpText(cfg_);
            std::cout.flush();
            break;
        case kCtrlI:
            ui::ShowAboutDialog(GetForegroundWindow());
            break;
        default:
            break;
        }
    }

    void ToggleEchoMode()
    {
        cfg_.EchoMode = (cfg_.EchoMode == 0) ? 1 : 0;
        lineBuffer_.clear();
        std::cout << std::endl << "\033[32mEcho mode: " << (cfg_.EchoMode == 0 ? "Off" : "On") << "\033[0m" << std::endl;
        config::WriteSerialConfig(cfg_);
    }

    void ToggleKeywordHighlighting()
    {
        cfg_.KeywordHighlighting = (cfg_.KeywordHighlighting == 1) ? 0 : 1;
        lineBuffer_.clear();
        std::cout << std::endl
                  << "\033[32mKeyword Highlighting: " << (cfg_.KeywordHighlighting == 1 ? "On" : "Off") << "\033[0m"
                  << std::endl;
        config::WriteSerialConfig(cfg_);
    }

    // Echo mode: edit a line locally (shown as typed), send it with CR LF on Enter.
    void LineMode(std::size_t n)
    {
        for (size_t i = 0; i < n; i++)
        {
            uint8_t ch = sendBuffer_[i];

            // Backspace or Delete
            if (ch == 8 || ch == 127)
            {
                if (!lineBuffer_.empty())
                {
                    lineBuffer_.pop_back();
                    std::cout << "\b \b";
                }
                continue;
            }

            if (ch == '\r' || ch == '\n')
            {
                lineBuffer_.push_back('\r');
                lineBuffer_.push_back('\n');
                boost::asio::write(port_, boost::asio::buffer(lineBuffer_.data(), lineBuffer_.size()));
                lineBuffer_.clear();
                std::cout << "\n";
                continue;
            }

            lineBuffer_.push_back(ch);
            std::cout << static_cast<char>(ch);
            std::cout.flush();
        }
    }

    boost::asio::serial_port &port_;
    config::SerialConfig &cfg_;
    boost::asio::windows::stream_handle keyboard_;
    boost::asio::steady_timer flushTimer_;
    std::vector<uint8_t> recvBuffer_;
    std::vector<uint8_t> sendBuffer_;
    std::vector<uint8_t> recvLine_;   // serial data not printed yet
    std::vector<uint8_t> lineBuffer_; // line being typed in echo mode
    bool ctrlAPressed_ = false;
};

} // namespace

boost::system::error_code RunSession(boost::asio::io_context &io, boost::asio::serial_port &port,
                                     config::SerialConfig &cfg)
{
    Session session(io, port, cfg);
    auto ec = session.Start();
    if (ec)
        return ec;
    io.run();
    return ec;
}

} // namespace winserial::app
