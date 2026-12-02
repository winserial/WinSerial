// SPDX-License-Identifier: MIT
#include "app/OpenPlan.h"
#include "config/Migration.h"
#include "config/Profiles.h"

#include <catch2/catch_test_macros.hpp>

#include <windows.h>

#include <filesystem>

using namespace winserial;
using namespace winserial::config;

namespace
{
bool Contains(const std::vector<std::string> &items, const std::string &part)
{
    for (const auto &i : items)
        if (i.find(part) != std::string::npos)
            return true;
    return false;
}

void WriteDword(const std::wstring &key, const wchar_t *name, DWORD value)
{
    HKEY h;
    REQUIRE(::RegCreateKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &h, nullptr) ==
            ERROR_SUCCESS);
    ::RegSetValueExW(h, name, 0, REG_DWORD, reinterpret_cast<const BYTE *>(&value), sizeof(value));
    ::RegCloseKey(h);
}

std::filesystem::path TempFile(const char *name)
{
    auto dir = std::filesystem::temp_directory_path() / "winserial-tests";
    std::filesystem::create_directories(dir);
    return dir / name;
}
} // namespace

TEST_CASE("profiles: ids", "[profiles]")
{
    CHECK(IsValidProfileId("pi4-console"));
    CHECK(IsValidProfileId("Lab_debug.2"));
    CHECK_FALSE(IsValidProfileId(""));
    CHECK_FALSE(IsValidProfileId("-x"));
    CHECK_FALSE(IsValidProfileId("COM5"));
    CHECK_FALSE(IsValidProfileId("com12-debug")); // looks like a port
    CHECK_FALSE(IsValidProfileId("pi4 console"));
    CHECK(IsValidProfileId("commander")); // "com" + letter is fine
}

TEST_CASE("profiles: parse all fields", "[profiles]")
{
    const auto pf = ParseProfiles(R"({
      // comment
      "version": 1,
      "profiles": [
        { "id": "pi4", "name": "Pi4 console", "port": "com3", "baud": 115200, "dataBits": 8,
          "parity": "none", "stopBits": "1", "flowControl": "none", "localEcho": true, "enter": "crlf",
          "highlight": ["default", "kernel"], "futureField": { "a": 1 } },
        { "id": "old-modem", "port": "COM9", "baud": 9600, "dataBits": 7, "parity": "even", "stopBits": 2,
          "flowControl": "rtscts" }
      ]})");
    REQUIRE(pf.errors.empty());
    REQUIRE(pf.profiles.size() == 2);
    const auto &a = pf.profiles[0];
    CHECK(a.id == "pi4");
    CHECK(a.name == "Pi4 console");
    CHECK(a.port == "COM3");
    CHECK(a.settings.baud == 115200);
    CHECK(a.localEcho);
    CHECK(a.enter == serial::EnterMode::CrLf);
    CHECK(a.highlight == std::vector<std::string>{"default", "kernel"});
    CHECK(a.extraJson.find("futureField") != std::string::npos);
    const auto &b = pf.profiles[1];
    CHECK(b.name == "old-modem");
    CHECK(b.settings.dataBits == 7);
    CHECK(b.settings.parity == serial::Parity::Even);
    CHECK(b.settings.stopBits == serial::StopBits::Two);
    CHECK(b.settings.flow == serial::FlowControl::RtsCts);
}

TEST_CASE("profiles: bad entries are skipped with a located error", "[profiles]")
{
    const auto pf = ParseProfiles(R"({"profiles": [
        { "id": "ok", "port": "COM1" },
        { "id": "noport" },
        { "id": "COM4", "port": "COM4" },
        { "id": "bits", "port": "COM1", "dataBits": 9 },
        { "id": "stop", "port": "COM1", "stopBits": "1.5" },
        { "id": "par", "port": "COM1", "parity": "odd-ish" },
        { "id": "OK", "port": "COM2" },
        "text"
    ]})");
    CHECK(pf.profiles.size() == 1);
    CHECK(Contains(pf.errors, "profiles[1] ('noport'): \"port\" must be a port name"));
    CHECK(Contains(pf.errors, "profiles[2] ('COM4'): \"id\" must be"));
    CHECK(Contains(pf.errors, "profiles[3] ('bits'): \"dataBits\" must be 5, 6, 7 or 8"));
    CHECK(Contains(pf.errors, "profiles[4] ('stop'): 1.5 stop bits only work with 5 data bits"));
    CHECK(Contains(pf.errors, "profiles[5] ('par'): \"parity\" must be"));
    CHECK(Contains(pf.errors, "profiles[6] ('OK'): duplicate id"));
    CHECK(Contains(pf.errors, "profiles[7]: expected an object"));
}

