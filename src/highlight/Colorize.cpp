// SPDX-License-Identifier: MIT
#include "highlight/Colorize.h"

#include <regex>

namespace winserial::highlight
{

std::string ColorizeString(const std::string &input)
{
    // Compiled once (1.x compiled them for every line; same patterns, same order).
    static const std::regex red(
        "\\b(error|failed|no|down|disabled|unknown|fault|shutdown|disconnected|denied|refused|problem|failure)\\b",
        std::regex_constants::icase);
    static const std::regex green("\\b(enabled|connected|up|yes|ok|success)\\b", std::regex_constants::icase);
    static const std::regex yellow(
        "(\\b(?:\\d{1,3}\\.){3}\\d{1,3}\\b|\\b(?:[0-9a-fA-F]{2}[:-]){5}[0-9a-fA-F]{2}\\b|\\blocalhost\\b|\\bvlan\\b)",
        std::regex_constants::icase);
    static const std::regex cyan("\\b(ip address|show|interface|route|spanning-tree)\\b", std::regex_constants::icase);

    std::string output = std::regex_replace(input, red, kAnsiRed + "$1" + kAnsiReset);
    output = std::regex_replace(output, green, kAnsiGreen + "$1" + kAnsiReset);
    output = std::regex_replace(output, yellow, kAnsiYellow + "$1" + kAnsiReset);
    output = std::regex_replace(output, cyan, kAnsiCyan + "$1" + kAnsiReset);
    return output;
}

} // namespace winserial::highlight
