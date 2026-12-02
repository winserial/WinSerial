// SPDX-License-Identifier: MIT
#include "app/EscapeKeys.h"
#include "app/OpenPlan.h"
#include "app/Reconnect.h"
#include "cli/CommandLine.h"
#include "config/Profiles.h"

#include <catch2/catch_test_macros.hpp>

using namespace winserial;

namespace
{
serial::PortInfo Port(const char *name, const char *usbId, const char *serialNumber)
{
    serial::PortInfo p;
    p.name = name;
    p.usbId = usbId;
    p.serial = serialNumber;
    return p;
}
} // namespace

TEST_CASE("FindMovedPort finds the same USB device under another COM number", "[reconnect]")
{
    const std::vector<serial::PortInfo> before = {Port("COM3", "0403:6015", "FT12AB34"), Port("COM6", "067B:2303", "")};
    const auto id = app::IdentityOf(before, "com3");
    CHECK(id.Known());
    CHECK(id.usbId == "0403:6015");

    // Back as COM7, next to another adapter of the same model.
    const std::vector<serial::PortInfo> after = {Port("COM5", "0403:6015", "FT99ZZ00"),
                                                 Port("COM7", "0403:6015", "FT12AB34")};
    CHECK(app::FindMovedPort(after, id, "COM3") == "COM7");
    // Still (or again) under its own name: nothing moved.
    CHECK_FALSE(app::FindMovedPort(before, id, "COM3"));
    // Not plugged in.
    CHECK_FALSE(app::FindMovedPort({Port("COM5", "0403:6015", "FT99ZZ00")}, id, "COM3"));
}

TEST_CASE("FindMovedPort needs a serial number", "[reconnect]")
{
    // Two adapters of one model without serial numbers cannot be told apart.
    const auto id = app::IdentityOf({Port("COM6", "067B:2303", "")}, "COM6");
    CHECK_FALSE(id.Known());
    CHECK_FALSE(app::FindMovedPort({Port("COM8", "067B:2303", "")}, id, "COM6"));
    CHECK_FALSE(app::IdentityOf({}, "COM6").Known()); // not a listed port (e.g. Bluetooth gone)
}

TEST_CASE("WaitingText and TerminalResetSequence", "[reconnect]")
{
    CHECK(app::WaitingText("COM3", 12, "COM3 does not exist") ==
          "[winserial] waiting for COM3 (12 s) - Enter: try now, Esc: stop - COM3 does not exist");
    CHECK(app::WaitingText("COM3", 0, "") == "[winserial] waiting for COM3 (0 s) - Enter: try now, Esc: stop");

    CHECK(app::AfterText(68) == " after 68 s");
    CHECK(app::AfterText(0).empty());

    CHECK(app::FitWidth("abcdef", 6) == "abcdef");
    CHECK(app::FitWidth("abcdefgh", 6) == "abc...");
    CHECK(app::FitWidth("\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9", 4) == "\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9"); // 8 bytes, 4 columns
    CHECK(app::FitWidth("\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9", 4) == "\xC3\xA9...");
    CHECK(app::FitWidth("\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9", 2) == "..");
    CHECK(app::FitWidth("x", 0).empty());

    const auto normal = app::TerminalResetSequence(false);
    CHECK(normal.find("\x1b[0m") != std::string::npos);
    CHECK(normal.find("\x1b[?25h") != std::string::npos);
    CHECK(normal.find("\x1b[?1049l") == std::string::npos);
    CHECK(app::TerminalResetSequence(true).rfind("\x1b[?1049l", 0) == 0);
}

TEST_CASE("Ctrl+] r reopens the port", "[reconnect][escape]")
{
    app::EscapeKeys e;
    auto r = e.Feed("\x1dr\x1d\x12");
    REQUIRE(r.commands.size() == 2);
    CHECK(r.commands[0] == app::Command::Reconnect);
    CHECK(r.commands[1] == app::Command::Reconnect); // Ctrl+R too
    CHECK(app::EscapeKeys::HelpText().find("r  reopen the port") != std::string::npos);
}

TEST_CASE("Auto-reconnect: on by default, --no-reconnect, profile field", "[reconnect]")
{
    auto parse = [](std::vector<std::string> args) {
        const auto r = cli::ParseCommandLine(args);
        REQUIRE(r.ok);
        return r.options;
    };
    CHECK(app::MakePlan(parse({"COM5"}), nullptr).reconnect);
    CHECK_FALSE(app::MakePlan(parse({"COM5", "--no-reconnect"}), nullptr).reconnect);

    config::Profile off;
    off.id = "lab";
    off.port = "COM5";
    off.autoReconnect = false;
    CHECK_FALSE(app::MakePlan(parse({"lab"}), &off).reconnect);
    CHECK(app::MakePlan(parse({"lab", "--reconnect"}), &off).reconnect);

    // --save keeps the field unless it is given.
    CHECK_FALSE(app::ProfileFromOptions(parse({"--save", "lab", "COM6"}), &off).autoReconnect);
    CHECK(app::ProfileFromOptions(parse({"--save", "lab", "COM6", "--reconnect"}), &off).autoReconnect);
    CHECK_FALSE(app::ProfileFromOptions(parse({"--save", "new", "COM6", "--no-reconnect"}), nullptr).autoReconnect);

    // Saved only when off (on is the default); a wrong type is an error.
    const std::string text = config::SerializeProfiles({off});
    CHECK(text.find("\"autoReconnect\": false") != std::string::npos);
    const auto back = config::ParseProfiles(text);
    REQUIRE(back.profiles.size() == 1);
    CHECK_FALSE(back.profiles[0].autoReconnect);
    off.autoReconnect = true;
    CHECK(config::SerializeProfiles({off}).find("autoReconnect") == std::string::npos);
    const auto bad = config::ParseProfiles(R"({"profiles": [{"id": "x", "port": "COM1", "autoReconnect": "yes"}]})");
    CHECK(bad.profiles.empty());
    REQUIRE(bad.errors.size() == 1);
    CHECK(bad.errors[0].find("autoReconnect") != std::string::npos);
}

TEST_CASE("FindMovedPort keeps the channel of a dual-UART FTDI chip", "[reconnect]")
{
    // An FT2232 has one serial number for both UARTs; the channel letter tells them apart.
    auto a = Port("COM9", "0403:6010", "FT55AA11");
    a.usbInterface = "A";
    auto b = Port("COM10", "0403:6010", "FT55AA11");
    b.usbInterface = "B";
    const auto id = app::IdentityOf({Port("COM4", "0403:6010", "FT55AA11"), a, b}, "COM10");
    CHECK(id.usbInterface == "B");
    CHECK(app::FindMovedPort({a, b}, id, "COM8") == "COM10");
    CHECK_FALSE(app::FindMovedPort({a}, id, "COM8")); // only channel A is back: not this session's
}
