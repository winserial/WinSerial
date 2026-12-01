// SPDX-License-Identifier: MIT
// Folders WinSerial uses.
#pragma once

#include <filesystem>

namespace winserial::util
{

// %USERPROFILE% (falls back to the current directory if unset).
std::filesystem::path HomeDir();

// WinSerial settings folder: %WINSERIAL_CONFIG_DIR% if set (tests, portable use), else %APPDATA%\WinSerial.
std::filesystem::path ConfigDir();

} // namespace winserial::util
