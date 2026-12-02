// SPDX-License-Identifier: MIT
#include "app/Reconnect.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <chrono>

namespace winserial::app
{
namespace
{

void Write(const std::string &text)
{
    DWORD written = 0;
    ::WriteFile(::GetStdHandle(STD_OUTPUT_HANDLE), text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
}

bool SameText(const std::string &a, const std::string &b)
{
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::toupper(static_cast<unsigned char>(x)) == std::toupper(static_cast<unsigned char>(y));
           });
}

} // namespace

std::string AfterText(int seconds)
{
    return seconds > 0 ? " after " + std::to_string(seconds) + " s" : std::string();
}

std::string FitWidth(const std::string &text, int columns)
{
    if (columns <= 0)
        return {};
    // Count code points (the text is UTF-8; port names and messages are narrow characters).
    int count = 0;
    for (size_t i = 0; i < text.size(); ++i)
    {
        if ((static_cast<unsigned char>(text[i]) & 0xC0) == 0x80)
            continue;
        if (++count > columns)
        {
            // Cut before this character, leaving room for "...".
            std::string out;
            int kept = 0;
            for (size_t j = 0; j < text.size() && kept < std::max(0, columns - 3); ++j)
            {
                out += text[j];
                if (j + 1 >= text.size() || (static_cast<unsigned char>(text[j + 1]) & 0xC0) != 0x80)
                    ++kept;
            }
            return out + std::string(static_cast<size_t>(std::min(3, columns)), '.');
        }
    }
    return text;
}

std::string WaitingText(const std::string &port, int seconds, const std::string &reason)
{
    // The reason last: it is what gets cut on a narrow window, not the keys.
    return "[winserial] waiting for " + port + " (" + std::to_string(seconds) + " s) - Enter: try now, Esc: stop" +
           (reason.empty() ? "" : " - " + reason);
}

std::string TerminalResetSequence(bool leaveAltScreen)
{
    return std::string(leaveAltScreen ? "\x1b[?1049l" : "") +
           "\x1b[0m"                                       // colors and attributes
           "\x1b[?25h"                                     // show the cursor
           "\x1b[?1000l\x1b[?1002l\x1b[?1003l\x1b[?1006l"  // mouse reporting off
           "\x1b[?2004l"                                   // bracketed paste off
           "\x1b[?1l\x1b>";                                // normal cursor keys and keypad
}

PortIdentity IdentityOf(const std::vector<serial::PortInfo> &ports, const std::string &portName)
{
    for (const auto &p : ports)
    {
        if (SameText(p.name, portName))
            return {p.usbId, p.serial, p.usbInterface};
    }
    return {};
}

std::optional<std::string> FindMovedPort(const std::vector<serial::PortInfo> &ports, const PortIdentity &identity,
                                         const std::string &portName)
{
    if (!identity.Known())
        return std::nullopt;
    for (const auto &p : ports)
    {
        if (!SameText(p.name, portName) && SameText(p.usbId, identity.usbId) && p.serial == identity.serial &&
            p.usbInterface == identity.usbInterface)
            return p.name;
    }
    return std::nullopt;
}

WaitChoice WaitBeforeRetry(const std::string &status, int milliseconds)
{
    HANDLE in = ::GetStdHandle(STD_INPUT_HANDLE);
    using clock = std::chrono::steady_clock;
    const auto deadline = clock::now() + std::chrono::milliseconds(milliseconds);
    bool armedEscape = false; // Ctrl+] pressed: the next key is a command (x = stop, r = now)
    // One line only: "\r\x1b[K" can only clear the last line of a wrapped one.
    CONSOLE_SCREEN_BUFFER_INFO info{};
    const int width = ::GetConsoleScreenBufferInfo(::GetStdHandle(STD_OUTPUT_HANDLE), &info)
                          ? info.srWindow.Right - info.srWindow.Left + 1
                          : 80;
    Write("\r\x1b[K\x1b[36m" + FitWidth(status, width - 1) + "\x1b[0m");

    for (;;)
    {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - clock::now()).count();
        if (left <= 0)
            return WaitChoice::RetryNow;
        if (::WaitForSingleObject(in, static_cast<DWORD>(std::min<long long>(left, 200))) != WAIT_OBJECT_0)
            continue;
        INPUT_RECORD records[64];
        DWORD count = 0;
        if (!::ReadConsoleInputW(in, records, static_cast<DWORD>(std::size(records)), &count))
            continue;
        std::wstring keys;
        for (DWORD i = 0; i < count; ++i)
        {
            const INPUT_RECORD &r = records[i];
            if (r.EventType == KEY_EVENT && r.Event.KeyEvent.bKeyDown && r.Event.KeyEvent.uChar.UnicodeChar)
                keys += r.Event.KeyEvent.uChar.UnicodeChar;
        }
        for (size_t i = 0; i < keys.size(); ++i)
        {
            const wchar_t ch = keys[i];
            // An escape sequence (arrow, function key) is not the Esc key: skip it.
            if (ch == 0x1b && i + 1 < keys.size() && (keys[i + 1] == L'[' || keys[i + 1] == L'O'))
            {
                i += 2;
                while (i < keys.size() && !(keys[i] >= 0x40 && keys[i] <= 0x7e))
                    ++i;
                continue;
            }
            if (armedEscape)
            {
                armedEscape = false;
                if (ch == L'x' || ch == L'X' || ch == 0x18)
                    return WaitChoice::Stop;
                if (ch == L'r' || ch == L'R' || ch == 0x12)
                    return WaitChoice::RetryNow;
                continue;
            }
            if (ch == 0x1d) // Ctrl+]
                armedEscape = true;
            else if (ch == L'\r' || ch == L'r' || ch == L'R')
                return WaitChoice::RetryNow;
            else if (ch == 0x1b || ch == 0x03 || ch == L'q' || ch == L'Q') // Esc, Ctrl+C, q
                return WaitChoice::Stop;
        }
    }
}

} // namespace winserial::app
