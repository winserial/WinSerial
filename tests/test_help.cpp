// SPDX-License-Identifier: MIT
#include "Version.h"
#include "app/Help.h"

#include <catch2/catch_test_macros.hpp>

#include <regex>

TEST_CASE("version: semver from the tag, or 0.0.0-dev")
{
    CHECK(std::regex_match(APP_VERSION_STR, std::regex(R"(\d+\.\d+\.\d+(-[0-9A-Za-z.-]+)?)")));
}

TEST_CASE("help: shows the current settings")
{
    winserial::config::SerialConfig cfg;
    cfg.KeywordHighlighting = 1;
    cfg.EchoMode = 0;
    auto text = winserial::app::HelpText(cfg);
    CHECK(text.find("Keyword Highlighting: On") != std::string::npos);
    CHECK(text.find("Echo mode: Off") != std::string::npos);
    CHECK(text.find("Ctrl+A, Ctrl+X") != std::string::npos);

    cfg.KeywordHighlighting = 0;
    cfg.EchoMode = 1;
    text = winserial::app::HelpText(cfg);
    CHECK(text.find("Keyword Highlighting: Off") != std::string::npos);
    CHECK(text.find("Echo mode: On") != std::string::npos);
}

TEST_CASE("help: banner names the version and the help key")
{
    auto banner = winserial::app::BannerText();
    CHECK(banner.find(std::string("WinSerial ") + APP_VERSION_STR) != std::string::npos);
    CHECK(banner.find("Ctrl+A then Ctrl+H") != std::string::npos);
}
