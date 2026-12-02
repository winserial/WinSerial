// SPDX-License-Identifier: MIT
// Local echo (line mode) for devices that do not echo: the line is edited and shown locally,
// and sent with the Enter bytes when Enter is pressed (docs/PLAN.md, B12).
#pragma once

#include "serial/Settings.h"

#include <string>
#include <string_view>

namespace winserial::serial
{

class LineMode
{
public:
    explicit LineMode(EnterMode enter = EnterMode::Cr) : enter_(enter) {}

    struct Output
    {
        std::string toDevice; // complete lines (with the Enter bytes) and control keys
        std::string toScreen; // local echo
    };

    // Feeds typed keys (UTF-8, VT sequences for special keys):
    // - text is added to the line and shown
    // - Backspace removes the last character (not just its last byte)
    // - Enter sends the line plus the Enter bytes; a CR LF pair (pasted text) counts once
    // - arrow keys and other VT sequences are ignored (there is no cursor in the line)
    // - other control keys (Ctrl+C, Ctrl+D, ...) are sent at once, the line is kept
    Output Feed(std::string_view keys);

    void Clear();
    void SetEnter(EnterMode enter) { enter_ = enter; }
    const std::string &Line() const { return line_; }

private:
    enum class State
    {
        Ground,
        Esc, // after ESC
        Csi, // ESC [ ... until a final byte
        Ss3, // ESC O x
    };

    void Submit(Output &out);

    EnterMode enter_;
    std::string line_;
    State state_ = State::Ground;
    bool lastCr_ = false;
};

} // namespace winserial::serial
