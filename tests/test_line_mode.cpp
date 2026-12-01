// SPDX-License-Identifier: MIT
#include "serial/LineMode.h"

#include <catch2/catch_test_macros.hpp>

using winserial::serial::EnterMode;
using winserial::serial::LineMode;

TEST_CASE("line mode: a line is shown while typed and sent on Enter", "[linemode]")
{
    LineMode m;
    auto out = m.Feed("show");
    CHECK(out.toScreen == "show");
    CHECK(out.toDevice.empty());
    out = m.Feed(" ip\r");
    CHECK(out.toScreen == " ip\r\n");
    CHECK(out.toDevice == "show ip\r");
    CHECK(m.Line().empty());
}

TEST_CASE("line mode: Enter bytes follow the setting", "[linemode]")
{
    LineMode lf(EnterMode::Lf);
    CHECK(lf.Feed("a\r").toDevice == "a\n");
    LineMode crlf(EnterMode::CrLf);
    CHECK(crlf.Feed("a\r").toDevice == "a\r\n");
}

TEST_CASE("line mode: backspace removes a whole UTF-8 character", "[linemode]")
{
    LineMode m;
    m.Feed("ch\xC3\xA0o"); // "chào"
    auto out = m.Feed("\x7f\x7f");
    CHECK(out.toScreen == "\b \b\b \b");
    CHECK(m.Line() == "ch");
    out = m.Feed("\x7f\x7f\x7f"); // one more than there is
    CHECK(out.toScreen == "\b \b\b \b");
    CHECK(m.Line().empty());
}

TEST_CASE("line mode: arrow and function keys are ignored", "[linemode]")
{
    LineMode m;
    auto out = m.Feed("a\x1b[Ab\x1bOPc\x1b[1;5Dd\x1b");
    CHECK(out.toScreen == "abcd");
    out = m.Feed("[Be\r");
    CHECK(out.toDevice == "abcde\r");
}

TEST_CASE("line mode: pasted CR LF counts as one Enter", "[linemode]")
{
    LineMode m;
    auto out = m.Feed("one\r\ntwo\r\n");
    CHECK(out.toDevice == "one\rtwo\r");
    out = m.Feed("three\n");
    CHECK(out.toDevice == "three\r");
}

TEST_CASE("line mode: control keys go to the device at once", "[linemode]")
{
    LineMode m;
    auto out = m.Feed("tail -f log\x03");
    CHECK(out.toDevice == "\x03");
    CHECK(m.Line() == "tail -f log");
    out = m.Feed("\t");
    CHECK(out.toScreen == "\t");
}

TEST_CASE("line mode: Clear drops the typed line", "[linemode]")
{
    LineMode m;
    m.Feed("abc");
    m.Clear();
    CHECK(m.Feed("\r").toDevice == "\r");
}
