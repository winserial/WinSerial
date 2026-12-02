// SPDX-License-Identifier: MIT
#include "app/OpenPlan.h"
#include "app/EscapeKeys.h"
#include "cli/CommandLine.h"
#include "config/Profiles.h"
#include "log/LogText.h"
#include "log/SessionLog.h"
#include "picker/ProfileForm.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>

using namespace winserial;
using log::LineAssembler;
using log::ScreenTimestamper;

namespace
{
std::string FakeTime()
{
    return "T";
}

std::string Feed(LineAssembler &a, std::string_view s)
{
    std::string out = a.Feed(s);
    return out;
}

const std::string TS = "\x1b[0;90m[T]\x1b[0m ";

cli::Options Parse(std::vector<std::string> args)
{
    auto r = cli::ParseCommandLine(args);
    REQUIRE(r.ok);
    return r.options;
}
} // namespace

TEST_CASE("Log text: escape sequences are dropped, lines get a time", "[log]")
{
    LineAssembler a(true, FakeTime);
    CHECK(Feed(a, "ab\x1b[31mcd\x1b[0m\r\nnext") == "[T] abcd\r\n");
    CHECK(a.Flush() == "[T] next\r\n");
    CHECK(a.Flush().empty());
}

TEST_CASE("Log text: titles and cursor moves are not text", "[log]")
{
    LineAssembler a(false, FakeTime);
    CHECK(Feed(a, "\x1b]0;root@pi4: ~\x07$ ls\x1b[K\r\n") == "$ ls\r\n");
}

TEST_CASE("Log text: a lone CR redraws the line (progress bars)", "[log]")
{
    LineAssembler a(false, FakeTime);
    CHECK(Feed(a, "10%\r50%\r100%\r\n") == "100%\r\n");
}

TEST_CASE("Log text: backspace removes a whole UTF-8 character", "[log]")
{
    LineAssembler a(false, FakeTime);
    CHECK(Feed(a, "lsx\b \b\r\n") == "ls\r\n"); // "\b \b" is how a terminal erases a character
    CHECK(Feed(a, "thi\xE1\xBA\xBF\b\r\n") == "thi\r\n");
}

TEST_CASE("Log text: empty lines are kept", "[log]")
{
    LineAssembler a(true, FakeTime);
    CHECK(Feed(a, "a\r\n\r\nb\r\n") == "[T] a\r\n[T] \r\n[T] b\r\n");
}

TEST_CASE("Log text: full-screen apps are not logged, only noted", "[log]")
{
    LineAssembler a(true, FakeTime);
    const std::string out = Feed(a, "before\r\n\x1b[?1049h\x1b[H\x1b[2Jvim screen\r\nmore\x1b[?1049l$ ");
    CHECK(out == "[T] before\r\n[T] --- full-screen app opened (not logged) ---\r\n"
                 "[T] --- full-screen app closed ---\r\n");
    CHECK(a.Flush() == "[T] $ \r\n");
}

TEST_CASE("Log text: markers end the current line first", "[log]")
{
    LineAssembler a(true, FakeTime);
    CHECK(Feed(a, "half").empty());
    CHECK(a.Marker("--- reconnected ---") == "[T] half\r\n[T] --- reconnected ---\r\n");
    a.SetTimestamps(false);
    CHECK(a.Marker("x") == "x\r\n");
}

TEST_CASE("NowTimeText is HH:MM:SS.mmm", "[log]")
{
    const std::string t = log::NowTimeText();
    REQUIRE(t.size() == 12);
    CHECK(t[2] == ':');
    CHECK(t[5] == ':');
    CHECK(t[8] == '.');
}

TEST_CASE("Screen timestamps: prefix each line when enabled", "[log]")
{
    ScreenTimestamper s(FakeTime);
    CHECK(s.Process("a\r\nb") == "a\r\nb"); // off: unchanged, state still tracked
    s.SetEnabled(true);
    CHECK(s.Process("c\r\nd") == "c\r\n" + TS + "d"); // switched on mid-line: from the next line
    CHECK(s.Process("\r\n\x1b[34mblue\r\n") == "\r\n\x1b[34m" + TS + "\x1b[34mblue\r\n");
}

TEST_CASE("Screen timestamps: keep the device's color after the prefix", "[log]")
{
    ScreenTimestamper s(FakeTime);
    s.SetEnabled(true);
    CHECK(s.Process("\x1b[1;32mok\r\nstill green") ==
          "\x1b[1;32m" + TS + "\x1b[1;32mok\r\n" + TS + "\x1b[1;32mstill green");
}

TEST_CASE("Screen timestamps: never inside a full-screen app", "[log]")
{
    ScreenTimestamper s(FakeTime);
    s.SetEnabled(true);
    CHECK(s.Process("\x1b[?1049hx\r\ny\r\n") == "\x1b[?1049hx\r\ny\r\n");
    CHECK(s.InAltScreen());
    CHECK(s.Process("\x1b[?1049l$ ") == "\x1b[?1049l" + TS + "$ ");
    CHECK_FALSE(s.InAltScreen());
    s.Process("\x1b[?1049h");
    s.Reset();
    CHECK_FALSE(s.InAltScreen());
    CHECK(s.Process("z") == TS + "z");
}

