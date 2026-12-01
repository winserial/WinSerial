// SPDX-License-Identifier: MIT
#include "app/Help.h"

#include "Version.h"

namespace winserial::app
{

std::string BannerText()
{
    return std::string("\033[36mWinSerial ") + APP_VERSION_STR + "\033[0m\n"
           "\033[33mPress Ctrl+A then Ctrl+H for help\033[0m\n"
           "\n";
}

std::string HelpText(const config::SerialConfig &cfg)
{
    std::string s;
    s += "\n";
    s += "------------------------\n";
    s += std::string("\033[36mWinSerial ") + APP_VERSION_FULL + "\033[0m\n";
    s += "\n";
    s += "Current configurations:\n";
    s += std::string("\033[32m  Keyword Highlighting: ") + (cfg.KeywordHighlighting == 0 ? "Off" : "On") + "\033[0m\n";
    s += std::string("\033[32m             Echo mode: ") + (cfg.EchoMode == 0 ? "Off" : "On") + "\033[0m\n";
    s += "\n";
    s += "Hotkeys (You must press Ctrl+A first to enter Command Mode,\n";
    s += "         followed by one of the action keys below):\n";
    s += "\033[33m  Ctrl+A, Ctrl+F: Toggle automatic Keyword Highlighting (On / Off)\033[0m\n";
    s += "\033[33m  Ctrl+A, Ctrl+E: Toggle local Echo mode (On / Off)\033[0m\n";
    s += "\033[33m  Ctrl+A, Ctrl+I: Display application version and information dialog\033[0m\n";
    s += "\033[33m  Ctrl+A, Ctrl+H: Display this help menu\033[0m\n";
    s += "\033[33m  Ctrl+A, Ctrl+X: Safely disconnect and exit the application\033[0m\n";
    s += "------------------------\n";
    s += "\n";
    return s;
}

} // namespace winserial::app
