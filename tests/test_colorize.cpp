// SPDX-License-Identifier: MIT
// 1.x keyword highlighting, kept unchanged until the M2 highlighter replaces it.
#include "highlight/Colorize.h"

#include <catch2/catch_test_macros.hpp>

using winserial::highlight::ColorizeString;

namespace
{
std::string Red(const std::string &s) { return "\x1b[31m" + s + "\x1b[0m"; }
std::string Green(const std::string &s) { return "\x1b[32m" + s + "\x1b[0m"; }
std::string Yellow(const std::string &s) { return "\x1b[33m" + s + "\x1b[0m"; }
std::string Cyan(const std::string &s) { return "\x1b[36m" + s + "\x1b[0m"; }
} // namespace

TEST_CASE("colorize: error words are red, success words green")
{
    CHECK(ColorizeString("link down\r\n") == "link " + Red("down") + "\r\n");
    CHECK(ColorizeString("status OK") == "status " + Green("OK"));
    CHECK(ColorizeString("Error: access denied") == Red("Error") + ": access " + Red("denied"));
}

TEST_CASE("colorize: whole words only")
{
    CHECK(ColorizeString("nothing unknowns uptime") == "nothing unknowns uptime");
}

TEST_CASE("colorize: addresses are yellow, config words cyan")
{
    CHECK(ColorizeString("ip 192.168.1.10 up") == "ip " + Yellow("192.168.1.10") + " " + Green("up"));
    CHECK(ColorizeString("mac AA:bb:cc:dd:ee:01") == "mac " + Yellow("AA:bb:cc:dd:ee:01"));
    CHECK(ColorizeString("show interface") == Cyan("show") + " " + Cyan("interface"));
}

TEST_CASE("colorize: plain text is unchanged")
{
    CHECK(ColorizeString("") == "");
    CHECK(ColorizeString("hello world\n") == "hello world\n");
}

TEST_CASE("line colorizer: whole lines are colored, the rest waits for Flush")
{
    winserial::highlight::LineColorizer c;
    CHECK(c.Process("link do") == "");
    CHECK(c.HasPending());
    CHECK(c.Process("wn\r\nnext") == "link " + Red("down") + "\r\n");
    CHECK(c.Flush() == "next");
    CHECK_FALSE(c.HasPending());
}

TEST_CASE("line colorizer: off passes bytes through at once")
{
    winserial::highlight::LineColorizer c;
    c.SetEnabled(false);
    CHECK(c.Process("link do") == "link do");
    CHECK(c.Process("wn\n") == "wn\n");
    CHECK_FALSE(c.HasPending());
}

TEST_CASE("line colorizer: a long line is cut at the limit")
{
    winserial::highlight::LineColorizer c;
    const std::string chunk(winserial::highlight::LineColorizer::kMaxLine + 1, 'a');
    CHECK(c.Process(chunk) == chunk);
}
