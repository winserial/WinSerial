// SPDX-License-Identifier: MIT
#include "config/Migration.h"

#include "config/JsonFile.h"

#include <windows.h>

#include <system_error>

namespace winserial::config
{
namespace
{

void ReadValue(HKEY key, const wchar_t *name, std::uint32_t &value)
{
    DWORD data = 0;
    DWORD size = sizeof(data);
    DWORD type = 0;
    if (::RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE *>(&data), &size) == ERROR_SUCCESS &&
        type == REG_DWORD)
        value = data;
}

} // namespace

std::optional<LegacySettings> ReadLegacySettings(const wchar_t *key)
{
    HKEY h;
    if (::RegOpenKeyExW(HKEY_CURRENT_USER, key, 0, KEY_READ, &h) != ERROR_SUCCESS)
        return std::nullopt;
    LegacySettings s;
    ReadValue(h, L"Serial", s.Serial);
    ReadValue(h, L"BaudRate", s.BaudRate);
    ReadValue(h, L"WordLength", s.WordLength);
    ReadValue(h, L"StopBit", s.StopBit);
    ReadValue(h, L"Parity", s.Parity);
    ReadValue(h, L"FlowControl", s.FlowControl);
    ReadValue(h, L"EchoMode", s.EchoMode);
    ::RegCloseKey(h);
    return s;
}

serial::LineSettings ToLineSettings(const LegacySettings &legacy)
{
    serial::LineSettings s;
    s.baud = legacy.BaudRate;
    s.dataBits = static_cast<int>(legacy.WordLength);
    s.stopBits = legacy.StopBit == 1   ? serial::StopBits::OnePointFive
                 : legacy.StopBit == 2 ? serial::StopBits::Two
                                       : serial::StopBits::One;
    s.parity = legacy.Parity == 1   ? serial::Parity::Odd
               : legacy.Parity == 2 ? serial::Parity::Even
                                    : serial::Parity::None;
    s.flow = legacy.FlowControl == 1   ? serial::FlowControl::XonXoff
             : legacy.FlowControl == 2 ? serial::FlowControl::RtsCts
                                       : serial::FlowControl::None;
    if (serial::CheckSettings(s))
    {
        // 1.x allowed 4, 9 and 10 data bits; keep the baud rate and flow control, use 8N1.
        serial::LineSettings fixed;
        fixed.baud = s.baud > 0 && s.baud <= 12000000 ? s.baud : fixed.baud;
        fixed.flow = s.flow;
        return fixed;
    }
    return s;
}

std::optional<RecentEntry> RecentFromRegistry(const wchar_t *key)
{
    const auto legacy = ReadLegacySettings(key);
    if (!legacy || legacy->Serial < 1 || legacy->Serial > 255)
        return std::nullopt;
    RecentEntry e;
    e.port = "COM" + std::to_string(legacy->Serial);
    e.settings = ToLineSettings(*legacy);
    e.localEcho = legacy->EchoMode == 1;
    return e;
}

bool ImportRegistryHistory(const std::filesystem::path &historyPath, const wchar_t *key)
{
    std::error_code ec;
    if (std::filesystem::exists(historyPath, ec))
        return false;
    auto entry = RecentFromRegistry(key);
    if (!entry)
        return false;
    SettingsLock lock;
    if (std::filesystem::exists(historyPath, ec)) // another tab was faster
        return false;
    std::string error;
    return SaveHistory(historyPath, {*entry}, &error);
}

} // namespace winserial::config
