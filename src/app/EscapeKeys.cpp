// SPDX-License-Identifier: MIT
#include "app/EscapeKeys.h"

namespace winserial::app
{

EscapeResult EscapeKeys::Feed(std::string_view keys)
{
    EscapeResult r;
    for (char c : keys)
    {
        if (!armed_)
        {
            if (c == escape_)
                armed_ = true;
            else
                r.toDevice += c;
            continue;
        }

        armed_ = false;
        if (c == escape_)
        {
            r.toDevice += c; // escape key twice: send it
            continue;
        }
        // Every command key works with or without Ctrl (and Shift): Ctrl+letter arrives as
        // 0x01..0x1a. So Ctrl+I is also Tab and Ctrl+H also Ctrl+Backspace; plain Backspace is 0x7f.
        char k = c;
        if (k >= 0x01 && k <= 0x1a)
            k = static_cast<char>('a' + k - 1);
        if (k >= 'A' && k <= 'Z')
            k = static_cast<char>(k - 'A' + 'a');
        switch (k)
        {
        case 'h':
        case '?': r.commands.push_back(Command::Help); break;
        case 'f': r.commands.push_back(Command::ToggleHighlight); break;
        case 'e': r.commands.push_back(Command::ToggleEcho); break;
        case 'l': r.commands.push_back(Command::ToggleLog); break;
        case 't': r.commands.push_back(Command::ToggleTimestamps); break;
        case 'b': r.commands.push_back(Command::Break); break;
        case 'd': r.commands.push_back(Command::ToggleDtr); break;
        case 's': r.commands.push_back(Command::ToggleRts); break;
        case 'p': r.commands.push_back(Command::PortSettings); break;
        case 'i': r.commands.push_back(Command::Info); break;
        case 'r': r.commands.push_back(Command::Reconnect); break;
        case 'x': r.commands.push_back(Command::Exit); break;
        default: r.commands.push_back(Command::Unknown); break;
        }
    }
    return r;
}

std::string EscapeKeys::HelpText()
{
    return "WinSerial commands: press Ctrl+] then (with or without Ctrl)\r\n"
           "  h, ?  this help\r\n"
           "  f  toggle keyword highlighting\r\n"
           "  e  toggle local echo (line mode: edit a line, send it with Enter)\r\n"
           "  l  session log to a file on/off\r\n"
           "  t  timestamps on screen on/off\r\n"
           "  b  send a break (250 ms)\r\n"
           "  d  toggle DTR    s  toggle RTS\r\n"
           "  p  port settings (baud rate, frame, DTR/RTS, paste delay) without closing the port\r\n"
           "  i  port and session info\r\n"
           "  r  reopen the port now (also while waiting for it to come back)\r\n"
           "  x  close the port and exit\r\n"
           "  Ctrl+]  send Ctrl+] to the device\r\n";
}

} // namespace winserial::app
