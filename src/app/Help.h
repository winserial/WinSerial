// SPDX-License-Identifier: MIT
// The start banner shown when a session begins.
#pragma once

#include <string>

namespace winserial::app
{

// Version, port and settings, and the help key. `label` e.g. "COM6" or "Pi4 console (COM6)",
// `settings` e.g. "115200 8N1".
std::string BannerText(const std::string &label, const std::string &settings);

} // namespace winserial::app
