// SPDX-License-Identifier: MIT
// The start banner shown when a session begins.
#pragma once

#include <string>

namespace winserial::app
{

// Version, port and settings, and the help key. `portName` e.g. "COM6", `settings` "115200 8N1".
std::string BannerText(const std::string &portName, const std::string &settings);

} // namespace winserial::app
