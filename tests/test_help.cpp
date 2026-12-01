// SPDX-License-Identifier: MIT
#include "Version.h"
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
