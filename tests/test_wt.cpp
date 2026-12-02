// SPDX-License-Identifier: MIT
#include "cli/CommandLine.h"
#include "config/Profiles.h"
#include "wt/Fragment.h"
#include "wt/LegacyProfile.h"

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <regex>

using namespace winserial;
using nlohmann::json;

TEST_CASE("GuidV5 is stable, well-formed, version 5", "[wt]")
{
    const std::string a = wt::GuidV5("winserial:profile:pi4");
    CHECK(a == wt::GuidV5("winserial:profile:pi4"));
    CHECK(a != wt::GuidV5("winserial:profile:pi4-2"));
    CHECK(std::regex_match(a, std::regex(R"(\{[0-9a-f]{8}-[0-9a-f]{4}-5[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}\})")));
    // Fixed forever: a different value would give every user a second set of WT profiles.
    CHECK(wt::ProfileGuid("") == wt::GuidV5("winserial:picker"));
}

TEST_CASE("ProfileGuid ignores id case and differs from the base profile", "[wt]")
{
    CHECK(wt::ProfileGuid("Pi4-Lab") == wt::ProfileGuid("pi4-lab"));
    CHECK(wt::ProfileGuid("") != wt::ProfileGuid("pi4-lab"));
}

TEST_CASE("BuildFragment lists the picker and every profile", "[wt]")
{
    std::vector<config::Profile> ps(2);
    ps[0].id = "pi4";
    ps[0].name = "Pi4 console";
    ps[0].port = "COM3";
    ps[0].extraJson = R"({"wtTab": {"color": "#2d7d46"}})";
    ps[1].id = "lab";
    ps[1].name = "lab";
    ps[1].port = "COM5";
    ps[1].extraJson = R"({"wtTab": {"color": "green"}})"; // invalid: ignored

    const auto j =
        json::parse(wt::BuildFragment(ps, std::filesystem::path(L"C:\\Program Files\\WinSerial\\WinSerial.exe")));
    const auto &list = j["profiles"];
    REQUIRE(list.size() == 3);

    CHECK(list[0]["name"] == "WinSerial");
    CHECK(list[0]["guid"] == wt::ProfileGuid(""));
    CHECK(list[0]["commandline"] == "\"C:\\Program Files\\WinSerial\\WinSerial.exe\"");
    CHECK(list[0]["icon"] == "C:\\Program Files\\WinSerial\\WinSerial.exe");

    CHECK(list[1]["name"] == "WinSerial: Pi4 console");
    CHECK(list[1]["guid"] == wt::ProfileGuid("pi4"));
    CHECK(list[1]["commandline"] == "\"C:\\Program Files\\WinSerial\\WinSerial.exe\" pi4");
    CHECK(list[1]["tabColor"] == "#2d7d46");

    CHECK(list[2]["name"] == "WinSerial: lab");
    CHECK_FALSE(list[2].contains("tabColor"));
}

TEST_CASE("ParseCommandLine: Windows Terminal options", "[cli]")
{
    CHECK(cli::ParseCommandLine({"--wt-install"}).options.action == cli::Action::WtInstall);
    CHECK(cli::ParseCommandLine({"--wt-uninstall"}).options.action == cli::Action::WtUninstall);
    CHECK_FALSE(cli::ParseCommandLine({"--wt-install", "COM3"}).ok);
    CHECK_FALSE(cli::ParseCommandLine({"--wt-install", "--list"}).ok);
}

namespace
{

// The profile list as WinSerial 1.x's installer and Windows Terminal leave it: the 1.x entry
// (unquoted path with a space), a user's own entry, a stub WT keeps for a fragment profile.
const char *const kSettings = R"({
    "$schema": "https://aka.ms/terminal-profiles-schema",
    // the user's comment
    "defaultProfile": "{61c54bbd-c2c6-5271-96e7-009a87ff44bf}",
    "profiles":
    {
        "defaults": {},
        "list":
        [
            {
                "closeOnExit": "never",
                "commandline": "C:\\Program Files\\WinSerial\\WinSerial.exe",
                "guid": "{0989c721-3227-4049-bfbf-bb70af979e0c}",
                "hidden": false,
                "icon": "C:\\Program Files\\WinSerial\\WinSerial.exe",
                "name": "WinSerial"
            },
            {
                "commandline": "C:\\tools\\WinSerial.exe",
                "guid": "{24bb5602-151a-4213-ab3b-7ca634b3aac1}",
                "name": "WinSerial-dev"
            },
            {
                "guid": "{11111111-2222-5333-8444-555555555555}",
                "hidden": false,
                "name": "WinSerial",
                "source": "WinSerial"
            },
            {
                "commandline": "%SystemRoot%\\System32\\WindowsPowerShell\\v1.0\\powershell.exe",
                "font": { "face": "Cascadia Mono" }, /* nested object */
                "name": "Windows PowerShell"
            }
        ]
    }
}
)";

