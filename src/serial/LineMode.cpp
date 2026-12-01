// SPDX-License-Identifier: MIT
#include "serial/LineMode.h"

namespace winserial::serial
{

void LineMode::Clear()
{
    line_.clear();
    state_ = State::Ground;
    lastCr_ = false;
}

void LineMode::Submit(Output &out)
{
    out.toDevice += line_;
    out.toDevice += EnterBytes(enter_);
    out.toScreen += "\r\n";
    line_.clear();
}

LineMode::Output LineMode::Feed(std::string_view keys)
{
    Output out;
    for (char ch : keys)
    {
        const auto c = static_cast<unsigned char>(ch);
        switch (state_)
        {
        case State::Esc:
            state_ = c == '[' ? State::Csi : c == 'O' ? State::Ss3 : State::Ground;
            continue;
        case State::Csi:
            if (c >= 0x40 && c <= 0x7e)
                state_ = State::Ground;
            continue;
        case State::Ss3:
            state_ = State::Ground;
            continue;
        case State::Ground:
            break;
        }

        const bool wasCr = lastCr_;
        lastCr_ = false;
        if (c == 0x1b)
        {
            state_ = State::Esc;
        }
        else if (c == '\r')
        {
            Submit(out);
            lastCr_ = true;
        }
        else if (c == '\n')
        {
            if (!wasCr)
                Submit(out);
        }
        else if (c == 0x7f || c == 0x08)
        {
            if (line_.empty())
                continue;
            // Remove UTF-8 continuation bytes, then the lead byte.
            while (!line_.empty() && (static_cast<unsigned char>(line_.back()) & 0xC0) == 0x80)
                line_.pop_back();
            if (!line_.empty())
                line_.pop_back();
            out.toScreen += "\b \b";
        }
        else if (c < 0x20 && c != '\t')
        {
            out.toDevice += ch; // Ctrl+C and friends go to the device at once
        }
        else
        {
            line_ += ch;
            out.toScreen += ch;
        }
    }
    return out;
}

} // namespace winserial::serial