TEST_CASE("SessionLog writes a plain text file with markers", "[log]")
{
    const auto dir = std::filesystem::temp_directory_path() / "winserial-tests" / "logs";
    std::filesystem::remove_all(dir);
    log::SessionLog l("lab/pi4", "Pi4 console (COM3) 115200 8N1", false);
    CHECK_FALSE(l.IsOn());
    l.Write("ignored while off\r\n");
    std::string error;
    REQUIRE(l.Start(&error, dir));
    CHECK(l.IsOn());
    const auto path = l.Path();
    CHECK(path.filename().string().rfind("lab_pi4-", 0) == 0); // file-safe name
    CHECK(path.extension() == ".log");
    l.Write("\x1b[31merror\x1b[0m: x\r\npartial");
    l.Marker("connection lost");
    l.Write("after\r\n");
    l.Stop();
    CHECK_FALSE(l.IsOn());

    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string text = ss.str();
    CHECK(text.rfind("# WinSerial session log: Pi4 console (COM3) 115200 8N1, started ", 0) == 0);
    CHECK(text.find("error: x\r\npartial\r\n--- connection lost ---\r\nafter\r\n") != std::string::npos);
    CHECK(text.find("ignored while off") == std::string::npos);
    CHECK(text.find("# log closed ") != std::string::npos);
    CHECK(text.find('\x1b') == std::string::npos);

    // A second log in the same second gets its own file.
    log::SessionLog l2("lab/pi4", "t", false);
    REQUIRE(l2.Start(&error, dir));
    log::SessionLog l3("lab/pi4", "t", false);
    REQUIRE(l3.Start(&error, dir));
    CHECK(l2.Path() != l3.Path());
}

TEST_CASE("Ctrl+] l and Ctrl+] t", "[log]")
{
    app::EscapeKeys e;
    auto r = e.Feed("\x1dl\x1dt");
    REQUIRE(r.commands.size() == 2);
    CHECK(r.commands[0] == app::Command::ToggleLog);
    CHECK(r.commands[1] == app::Command::ToggleTimestamps);
}

namespace
{
const char *const kLogProfiles =
    R"({"profiles": [{"id": "pi4", "port": "COM3", "log": {"enabled": true, "timestamps": false},
                      "screenTimestamps": true, "onConnect": ["dmesg -n 8", "uname -a"]},
                     {"id": "bad1", "port": "COM4", "log": "yes"},
                     {"id": "bad2", "port": "COM4", "onConnect": "ls"},
                     {"id": "bad3", "port": "COM4", "onConnect": ["a\nb"]},
                     {"id": "bad4", "port": "COM4", "screenTimestamps": 1}]})";

app::OpenPlan Plan(std::vector<std::string> args, const std::vector<config::Profile> &profiles)
{
    const auto o = Parse(std::move(args));
    return app::MakePlan(o, o.profileId.empty() ? nullptr : config::FindProfile(profiles, o.profileId));
}
} // namespace

TEST_CASE("Log options: profile fields", "[log]")
{
    auto pf = config::ParseProfiles(kLogProfiles);
    REQUIRE(pf.profiles.size() == 1);
    CHECK(pf.errors.size() == 4);
    const auto &p = pf.profiles[0];
    CHECK(p.logEnabled);
    CHECK_FALSE(p.logTimestamps);
    CHECK(p.screenTimestamps);
    CHECK(p.onConnect == std::vector<std::string>{"dmesg -n 8", "uname -a"});

    const std::string text = config::SerializeProfiles(pf.profiles);
    CHECK(text.find("\"timestamps\": false") != std::string::npos);
    CHECK(text.find("\"screenTimestamps\": true") != std::string::npos);
    CHECK(text.find("\"dmesg -n 8\"") != std::string::npos);
    auto again = config::ParseProfiles(text);
    REQUIRE(again.profiles.size() == 1);
    CHECK(again.profiles[0].onConnect == p.onConnect);

    // Defaults are not written.
    config::Profile plain;
    plain.id = "x";
    plain.port = "COM5";
    const std::string plainText = config::SerializeProfiles({plain});
    CHECK(plainText.find("\"log\"") == std::string::npos);
    CHECK(plainText.find("screenTimestamps") == std::string::npos);
    CHECK(plainText.find("onConnect") == std::string::npos);
}

