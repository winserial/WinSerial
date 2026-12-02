// SPDX-License-Identifier: MIT
// Console setup (from WinSSH, without the parts only SSH needs).
#pragma once

#include <string_view>

namespace winserial::console
{

// Saves the console input/output modes and code pages, restores them in the destructor.
// Create one before changing the console so every exit path restores the user's console.
class ConsoleModeGuard
{
public:
    ConsoleModeGuard();
    ~ConsoleModeGuard();
    ConsoleModeGuard(const ConsoleModeGuard &) = delete;
    ConsoleModeGuard &operator=(const ConsoleModeGuard &) = delete;

    // UTF-8 code pages + VT processing on output. Unlike WinSSH, a bare LF still returns to the
    // start of the line (no DISABLE_NEWLINE_AUTO_RETURN): many devices end lines with "\n" only.
    void EnableVtOutput();
    // Raw VT input for the session: no line editing, no echo, no Ctrl+C processing (Ctrl+C is
    // sent to the device); keys arrive as VT sequences.
    void EnableRawInput();
    // Back to the saved input mode (e.g. while a dialog is open).
    void RestoreInput();

private:
    void *in_ = nullptr;
    void *out_ = nullptr;
    unsigned long inMode_ = 0;
    unsigned long outMode_ = 0;
    unsigned int inCp_ = 0;
    unsigned int outCp_ = 0;
    bool haveIn_ = false;
    bool haveOut_ = false;
};

// True when stdin is an interactive console (not a pipe or file).
bool StdinIsConsole();

struct Size
{
    int cols = 80;
    int rows = 24;
};
// The visible window size (the picker is drawn to fit it).
Size GetSize();

void SetTitle(std::string_view utf8);

// Writes UTF-8 text to stdout / stderr (console or redirected).
void Print(std::string_view utf8);
void PrintError(std::string_view utf8);

} // namespace winserial::console
