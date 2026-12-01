// SPDX-License-Identifier: MIT
// Background thread that reads console input records in raw VT mode (from WinSSH; a serial line
// has no window size, so resize events are not reported).
#pragma once

#include <functional>
#include <string>
#include <thread>

namespace winserial::console
{

class InputReader
{
public:
    using KeysHandler = std::function<void(std::string utf8)>;

    InputReader() = default;
    ~InputReader();
    InputReader(const InputReader &) = delete;
    InputReader &operator=(const InputReader &) = delete;

    // The handler is called on the reader thread; post to your own thread from there.
    void Start(KeysHandler onKeys);
    void Stop();

private:
    void Run();

    KeysHandler onKeys_;
    std::thread thread_;
    void *stopEvent_ = nullptr;
};

// Converts console key-down characters to UTF-8, joining surrogate pairs across calls.
class Utf16Joiner
{
public:
    // Appends the UTF-8 form of `ch` to `out` (nothing while waiting for a low surrogate).
    void Push(wchar_t ch, std::string &out);

private:
    wchar_t high_ = 0;
};

} // namespace winserial::console
