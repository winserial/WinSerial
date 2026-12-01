// SPDX-License-Identifier: MIT
#include "Version.h"
#include "app/Bridge.h"
#include "app/Help.h"

#include <catch2/catch_test_macros.hpp>

#include <regex>

TEST_CASE("version: semver from the tag, or 0.0.0-dev")
{
    CHECK(std::regex_match(APP_VERSION_STR, std::regex(R"(\d+\.\d+\.\d+(-[0-9A-Za-z.-]+)?)")));
}

TEST_CASE("banner: version, port, settings and the help key")
{
    const auto banner = winserial::app::BannerText("COM6", "115200 8N1");
    CHECK(banner.find(std::string("WinSerial ") + APP_VERSION_STR + " - COM6 115200 8N1") != std::string::npos);
    CHECK(banner.find("Ctrl+] then h") != std::string::npos);
}

TEST_CASE("flush delay follows the baud rate", "[bridge]")
{
    using winserial::app::FlushDelay;
    using std::chrono::milliseconds;
    winserial::serial::LineSettings s;
    CHECK(FlushDelay(s) == milliseconds(20)); // 115200: floor for USB adapters
    s.baud = 9600;
    CHECK(FlushDelay(s) == milliseconds(20)); // 16.7 ms
    s.baud = 1200;
    CHECK(FlushDelay(s) == milliseconds(134));
    s.baud = 50;
    CHECK(FlushDelay(s) == milliseconds(200));
    CHECK(FlushDelay(std::nullopt) == milliseconds(10)); // test pipe
}