TEST_CASE("profiles: invalid JSON is an error, not an empty list", "[profiles]")
{
    const auto pf = ParseProfiles("{ not json");
    CHECK(pf.profiles.empty());
    CHECK(Contains(pf.errors, "not valid JSON"));
}

TEST_CASE("profiles: save and load keep every field", "[profiles]")
{
    Profile p;
    p.id = "pi4";
    p.name = "Pi4 console";
    p.port = "COM3";
    p.settings.baud = 921600;
    p.settings.parity = serial::Parity::Mark;
    p.localEcho = true;
    p.enter = serial::EnterMode::Lf;
    p.highlight = {"kernel"};
    p.extraJson = R"({"wtTab":{"color":"#2d7d46"}})";
    const auto path = TempFile("profiles.json");
    std::string error;
    REQUIRE(SaveProfiles(path, {p}, &error));
    const auto pf = LoadProfiles(path);
    REQUIRE(pf.errors.empty());
    REQUIRE(pf.profiles.size() == 1);
    const auto &q = pf.profiles[0];
    CHECK(q.name == p.name);
    CHECK(q.port == p.port);
    CHECK(q.settings == p.settings);
    CHECK(q.localEcho);
    CHECK(q.enter == serial::EnterMode::Lf);
    CHECK(q.highlight == p.highlight);
    CHECK(q.extraJson.find("#2d7d46") != std::string::npos);
    CHECK(FindProfile(pf.profiles, "Pi4") != nullptr);
}

TEST_CASE("history: record, parse and limit", "[profiles]")
{
    std::vector<RecentEntry> recent;
    RecentEntry a;
    a.port = "COM3";
    RecordRecent(recent, a);
    RecentEntry b;
    b.port = "COM6";
    b.settings.baud = 9600;
    RecordRecent(recent, b);
    a.settings.baud = 57600; // same port again: moves to the front with the new settings
    RecordRecent(recent, a);
    REQUIRE(recent.size() == 2);
    CHECK(recent[0].port == "COM3");
    CHECK(recent[0].settings.baud == 57600);

    RecentEntry viaProfile;
    viaProfile.port = "COM3";
    viaProfile.profileId = "pi4";
    RecordRecent(recent, viaProfile); // a profile entry is separate from the plain port
    CHECK(recent.size() == 3);

    for (int i = 1; i <= 30; ++i)
    {
        RecentEntry e;
        e.port = "COM" + std::to_string(i + 20);
        RecordRecent(recent, e);
    }
    CHECK(recent.size() == kMaxRecent);

    const auto parsed = ParseHistory(SerializeHistory(recent));
    REQUIRE(parsed.size() == recent.size());
    CHECK(parsed[0].port == recent[0].port);

    const auto tolerant = ParseHistory(R"({"recent": [
        {"port": "COM5", "baud": 9600, "frame": "7E1", "flowControl": "xonxoff", "localEcho": true},
        {"port": "nope"}, {"port": "COM6", "baud": "fast", "frame": "9Q9"}, 5]})");
    REQUIRE(tolerant.size() == 2);
    CHECK(tolerant[0].settings.dataBits == 7);
    CHECK(tolerant[0].settings.flow == serial::FlowControl::XonXoff);
    CHECK(tolerant[0].localEcho);
    CHECK(tolerant[1].settings == serial::LineSettings{});
    CHECK(ParseHistory("broken").empty());
}

TEST_CASE("open plan: command-line values over the profile", "[plan]")
{
    Profile p;
    p.id = "pi4";
    p.name = "Pi4 console";
    p.port = "COM3";
    p.settings.baud = 9600;
    p.localEcho = true;
    p.highlight = {"kernel"};

    cli::Options o;
    o.profileId = "pi4";
    auto plan = app::MakePlan(o, &p);
    CHECK(plan.port == "COM3");
    CHECK(plan.settings.baud == 9600);
    CHECK(plan.echo);
    CHECK(plan.highlightSets == std::vector<std::string>{"kernel"});
    CHECK(plan.profileName == "Pi4 console");
    CHECK(app::PlanLabel(plan, "COM3") == "Pi4 console (COM3)");

    o.settings.baud = 115200;
    o.baudGiven = true;
    o.echo = false;
    o.echoGiven = true;
    o.highlight = false;
    o.highlightGiven = true;
    plan = app::MakePlan(o, &p);
    CHECK(plan.settings.baud == 115200);
    CHECK_FALSE(plan.echo);
    CHECK_FALSE(plan.highlight);
    CHECK(plan.highlightSets == std::vector<std::string>{"kernel"});

    o.testPipe = "p";
    CHECK(app::MakePlan(o, &p).port.empty());
}

