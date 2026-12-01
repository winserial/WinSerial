// SPDX-License-Identifier: Apache-2.0
// Derived from SerialPortForWindowsTerminal by Zhou-zhi-peng
// (https://github.com/Zhou-zhi-peng/SerialPortForWindowsTerminal), with changes by wjdready.
// Modified by winserial: moved out of WinSerial.cpp; the Registry key is a parameter (tests).
//
// Serial port settings kept in HKCU\SOFTWARE\WinSerial (1.x format, replaced by JSON files in M3).
#pragma once

#include <windows.h>

namespace winserial::config
{

constexpr const wchar_t *kRegistryKey = L"SOFTWARE\\WinSerial";

struct SerialConfig
{
    DWORD Serial = 0;              // COM port number (5 = COM5); 0 = none chosen yet
    DWORD BaudRate = 9600;
    DWORD WordLength = 8;
    DWORD StopBit = ONESTOPBIT;    // 0 = 1, 1 = 1.5, 2 = 2
    DWORD Parity = NOPARITY;       // 0 = none, 1 = odd, 2 = even
    DWORD FlowControl = 0;         // 0 = none, 1 = XON/XOFF, 2 = RTS/CTS
    DWORD KeywordHighlighting = 1; // 0 = off, 1 = on
    DWORD EchoMode = 0;            // 0 = off (char mode), 1 = on (line mode)
};

// Reads the settings from HKCU\<key>; values that are missing keep their defaults.
SerialConfig ReadSerialConfig(const wchar_t *key = kRegistryKey);

// Writes all settings to HKCU\<key>, creating the key if needed.
void WriteSerialConfig(const SerialConfig &cfg, const wchar_t *key = kRegistryKey);

} // namespace winserial::config
