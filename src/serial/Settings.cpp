// SPDX-License-Identifier: MIT
#include "serial/Settings.h"

#include <cctype>
#include <charconv>

namespace winserial::serial
{
namespace
{

std::string Lower(std::string_view text)
{
    std::string s(text);
    for (auto &c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

bool ParseFrame(std::string_view text, LineSettings &settings)
{
    const std::string s = Lower(text);
    if (s.size() < 3 || s[0] < '5' || s[0] > '8')
        return false;
    Parity parity;
    switch (s[1])
    {
    case 'n': parity = Parity::None; break;
    case 'o': parity = Parity::Odd; break;
    case 'e': parity = Parity::Even; break;
    case 'm': parity = Parity::Mark; break;
    case 's': parity = Parity::Space; break;
    default: return false;
    }
    const std::string stop = s.substr(2);
    StopBits stopBits;
    if (stop == "1")
        stopBits = StopBits::One;
    else if (stop == "1.5" || stop == "15")
        stopBits = StopBits::OnePointFive;
    else if (stop == "2")
        stopBits = StopBits::Two;
    else
        return false;

    settings.dataBits = s[0] - '0';
    settings.parity = parity;
    settings.stopBits = stopBits;
    return true;
}

std::string FormatFrame(const LineSettings &settings)
{
    static const char kParity[] = {'N', 'O', 'E', 'M', 'S'};
    std::string s = std::to_string(settings.dataBits);
    s += kParity[static_cast<int>(settings.parity)];
    switch (settings.stopBits)
    {
    case StopBits::One: s += "1"; break;
    case StopBits::OnePointFive: s += "1.5"; break;
    case StopBits::Two: s += "2"; break;
    }
    return s;
}

std::optional<FlowControl> ParseFlowControl(std::string_view text)
{
    const std::string s = Lower(text);
    if (s == "none")
        return FlowControl::None;
    if (s == "xonxoff" || s == "xon/xoff" || s == "software")
        return FlowControl::XonXoff;
    if (s == "rtscts" || s == "rts/cts" || s == "hardware")
        return FlowControl::RtsCts;
    return std::nullopt;
}

std::string ToString(FlowControl flow)
{
    switch (flow)
    {
    case FlowControl::XonXoff: return "xonxoff";
    case FlowControl::RtsCts: return "rtscts";
    default: return "none";
    }
}

std::optional<Parity> ParseParity(std::string_view text)
{
    const std::string s = Lower(text);
    if (s == "none")
        return Parity::None;
    if (s == "odd")
        return Parity::Odd;
    if (s == "even")
        return Parity::Even;
    if (s == "mark")
        return Parity::Mark;
    if (s == "space")
        return Parity::Space;
    return std::nullopt;
}

std::string ToString(Parity parity)
{
    switch (parity)
    {
    case Parity::Odd: return "odd";
    case Parity::Even: return "even";
    case Parity::Mark: return "mark";
    case Parity::Space: return "space";
    default: return "none";
    }
}

std::optional<StopBits> ParseStopBits(std::string_view text)
{
    if (text == "1")
        return StopBits::One;
    if (text == "1.5")
        return StopBits::OnePointFive;
    if (text == "2")
        return StopBits::Two;
    return std::nullopt;
}

std::string ToString(StopBits stopBits)
{
    switch (stopBits)
    {
    case StopBits::OnePointFive: return "1.5";
    case StopBits::Two: return "2";
    default: return "1";
    }
}

std::optional<EnterMode> ParseEnterMode(std::string_view text)
{
    const std::string s = Lower(text);
    if (s == "cr")
        return EnterMode::Cr;
    if (s == "lf")
        return EnterMode::Lf;
    if (s == "crlf")
        return EnterMode::CrLf;
    return std::nullopt;
}

std::string ToString(EnterMode mode)
{
    switch (mode)
    {
    case EnterMode::Lf: return "lf";
    case EnterMode::CrLf: return "crlf";
    default: return "cr";
    }
}

std::string EnterBytes(EnterMode mode)
{
    switch (mode)
    {
    case EnterMode::Lf: return "\n";
    case EnterMode::CrLf: return "\r\n";
    default: return "\r";
    }
}

std::optional<unsigned> ParseBaud(std::string_view text)
{
    unsigned value = 0;
    const char *first = text.data();
    const char *last = text.data() + text.size();
    auto [ptr, ec] = std::from_chars(first, last, value);
    if (text.empty() || ec != std::errc() || ptr != last || value == 0 || value > 12000000)
        return std::nullopt;
    return value;
}

std::optional<std::string> CheckSettings(const LineSettings &settings)
{
    if (settings.baud == 0 || settings.baud > 12000000)
        return "baud rate must be 1 to 12000000";
    if (settings.dataBits < 5 || settings.dataBits > 8)
        return "data bits must be 5, 6, 7 or 8";
    if (settings.stopBits == StopBits::OnePointFive && settings.dataBits != 5)
        return "1.5 stop bits only work with 5 data bits";
    if (settings.stopBits == StopBits::Two && settings.dataBits == 5)
        return "2 stop bits do not work with 5 data bits (use 1.5)";
    return std::nullopt;
}

double CharTimeMicroseconds(const LineSettings &settings)
{
    double bits = 1.0 + settings.dataBits + (settings.parity == Parity::None ? 0.0 : 1.0);
    bits += settings.stopBits == StopBits::One ? 1.0 : settings.stopBits == StopBits::OnePointFive ? 1.5 : 2.0;
    return settings.baud == 0 ? 0.0 : bits * 1e6 / settings.baud;
}

std::string Describe(const LineSettings &settings)
{
    std::string s = std::to_string(settings.baud) + " " + FormatFrame(settings);
    if (settings.flow == FlowControl::XonXoff)
        s += ", XON/XOFF";
    else if (settings.flow == FlowControl::RtsCts)
        s += ", RTS/CTS";
    return s;
}

std::string Describe(const ControlLines &lines, FlowControl flow)
{
    return std::string("DTR ") + (lines.dtr ? "on" : "off") + ", RTS " +
           (flow == FlowControl::RtsCts ? "flow control" : lines.rts ? "on" : "off");
}

} // namespace winserial::serial