TEST_CASE("open plan: --save updates only what was given", "[plan]")
{
    cli::Options o;
    o.profileId = "pi4";
    o.port = "COM4";
    auto p = app::ProfileFromOptions(o, nullptr);
    CHECK(p.id == "pi4");
    CHECK(p.name == "pi4");
    CHECK(p.settings == serial::LineSettings{});

    Profile existing;
    existing.id = "pi4";
    existing.name = "Pi4 console";
    existing.port = "COM3";
    existing.settings.baud = 9600;
    existing.localEcho = true;
    o.settings.flow = serial::FlowControl::RtsCts;
    o.flowGiven = true;
    p = app::ProfileFromOptions(o, &existing);
    CHECK(p.port == "COM4");
    CHECK(p.name == "Pi4 console");
    CHECK(p.settings.baud == 9600);
    CHECK(p.settings.flow == serial::FlowControl::RtsCts);
    CHECK(p.localEcho);

    const auto recent = app::RecentFromPlan(app::MakePlan(o, &p));
    CHECK(recent.port == "COM4");
    CHECK(recent.profileId == "pi4");
    CHECK(recent.lastConnected.size() == 20);
}

TEST_CASE("migration: 1.x Registry settings become the first recent entry", "[profiles]")
{
    const std::wstring key = L"Software\\WinSerialTest\\migration-" + std::to_wstring(::GetCurrentProcessId());
    const auto history = TempFile("history-migration.json");
    std::filesystem::remove(history);

    // No key: nothing to import
    CHECK_FALSE(RecentFromRegistry(key.c_str()).has_value());
    CHECK_FALSE(ImportRegistryHistory(history, key.c_str()));
    CHECK_FALSE(std::filesystem::exists(history));

    // The key exists but names no port: nothing to import
    WriteDword(key, L"BaudRate", 115200);
    REQUIRE(ReadLegacySettings(key.c_str()).has_value());
    CHECK(ReadLegacySettings(key.c_str())->BaudRate == 115200);
    CHECK(ReadLegacySettings(key.c_str())->WordLength == 8); // missing value: default
    CHECK_FALSE(RecentFromRegistry(key.c_str()).has_value());

    // What 1.x wrote
    WriteDword(key, L"Serial", 6);
    WriteDword(key, L"BaudRate", 921600);
    WriteDword(key, L"WordLength", 7);
    WriteDword(key, L"StopBit", 0);
    WriteDword(key, L"Parity", 2);
    WriteDword(key, L"FlowControl", 0);
    WriteDword(key, L"KeywordHighlighting", 1);
    WriteDword(key, L"EchoMode", 1);
    REQUIRE(ImportRegistryHistory(history, key.c_str()));
    const auto recent = LoadHistory(history);
    REQUIRE(recent.size() == 1);
    CHECK(recent[0].port == "COM6");
    CHECK(recent[0].settings.baud == 921600);
    CHECK(recent[0].settings.dataBits == 7);
    CHECK(recent[0].settings.parity == serial::Parity::Even);
    CHECK(recent[0].localEcho);

    // Only once: the history file exists now
    CHECK_FALSE(ImportRegistryHistory(history, key.c_str()));

    // 1.x allowed 10 data bits: the settings fall back to 8N1 with the same baud rate
    WriteDword(key, L"WordLength", 10);
    CHECK(RecentFromRegistry(key.c_str())->settings.dataBits == 8);
    CHECK(RecentFromRegistry(key.c_str())->settings.baud == 921600);

    ::RegDeleteTreeW(HKEY_CURRENT_USER, key.c_str());
    std::filesystem::remove(history);
}

TEST_CASE("profiles.json: top-level keys are kept when saving", "[profiles]")
{
    Profile p;
    p.id = "pi4";
    p.port = "COM3";
    const std::string previous = R"({
  // a comment (not kept)
  "$schema": "https://example.invalid/profiles.schema.json",
  "version": 1,
  "profiles": []
})";
    const std::string text = SerializeProfiles({p}, previous);
    CHECK(text.find("\"$schema\": \"https://example.invalid/profiles.schema.json\"") != std::string::npos);
    CHECK(text.find("\"pi4\"") != std::string::npos);
    CHECK(ParseProfiles(text).profiles.size() == 1);
    CHECK(SerializeProfiles({p}, "not json").find("$schema") == std::string::npos);
}
