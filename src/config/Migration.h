// SPDX-License-Identifier: MIT
// WinSerial 1.x kept the last settings in HKCU\SOFTWARE\WinSerial. 2.x keeps recent connections in
// history.json; on first start the 1.x settings become the first recent entry (docs/PLAN.md 5.4).
#pragma once

#include "config/Profiles.h"

#include <cstdint>
#include <filesystem>
#include <optional>

namespace winserial::config
{

constexpr const wchar_t *kLegacyRegistryKey = L"SOFTWARE\\WinSerial";

// The DWORD values WinSerial 1.x wrote (names as in the Registry).
struct LegacySettings
{
    std::uint32_t Serial = 0; // COM port number, 0 = none
    std::uint32_t BaudRate = 9600;
    std::uint32_t WordLength = 8;
    std::uint32_t StopBit = 0;     // 0 = 1, 1 = 1.5, 2 = 2
    std::uint32_t Parity = 0;      // 0 = none, 1 = odd, 2 = even
    std::uint32_t FlowControl = 0; // 0 = none, 1 = XON/XOFF, 2 = RTS/CTS
    std::uint32_t EchoMode = 0;    // 1 = local echo
};

// Reads HKCU\<key>; nullopt when the key does not exist. Missing values keep the defaults above.
std::optional<LegacySettings> ReadLegacySettings(const wchar_t *key = kLegacyRegistryKey);

// The 1.x values as line settings (invalid values fall back to 8N1 defaults).
serial::LineSettings ToLineSettings(const LegacySettings &legacy);

// A recent entry from the Registry values, or nullopt when the key does not exist or names no port.
std::optional<RecentEntry> RecentFromRegistry(const wchar_t *key = kLegacyRegistryKey);

// When `historyPath` does not exist yet, writes it with the Registry entry (if any). The Registry
// key is left as it is. Returns true when an entry was imported.
bool ImportRegistryHistory(const std::filesystem::path &historyPath, const wchar_t *key = kLegacyRegistryKey);

} // namespace winserial::config
