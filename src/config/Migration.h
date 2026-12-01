// SPDX-License-Identifier: MIT
// WinSerial 1.x kept the last settings in HKCU\SOFTWARE\WinSerial. 2.x keeps recent connections in
// history.json; on first start the 1.x settings become the first recent entry (docs/PLAN.md 5.4).
#pragma once

#include "config/Profiles.h"
#include "config/RegistrySettings.h"

#include <filesystem>
#include <optional>

namespace winserial::config
{

// The dialog's Registry values as line settings (invalid values fall back to 8N1 defaults).
serial::LineSettings ToLineSettings(const SerialConfig &cfg);

// A recent entry from the Registry values, or nullopt when the key does not exist or names no port.
std::optional<RecentEntry> RecentFromRegistry(const wchar_t *key = kRegistryKey);

// When `historyPath` does not exist yet, writes it with the Registry entry (if any). The Registry
// key is left as it is. Returns true when an entry was imported.
bool ImportRegistryHistory(const std::filesystem::path &historyPath, const wchar_t *key = kRegistryKey);

} // namespace winserial::config
