// SPDX-License-Identifier: MIT
#include "app/EscapeKeys.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <utility>

using winserial::app::Command;
using winserial::app::EscapeKeys;

TEST_CASE("EscapeKeys passes normal keys through", "[escape]")
{
    EscapeKeys e;
    auto r = e.Feed("ls -la\r\x03\x1b[A");
    CHECK(r.toDevice == "ls -la\r\x03\x1b[A");
    CHECK(r.commands.empty());
}

TEST_CASE("EscapeKeys runs commands after Ctrl+]", "[escape]")
{
    EscapeKeys e;
    auto r = e.Feed("a\x1d" "fb\x1dh\x1dX\x1d" "i");
    CHECK(r.toDevice == "ab");
    REQUIRE(r.commands.size() == 4);
    CHECK(r.commands[0] == Command::ToggleHighlight);
    CHECK(r.commands[1] == Command::Help);
    CHECK(r.commands[2] == Command::Exit); // upper case works
    CHECK(r.commands[3] == Command::Info);
}

TEST_CASE("EscapeKeys accepts Ctrl+letter after the escape key", "[escape]")
{
    EscapeKeys e;
    auto r = e.Feed("\x1d\x06\x1d\x18"); // Ctrl+F, Ctrl+X
    REQUIRE(r.commands.size() == 2);
    CHECK(r.commands[0] == Command::ToggleHighlight);
    CHECK(r.commands[1] == Command::Exit);
}

TEST_CASE("EscapeKeys: every command key works with and without Ctrl", "[escape]")
{
    const std::pair<char, Command> keys[] = {
        {'h', Command::Help}, {'f', Command::ToggleHighlight}, {'e', Command::ToggleEcho},
        {'i', Command::Info}, {'x', Command::Exit},
    };
    for (const auto &[letter, command] : keys)
    {
        const char ctrl = static_cast<char>(letter - 'a' + 1); // Ctrl+I is 0x09 (Tab), Ctrl+H 0x08
        const char upper = static_cast<char>(letter - 'a' + 'A');
        for (char c : {letter, ctrl, upper})
        {
            EscapeKeys e;
            auto r = e.Feed(std::string{'\x1d', c});
            INFO("key 0x" << std::hex << int(static_cast<unsigned char>(c)));
            REQUIRE(r.commands.size() == 1);
            CHECK(r.commands[0] == command);
            CHECK(r.toDevice.empty());
        }
    }

    // Plain Backspace (0x7f in VT input mode) is not a command; the escape key twice still sends it.
    EscapeKeys e;
    CHECK(e.Feed("\x1d\x7f").commands[0] == Command::Unknown);
    CHECK(e.Feed("\x1d\x1d").toDevice == "\x1d");
}

TEST_CASE("EscapeKeys sends the escape key when pressed twice", "[escape]")
{
    EscapeKeys e;
    auto r = e.Feed("\x1d\x1d");
    CHECK(r.toDevice == "\x1d");
    CHECK(r.commands.empty());
}

TEST_CASE("EscapeKeys keeps the armed state across reads", "[escape]")
{
    EscapeKeys e;
    auto r1 = e.Feed("x\x1d");
    CHECK(r1.toDevice == "x");
    CHECK(e.Armed());
    auto r2 = e.Feed("q");
    CHECK(r2.toDevice.empty());
    REQUIRE(r2.commands.size() == 1);
    CHECK(r2.commands[0] == Command::Unknown);
    CHECK_FALSE(e.Armed());
}

TEST_CASE("EscapeKeys: Ctrl+A is a normal key now", "[escape]")
{
    EscapeKeys e;
    auto r = e.Feed("\x01x");
    CHECK(r.toDevice == "\x01x");
    CHECK(r.commands.empty());
}

TEST_CASE("EscapeKeys: help lists every command", "[escape]")
{
    const auto help = EscapeKeys::HelpText();
    for (const char *key : {"  h, ?", "  f ", "  e ", "  i ", "  x "})
        CHECK(help.find(key) != std::string::npos);
}