TEST_CASE("Log options: command line over the profile", "[log]")
{
    const auto profiles = config::ParseProfiles(kLogProfiles).profiles;

    // Defaults: no log, times in the log file, none on screen, nothing typed.
    auto plain = Plan({"COM5"}, {});
    CHECK_FALSE(plain.logEnabled);
    CHECK(plain.logTimestamps);
    CHECK_FALSE(plain.screenTimestamps);
    CHECK(plain.onConnect.empty());

    auto plan = Plan({"pi4"}, profiles);
    CHECK(plan.logEnabled);
    CHECK_FALSE(plan.logTimestamps);
    CHECK(plan.screenTimestamps);
    CHECK(plan.onConnect.size() == 2);
    CHECK_FALSE(Plan({"--no-log", "pi4"}, profiles).logEnabled);
    CHECK(Plan({"--no-on-connect", "pi4"}, profiles).onConnect.empty());
    CHECK(Plan({"--on-connect", "id", "pi4"}, profiles).onConnect == std::vector<std::string>{"id"});

    auto flags = Plan({"--log", "--log-no-timestamps", "--timestamps", "--on-connect", "a", "--on-connect", "b c",
                       "COM5"},
                      {});
    CHECK(flags.logEnabled);
    CHECK_FALSE(flags.logTimestamps);
    CHECK(flags.screenTimestamps);
    CHECK(flags.onConnect == std::vector<std::string>{"a", "b c"});
    CHECK(Plan({"--test-pipe", "p", "--log"}, {}).logEnabled);

    CHECK_FALSE(cli::ParseCommandLine({"--on-connect", "", "COM5"}).ok);
    CHECK_FALSE(cli::ParseCommandLine({"--on-connect"}).ok);

    // --save keeps them.
    auto saved = app::ProfileFromOptions(Parse({"--save", "z", "COM5", "--log", "--timestamps", "--on-connect", "ls"}),
                                         nullptr);
    CHECK(saved.logEnabled);
    CHECK(saved.screenTimestamps);
    CHECK(saved.onConnect == std::vector<std::string>{"ls"});
}

TEST_CASE("On-connect input: each command followed by Enter", "[log]")
{
    CHECK(app::OnConnectInput({}, serial::EnterMode::Cr).empty());
    CHECK(app::OnConnectInput({"dmesg -n 8", "", "id"}, serial::EnterMode::Cr) == "dmesg -n 8\rid\r");
    CHECK(app::OnConnectInput({"ls"}, serial::EnterMode::CrLf) == "ls\r\n");
}

TEST_CASE("Profile form: log, timestamps and commands round-trip", "[log]")
{
    config::Profile p;
    p.id = "pi4";
    p.port = "COM3";
    p.logEnabled = true;
    p.logTimestamps = false;
    p.screenTimestamps = true;
    p.onConnect = {"dmesg -n 8", "  indented"};
    auto form = picker::FormFromProfile(p);
    CHECK(form.logEnabled);
    CHECK_FALSE(form.logTimestamps);
    CHECK(form.screenTimestamps);
    CHECK(form.onConnect == "dmesg -n 8\r\n  indented");
    auto back = picker::ProfileFromForm(form, &p);
    CHECK(back.logEnabled);
    CHECK_FALSE(back.logTimestamps);
    CHECK(back.screenTimestamps);
    CHECK(back.onConnect == p.onConnect);

    CHECK(picker::SplitCommands("a\r\n\r\n  \nb\n") == std::vector<std::string>{"a", "b"});
    CHECK(picker::SplitCommands("").empty());
}

TEST_CASE("Log text: a very long line is written in pieces", "[log]")
{
    LineAssembler a(false, FakeTime);
    const std::string big(LineAssembler::kMaxLine * 2 + 10, 'x');
    const std::string out = a.Feed(big);
    CHECK(out == std::string(LineAssembler::kMaxLine, 'x') + "\r\n" + std::string(LineAssembler::kMaxLine, 'x') + "\r\n");
    CHECK(a.Flush() == std::string(10, 'x') + "\r\n");

    // A UTF-8 character at the cut goes to the next piece whole.
    LineAssembler u(false, FakeTime);
    const std::string text = std::string(LineAssembler::kMaxLine - 1, 'y') + "\xc3\xa9" + "z";
    const std::string pieces = u.Feed(text);
    CHECK(pieces == std::string(LineAssembler::kMaxLine - 1, 'y') + "\r\n");
    CHECK(u.Flush() == "\xc3\xa9z\r\n");
}

TEST_CASE("SessionLog can be read while it is written", "[log]")
{
    const auto dir = std::filesystem::temp_directory_path() / "winserial-tests" / "logs-shared";
    std::filesystem::remove_all(dir);
    log::SessionLog l("pi4", "t", false);
    std::string error;
    REQUIRE(l.Start(&error, dir));
    l.Write("first line\r\n");
    {
        std::ifstream in(l.Path(), std::ios::binary); // like Get-Content -Wait or an editor
        REQUIRE(in.is_open());
        std::stringstream ss;
        ss << in.rdbuf();
        CHECK(ss.str().find("first line\r\n") != std::string::npos);
    }
    CHECK(l.TakeFailure().empty());
    l.Stop();
}
