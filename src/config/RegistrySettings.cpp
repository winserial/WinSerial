// SPDX-License-Identifier: Apache-2.0
// Derived from SerialPortForWindowsTerminal by Zhou-zhi-peng
// (https://github.com/Zhou-zhi-peng/SerialPortForWindowsTerminal), with changes by wjdready.
// Modified by winserial: moved out of WinSerial.cpp; the Registry key is a parameter (tests);
// reading no longer sets a global highlight flag.
#include "config/RegistrySettings.h"

namespace winserial::config
{

namespace
{

void WriteDword(HKEY key, const wchar_t *name, DWORD value)
{
    ::RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE *>(&value), sizeof(value));
}

void ReadDword(HKEY key, const wchar_t *name, DWORD &value)
{
    DWORD type = REG_DWORD;
    DWORD size = sizeof(DWORD);
    ::RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE *>(&value), &size);
}

} // namespace

SerialConfig ReadSerialConfig(const wchar_t *key)
{
    SerialConfig cfg;
    HKEY hKey;
    if (::RegOpenKeyExW(HKEY_CURRENT_USER, key, 0, KEY_READ, &hKey) == ERROR_SUCCESS)
    {
        ReadDword(hKey, L"Serial", cfg.Serial);
        ReadDword(hKey, L"BaudRate", cfg.BaudRate);
        ReadDword(hKey, L"WordLength", cfg.WordLength);
        ReadDword(hKey, L"StopBit", cfg.StopBit);
        ReadDword(hKey, L"Parity", cfg.Parity);
        ReadDword(hKey, L"FlowControl", cfg.FlowControl);
        ReadDword(hKey, L"KeywordHighlighting", cfg.KeywordHighlighting);
        ReadDword(hKey, L"EchoMode", cfg.EchoMode);
        ::RegCloseKey(hKey);
    }
    return cfg;
}

void WriteSerialConfig(const SerialConfig &cfg, const wchar_t *key)
{
    HKEY hKey;
    if (::RegCreateKeyW(HKEY_CURRENT_USER, key, &hKey) == ERROR_SUCCESS)
    {
        WriteDword(hKey, L"Serial", cfg.Serial);
        WriteDword(hKey, L"BaudRate", cfg.BaudRate);
        WriteDword(hKey, L"WordLength", cfg.WordLength);
        WriteDword(hKey, L"StopBit", cfg.StopBit);
        WriteDword(hKey, L"Parity", cfg.Parity);
        WriteDword(hKey, L"FlowControl", cfg.FlowControl);
        WriteDword(hKey, L"KeywordHighlighting", cfg.KeywordHighlighting);
        WriteDword(hKey, L"EchoMode", cfg.EchoMode);
        ::RegCloseKey(hKey);
    }
}

} // namespace winserial::config
