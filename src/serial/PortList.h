// SPDX-License-Identifier: Apache-2.0
// Derived from SerialPortForWindowsTerminal by Zhou-zhi-peng
// (https://github.com/Zhou-zhi-peng/SerialPortForWindowsTerminal), with changes by wjdready.
// Modified by winserial: moved out of WinSerial.cpp; entry formatting split out for tests.
//
// COM ports present now, from HKLM\HARDWARE\DEVICEMAP\SERIALCOMM.
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace winserial::serial
{

// Display name ("Silabser0 (COM5)") and port number (5).
using PortEntry = std::pair<std::wstring, int>;

// One SERIALCOMM value: name "\Device\Silabser0", data "COM5" -> {"Silabser0 (COM5)", 5}.
PortEntry MakePortEntry(const std::wstring &valueName, const std::wstring &portName);

std::vector<PortEntry> GetAllPorts();

} // namespace winserial::serial