json Names(const std::string &text)
{
    // nlohmann with comments ignored, to check the result is still valid JSON
    const json j = json::parse(text, nullptr, true, true);
    json names = json::array();
    for (const auto &p : j["profiles"]["list"])
        names.push_back(p.value("name", "") + (p.contains("commandline") ? "" : " (stub)"));
    return names;
}

} // namespace

TEST_CASE("RemoveLegacyProfiles removes only the 1.x entry and keeps the rest as it was", "[wt]")
{
    const auto r = wt::RemoveLegacyProfiles(kSettings);
    REQUIRE(r.ok);
    CHECK(r.removed == 1);
    CHECK(Names(r.text) == json::array({"WinSerial-dev", "WinSerial (stub)", "Windows PowerShell"}));
    CHECK(r.text.find("// the user's comment") != std::string::npos);
    CHECK(r.text.find("/* nested object */") != std::string::npos);
    CHECK(r.text.find("0989c721") == std::string::npos);
    // Only the removed object (and its separator) is gone.
    const std::string original = kSettings;
    CHECK(original.size() - r.text.size() < 400);
    CHECK(r.text.substr(0, 200) == original.substr(0, 200));

    // Running it again changes nothing.
    const auto again = wt::RemoveLegacyProfiles(r.text);
    REQUIRE(again.ok);
    CHECK(again.removed == 0);
    CHECK(again.text == r.text);
}

TEST_CASE("RemoveLegacyProfiles: last item, only item, quoted path, older profiles array", "[wt]")
{
    const std::string legacy = R"({"commandline": "\"D:\\Apps\\WinSerial\\WinSerial.exe\"", "name": "WinSerial"})";

    auto last = wt::RemoveLegacyProfiles(R"({"profiles": {"list": [ {"name": "cmd"}, )" + legacy + R"( ]}})");
    REQUIRE(last.ok);
    CHECK(last.removed == 1);
    CHECK(last.text == R"({"profiles": {"list": [ {"name": "cmd"} ]}})");

    auto only = wt::RemoveLegacyProfiles(R"({"profiles": {"list": [ )" + legacy + R"(, ]}})");
    REQUIRE(only.ok);
    CHECK(only.removed == 1);
    CHECK(only.text == R"({"profiles": {"list": [ ]}})");

    auto two = wt::RemoveLegacyProfiles(R"({"profiles": [ )" + legacy + ", " + legacy + R"(, {"name": "x"} ]})");
    REQUIRE(two.ok);
    CHECK(two.removed == 2);
    CHECK(two.text == R"({"profiles": [ {"name": "x"} ]})");
}

TEST_CASE("RemoveLegacyProfiles leaves other WinSerial-like entries alone", "[wt]")
{
    for (const char *text : {
             R"({"profiles": {"list": [{"name": "WinSerial", "commandline": "C:\\x\\NotWinSerial.exe"}]}})",
             R"({"profiles": {"list": [{"name": "WinSerial", "commandline": "C:\\x\\WinSerial.exe.bak"}]}})",
             R"({"profiles": {"list": [{"name": "winserial", "commandline": "C:\\x\\WinSerial.exe"}]}})",
             R"({"profiles": {"list": [{"name": "WinSerial", "source": "WinSerial"}]}})",
             R"({"profiles": {}})",
             R"({})",
         })
    {
        const auto r = wt::RemoveLegacyProfiles(text);
        REQUIRE(r.ok);
        CHECK(r.removed == 0);
        CHECK(r.text == text);
    }
}

