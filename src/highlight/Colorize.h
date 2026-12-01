// SPDX-License-Identifier: MIT
// Keyword highlighting of 1.x: four regex passes over a whole line (replaced by the VT-aware
// highlighter in M2, see docs/PLAN.md section 2.1, B2).
#pragma once

#include <string>
#include <string_view>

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

// The 1.x way of applying ColorizeString to a stream: output is held until a line end (CR or LF)
// or 4096 bytes, so whole lines are colored; the caller calls Flush() when no data came for a
// while (50 ms). Turned off, bytes pass through at once.
class LineColorizer
{
public:
    static constexpr size_t kMaxLine = 4096;

    std::string Process(std::string_view bytes);
    std::string Flush();
    bool HasPending() const { return !line_.empty(); }

    void SetEnabled(bool on) { enabled_ = on; }
    bool Enabled() const { return enabled_; }

private:
    std::string Emit();

    std::string line_;
    bool enabled_ = true;
};

} // namespace winserial::highlight
