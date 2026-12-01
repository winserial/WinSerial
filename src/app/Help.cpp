// SPDX-License-Identifier: MIT
#include "app/Help.h"

#include "Version.h"

namespace winserial::app
{

std::string BannerText(const std::string &portName, const std::string &settings)
{
    return std::string("\x1b[36mWinSerial ") + APP_VERSION_STR + " - " + portName + " " + settings + "\x1b[0m\r\n" +
           "\x1b[33mPress Ctrl+] then h for help (Ctrl+A now goes to the device)\x1b[0m\r\n"
           "\r\n";
}

} // namespace winserial::app
