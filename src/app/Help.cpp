// SPDX-License-Identifier: MIT
#include "app/Help.h"

#include "Version.h"

namespace winserial::app
{

std::string BannerText(const std::string &label, const std::string &settings)
{
    return std::string("\x1b[36mWinSerial ") + APP_VERSION_STR + " - " + label + " " + settings + "\x1b[0m\r\n" +
           "\x1b[33mPress Ctrl+] then h for help\x1b[0m\r\n"
           "\r\n";
}

} // namespace winserial::app
