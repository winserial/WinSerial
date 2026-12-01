// SPDX-License-Identifier: MIT
// Keyword highlighting of 1.x: four regex passes over a whole line (replaced by the VT-aware
// highlighter in M2, see docs/PLAN.md section 2.1, B2).
#pragma once

#include <string>

namespace winserial::highlight
{

inline const std::string kAnsiReset = "\x1b[0m";
inline const std::string kAnsiRed = "\x1b[31m";
inline const std::string kAnsiGreen = "\x1b[32m";
inline const std::string kAnsiYellow = "\x1b[33m";
inline const std::string kAnsiCyan = "\x1b[36m";

// Colors errors red, successes green, IPv4/MAC addresses yellow and a few config words cyan
// (case-insensitive, whole words). Each match is followed by a color reset.
std::string ColorizeString(const std::string &input);

} // namespace winserial::highlight
