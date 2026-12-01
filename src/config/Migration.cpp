// SPDX-License-Identifier: MIT
#include "config/Migration.h"

#include "config/JsonFile.h"

#include <windows.h>

#include <system_error>

namespace winserial::config
{

serial::LineSettings ToLineSettings(const SerialConfig &cfg)
{
    serial::LineSettings s;
    s.baud = cfg.BaudRate;
    s.dataBits = static_cast<int>(cfg.WordLength);
    s.stopBits = cfg.StopBit == 1   ? serial::StopBits::OnePointFive
                 : cfg.StopBit == 2 ? serial::StopBits::Two
                                    : serial::StopBits::One;
    s.parity = cfg.Parity == 1 ? serial::Parity::Odd : cfg.Parity == 2 ? serial::Parity::Even : serial::Parity::None;
    s.flow = cfg.FlowControl == 1   ? serial::FlowControl::XonXoff
             : cfg.FlowControl == 2 ? serial::FlowControl::RtsCts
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
    HKEY h;
    if (::RegOpenKeyExW(HKEY_CURRENT_USER, key, 0, KEY_READ, &h) != ERROR_SUCCESS)
        return std::nullopt;
    ::RegCloseKey(h);

    const SerialConfig cfg = ReadSerialConfig(key);
    if (cfg.Serial < 1 || cfg.Serial > 255)
        return std::nullopt;
    RecentEntry e;
    e.port = "COM" + std::to_string(cfg.Serial);
    e.settings = ToLineSettings(cfg);
    e.localEcho = cfg.EchoMode == 1;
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
