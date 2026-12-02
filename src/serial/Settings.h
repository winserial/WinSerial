// SPDX-License-Identifier: MIT
// Line settings of a serial port (baud rate and frame), with parsing, formatting and checks.
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace winserial::serial
{

enum class Parity
{
    None,
    Odd,
    Even,
    Mark,
    Space,
};

enum class StopBits
{
    One,
    OnePointFive,
    Two,
};

enum class FlowControl
{
    None,
    XonXoff, // software
    RtsCts,  // hardware
};

struct LineSettings
{
    unsigned baud = 115200;
    int dataBits = 8;
    Parity parity = Parity::None;
    StopBits stopBits = StopBits::One;
    FlowControl flow = FlowControl::None;

    bool operator==(const LineSettings &o) const
    {
        return baud == o.baud && dataBits == o.dataBits && parity == o.parity && stopBits == o.stopBits &&
               flow == o.flow;
    }
};

// The modem control lines WinSerial drives: their state when the port opens (some boards reset
// or stay in reset while DTR or RTS is asserted); Ctrl+] d / Ctrl+] s toggle them. With RTS/CTS
// flow control the driver drives RTS itself and `rts` is not used.
struct ControlLines
{
    bool dtr = true;
    bool rts = true;

    bool operator==(const ControlLines &o) const { return dtr == o.dtr && rts == o.rts; }
};

// "DTR on, RTS off"; "DTR on, RTS flow control" with RTS/CTS.
std::string Describe(const ControlLines &lines, FlowControl flow);

// Pause after each character typed or pasted (devices with a small receive buffer), 0-1000 ms.
constexpr unsigned kMaxPasteDelayMs = 1000;

// What the Enter key sends.
enum class EnterMode
{
    Cr,
    Lf,
    CrLf,
};

// "8N1", "7E2", "5N1.5" (also "5N15"); case-insensitive. Parity letters: N O E M S.
// Sets dataBits, parity and stopBits; other fields are left unchanged.
bool ParseFrame(std::string_view text, LineSettings &settings);
std::string FormatFrame(const LineSettings &settings); // "8N1", "5N1.5"

std::optional<FlowControl> ParseFlowControl(std::string_view text); // none, xonxoff, rtscts
std::string ToString(FlowControl flow);

std::optional<Parity> ParseParity(std::string_view text); // none, odd, even, mark, space
std::string ToString(Parity parity);
std::optional<StopBits> ParseStopBits(std::string_view text); // 1, 1.5, 2
std::string ToString(StopBits stopBits);

std::optional<EnterMode> ParseEnterMode(std::string_view text); // cr, lf, crlf
std::string ToString(EnterMode mode);                          // "cr", "lf", "crlf"
std::string EnterBytes(EnterMode mode);                         // "\r", "\n", "\r\n"

// "115200" -> 115200; nullopt for 0, non-numbers and values over 12,000,000.
std::optional<unsigned> ParseBaud(std::string_view text);

// The settings Windows accepts: 5-8 data bits; 1.5 stop bits only with 5 data bits; 2 stop bits
// not with 5 data bits. Returns the problem, or nullopt when they are fine.
std::optional<std::string> CheckSettings(const LineSettings &settings);

// "115200 8N1" (+ ", XON/XOFF" or ", RTS/CTS")
std::string Describe(const LineSettings &settings);

// Microseconds one character takes on the line: start bit, data bits, parity bit, stop bits.
// 115200 8N1 -> about 87; 9600 8N1 -> about 1042.
double CharTimeMicroseconds(const LineSettings &settings);

} // namespace winserial::serial
