// SPDX-License-Identifier: MIT
// Break, DTR/RTS, paste delay and the in-session port settings (Ctrl+] b, d, s, p).
#include "app/EscapeKeys.h"
#include "app/OpenPlan.h"
#include "cli/CommandLine.h"
#include "config/Profiles.h"
#include "picker/ProfileForm.h"
#include "serial/Link.h"
#include "serial/Settings.h"

#include <catch2/catch_test_macros.hpp>

using namespace winserial;

namespace
{
cli::Options Parse(std::vector<std::string> args)
{
    auto r = cli::ParseCommandLine(args);
    INFO(r.error);
    REQUIRE(r.ok);
    return r.options;
}
} // namespace

TEST_CASE("Ctrl+] b, d, s and p", "[line-control]")
{
    app::EscapeKeys e;
    auto r = e.Feed("\x1d" "b\x1d\x04\x1dS\x1dp");
    REQUIRE(r.commands.size() == 4);
    CHECK(r.commands[0] == app::Command::Break);
    CHECK(r.commands[1] == app::Command::ToggleDtr); // Ctrl+D
    CHECK(r.commands[2] == app::Command::ToggleRts);
    CHECK(r.commands[3] == app::Command::PortSettings);
    CHECK(r.toDevice.empty());
    const std::string help = app::EscapeKeys::HelpText();
    CHECK(help.find("b  send a break") != std::string::npos);
    CHECK(help.find("p  port settings") != std::string::npos);
}

TEST_CASE("Control lines: text and DCB fields", "[line-control]")
{
    serial::ControlLines lines;
    CHECK(serial::Describe(lines, serial::FlowControl::None) == "DTR on, RTS on");
    lines.dtr = false;
    CHECK(serial::Describe(lines, serial::FlowControl::XonXoff) == "DTR off, RTS on");
    lines.rts = false;
    CHECK(serial::Describe(lines, serial::FlowControl::None) == "DTR off, RTS off");
    CHECK(serial::Describe(lines, serial::FlowControl::RtsCts) == "DTR off, RTS flow control");

    serial::LineSettings s;
    auto f = serial::ToDcbFields(s);
    CHECK(f.dtrEnable);
    CHECK(f.rtsEnable);
    f = serial::ToDcbFields(s, lines);
    CHECK_FALSE(f.dtrEnable);
    CHECK_FALSE(f.rtsEnable);
    CHECK_FALSE(f.rtsHandshake);
    s.flow = serial::FlowControl::RtsCts;
    CHECK(serial::ToDcbFields(s, lines).rtsHandshake); // the driver drives RTS
}

TEST_CASE("Line control options: profile fields", "[line-control]")
{
    auto pf = config::ParseProfiles(
        R"({"profiles": [{"id": "esp32", "port": "COM7", "dtr": false, "rts": false, "pasteDelayMs": 5},
                         {"id": "bad1", "port": "COM4", "dtr": "off"},
                         {"id": "bad2", "port": "COM4", "pasteDelayMs": 1001},
                         {"id": "bad3", "port": "COM4", "pasteDelayMs": -1}]})");
    REQUIRE(pf.profiles.size() == 1);
    CHECK(pf.errors.size() == 3);
    const auto &p = pf.profiles[0];
    CHECK_FALSE(p.lines.dtr);
    CHECK_FALSE(p.lines.rts);
    CHECK(p.pasteDelayMs == 5);

    const std::string text = config::SerializeProfiles(pf.profiles);
    CHECK(text.find("\"dtr\": false") != std::string::npos);
    CHECK(text.find("\"pasteDelayMs\": 5") != std::string::npos);
    auto again = config::ParseProfiles(text);
    REQUIRE(again.profiles.size() == 1);
    CHECK(again.profiles[0].lines == p.lines);

    config::Profile plain;
    plain.id = "x";
    plain.port = "COM5";
    const std::string plainText = config::SerializeProfiles({plain});
    CHECK(plainText.find("dtr") == std::string::npos);
    CHECK(plainText.find("pasteDelayMs") == std::string::npos);
}

TEST_CASE("Line control options: command line over the profile", "[line-control]")
{
    const auto profiles =
        config::ParseProfiles(R"({"profiles": [{"id": "esp32", "port": "COM7", "dtr": false, "pasteDelayMs": 5}]})")
            .profiles;
    const auto plan = [&](std::vector<std::string> args) {
        const auto o = Parse(std::move(args));
        return app::MakePlan(o, o.profileId.empty() ? nullptr : config::FindProfile(profiles, o.profileId));
    };

    auto plain = plan({"COM5"});
    CHECK(plain.lines.dtr);
    CHECK(plain.lines.rts);
    CHECK(plain.pasteDelayMs == 0);

    auto fromProfile = plan({"esp32"});
    CHECK_FALSE(fromProfile.lines.dtr);
    CHECK(fromProfile.lines.rts);
    CHECK(fromProfile.pasteDelayMs == 5);

    auto flags = plan({"--dtr", "ON", "--rts", "off", "--paste-delay", "0", "esp32"});
    CHECK(flags.lines.dtr);
    CHECK_FALSE(flags.lines.rts);
    CHECK(flags.pasteDelayMs == 0);

    for (auto bad : std::vector<std::vector<std::string>>{{"--dtr", "yes", "COM5"},
                                                         {"--rts"},
                                                         {"--paste-delay", "1001", "COM5"},
                                                         {"--paste-delay", "-1", "COM5"},
                                                         {"--paste-delay", "5ms", "COM5"},
                                                         {"--dtr", "off"}})
        CHECK_FALSE(cli::ParseCommandLine(bad).ok);

    auto saved = app::ProfileFromOptions(Parse({"--save", "z", "COM5", "--dtr", "off", "--paste-delay", "3"}), nullptr);
    CHECK_FALSE(saved.lines.dtr);
    CHECK(saved.pasteDelayMs == 3);
}

TEST_CASE("Port settings form (Ctrl+] p)", "[line-control]")
{
    picker::PortSettings current;
    current.settings.baud = 9600;
    current.settings.flow = serial::FlowControl::XonXoff;
    current.lines.rts = false;
    current.enter = serial::EnterMode::CrLf;
    current.pasteDelayMs = 10;
    auto form = picker::FormFromPortSettings(current);
    CHECK(form.baud == "9600");
    CHECK(form.pasteDelay == "10");
    CHECK_FALSE(form.rts);
    CHECK_FALSE(picker::ValidatePortSettings(form));
    auto back = picker::PortSettingsFromForm(form);
    CHECK(back.settings == current.settings);
    CHECK(back.lines == current.lines);
    CHECK(back.enter == current.enter);
    CHECK(back.pasteDelayMs == 10);

    form.pasteDelay = "";
    CHECK_FALSE(picker::ValidatePortSettings(form));
    CHECK(picker::PortSettingsFromForm(form).pasteDelayMs == 0);
    form.pasteDelay = "1001";
    REQUIRE(picker::ValidatePortSettings(form));
    CHECK(picker::ValidatePortSettings(form)->field == picker::kFieldPasteDelay);
    form.pasteDelay = "0";
    form.baud = "fast";
    REQUIRE(picker::ValidatePortSettings(form));
    CHECK(picker::ValidatePortSettings(form)->field == picker::kFieldBaud);
    form.baud = "115200";
    form.dataBits = 5;
    form.stopBits = serial::StopBits::Two;
    REQUIRE(picker::ValidatePortSettings(form));
    CHECK(picker::ValidatePortSettings(form)->field == picker::kFieldStopBits);
}