TEST_CASE("RemoveLegacyProfiles refuses a file it cannot read", "[wt]")
{
    for (const char *text : {R"({"profiles": {"list": [ {"name": "WinSerial" ]}})", "", R"({"a": 1} x)",
                             R"({"profiles": "unterminated)"})
    {
        const auto r = wt::RemoveLegacyProfiles(text);
        CHECK_FALSE(r.ok);
        CHECK_FALSE(r.error.empty());
    }
}

TEST_CASE("RemoveLegacyProfiles keeps a UTF-8 BOM and CRLF line ends", "[wt]")
{
    const std::string text = "\xEF\xBB\xBF{\r\n  \"profiles\": [\r\n    {\"name\": \"WinSerial\", \"commandline\": "
                             "\"WinSerial.exe\"},\r\n    {\"name\": \"cmd\"}\r\n  ]\r\n}\r\n";
    const auto r = wt::RemoveLegacyProfiles(text);
    REQUIRE(r.ok);
    CHECK(r.removed == 1);
    CHECK(r.text == "\xEF\xBB\xBF{\r\n  \"profiles\": [\r\n    {\"name\": \"cmd\"}\r\n  ]\r\n}\r\n");
}

TEST_CASE("AddFragmentStub puts back the stub Windows Terminal writes, once", "[wt]")
{
    const std::string guid = wt::ProfileGuid("");
    const auto r = wt::AddFragmentStub(kSettings, guid, "WinSerial");
    REQUIRE(r.ok);
    CHECK(r.removed == 1);
    CHECK(Names(r.text) == json::array({"WinSerial", "WinSerial-dev", "WinSerial (stub)", "Windows PowerShell",
                                        "WinSerial (stub)"}));
    const auto j = json::parse(r.text, nullptr, true, true);
    const auto &stub = j["profiles"]["list"].back();
    CHECK(stub == json({{"guid", guid}, {"hidden", false}, {"name", "WinSerial"}, {"source", "WinSerial"}}));
    CHECK(r.text.find("// the user's comment") != std::string::npos);
    // Same indentation as the other items.
    CHECK(r.text.find("\n            {\n                \"guid\": \"" + guid + "\",") != std::string::npos);

    // Already there (any case): nothing changes, even if the user hid it.
    const auto again = wt::AddFragmentStub(r.text, guid, "WinSerial");
    REQUIRE(again.ok);
    CHECK(again.removed == 0);
    CHECK(again.text == r.text);
    std::string upper = guid;
    for (auto &c : upper)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    const std::string hidden = R"({"profiles": {"list": [{"guid": ")" + upper + R"(", "hidden": true}]}})";
    CHECK(wt::AddFragmentStub(hidden, guid, "WinSerial").removed == 0);
}

TEST_CASE("AddFragmentStub: empty list, older array, CRLF, no list, invalid", "[wt]")
{
    const auto empty = wt::AddFragmentStub(R"({"profiles": {"list": []}})", "{g}", "WinSerial");
    REQUIRE(empty.ok);
    CHECK(empty.text ==
          R"({"profiles": {"list": [ { "guid": "{g}", "hidden": false, "name": "WinSerial", "source": "WinSerial" } ]}})");

    const auto older = wt::AddFragmentStub("{\r\n  \"profiles\": [\r\n    {\"name\": \"cmd\"}\r\n  ]\r\n}\r\n",
                                           "{g}", "WinSerial");
    REQUIRE(older.ok);
    CHECK(older.text == "{\r\n  \"profiles\": [\r\n    {\"name\": \"cmd\"},\r\n    {\r\n        \"guid\": \"{g}\",\r\n"
                        "        \"hidden\": false,\r\n        \"name\": \"WinSerial\",\r\n"
                        "        \"source\": \"WinSerial\"\r\n    }\r\n  ]\r\n}\r\n");

    const auto none = wt::AddFragmentStub(R"({"profiles": {}})", "{g}", "WinSerial");
    REQUIRE(none.ok);
    CHECK(none.removed == 0);

    CHECK_FALSE(wt::AddFragmentStub(R"({"profiles": )", "{g}", "WinSerial").ok);
}

TEST_CASE("StateRemembersProfile reads generatedProfiles", "[wt]")
{
    const std::string state = R"({
        // comment
        "dismissedMessages": [],
        "generatedProfiles": ["{AAAA}", "{dabe2aaf-879d-5b45-b45d-58a8d16bc319}"],
    })";
    CHECK(wt::StateRemembersProfile(state, "{DABE2AAF-879D-5B45-B45D-58A8D16BC319}"));
    CHECK(wt::StateRemembersProfile(state, "{aaaa}"));
    CHECK_FALSE(wt::StateRemembersProfile(state, "{bbbb}"));
    CHECK_FALSE(wt::StateRemembersProfile(R"({"generatedProfiles": "{aaaa}"})", "{aaaa}"));
    CHECK_FALSE(wt::StateRemembersProfile("", "{aaaa}"));
    CHECK_FALSE(wt::StateRemembersProfile("[]", "{aaaa}"));
}

