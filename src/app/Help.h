// SPDX-License-Identifier: MIT
// Texts shown in the terminal: the start banner and the Ctrl+A, Ctrl+H help.
#pragma once

#include "config/RegistrySettings.h"

#include <string>

namespace winserial::app
{

// Version line and the hint for the help key.
std::string BannerText();

// Current settings and the list of Ctrl+A hotkeys.
std::string HelpText(const config::SerialConfig &cfg);

} // namespace winserial::app