TEST_CASE("SyncStubNames sets the names of WinSerial's stubs, also ones the user renamed", "[wt]")
{
    const std::string settings = R"({
    // comment
    "profiles": {
        "list": [
            { "guid": "{AAAA}", "hidden": false, "name": "WinSerial: CB2-E13F8", "source": "WinSerial" },
            { "guid": "{bbbb}", "hidden": true, "name": "renamed in Terminal", "source": "WinSerial" },
            { "guid": "{cccc}", "name": "WinSerial: right", "source": "WinSerial" },
            { "guid": "{dddd}", "name": "WinSerial: deleted profile", "source": "WinSerial" },
            { "guid": "{aaaa}", "name": "other source", "source": "Windows.Terminal.Wsl" },
            { "guid": "{eeee}", "hidden": false, "source": "WinSerial" },
            { "commandline": "cmd.exe", "guid": "{aaaa}", "name": "user's entry" }
        ]
    }
})";
    const std::vector<std::pair<std::string, std::string>> names = {
        {"{aaaa}", "WinSerial: CB2"},
        {"{BBBB}", "WinSerial: \"lab\" \\ 2"},
        {"{cccc}", "WinSerial: right"},
        {"{eeee}", "WinSerial: no name"},
    };
    const auto r = wt::SyncStubNames(settings, names);
    REQUIRE(r.ok);
    CHECK(r.removed == 2);
    const auto j = json::parse(r.text, nullptr, true, true);
    const auto &list = j["profiles"]["list"];
    CHECK(list[0]["name"] == "WinSerial: CB2");
    CHECK(list[1]["name"] == "WinSerial: \"lab\" \\ 2");
    CHECK(list[1]["hidden"] == true); // only the name changes
    CHECK(list[2]["name"] == "WinSerial: right");
    CHECK(list[3]["name"] == "WinSerial: deleted profile");
    CHECK(list[4]["name"] == "other source");
    CHECK_FALSE(list[5].contains("name"));
    CHECK(list[6]["name"] == "user's entry");
    CHECK(r.text.find("// comment") != std::string::npos);
    // Only the two names changed, in place.
    std::string expected = settings;
    expected.replace(expected.find("\"WinSerial: CB2-E13F8\""), 22, "\"WinSerial: CB2\"");
    expected.replace(expected.find("\"renamed in Terminal\""), 21, R"("WinSerial: \"lab\" \\ 2")");
    CHECK(r.text == expected);

    // Running it again changes nothing.
    const auto again = wt::SyncStubNames(r.text, names);
    REQUIRE(again.ok);
    CHECK(again.removed == 0);
    CHECK(again.text == r.text);
}

TEST_CASE("SyncStubNames: no list, older array, invalid", "[wt]")
{
    const std::vector<std::pair<std::string, std::string>> names = {{"{g}", "WinSerial: new"}};
    const auto none = wt::SyncStubNames(R"({"profiles": {}})", names);
    REQUIRE(none.ok);
    CHECK(none.removed == 0);

    const auto older = wt::SyncStubNames(
        "\xEF\xBB\xBF{\r\n  \"profiles\": [\r\n    {\"guid\": \"{g}\", \"name\": \"old\", \"source\": \"WinSerial\"}\r\n  ]\r\n}\r\n",
        names);
    REQUIRE(older.ok);
    CHECK(older.removed == 1);
    CHECK(older.text == "\xEF\xBB\xBF{\r\n  \"profiles\": [\r\n    {\"guid\": \"{g}\", \"name\": \"WinSerial: new\", "
                        "\"source\": \"WinSerial\"}\r\n  ]\r\n}\r\n");

    CHECK_FALSE(wt::SyncStubNames(R"({"profiles": )", names).ok);
}
