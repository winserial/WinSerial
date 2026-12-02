// SPDX-License-Identifier: MIT
#include "cli/CommandLine.h"
#include "config/Profiles.h"
#include "wt/Fragment.h"
#include "wt/LegacyProfile.h"
#include "wt/TerminalSettings.h"

#include <windows.h>

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>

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
    CHECK(r.added);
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
    CHECK_FALSE(again.added);
    CHECK(again.text == r.text);
    std::string upper = guid;
    for (auto &c : upper)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    const std::string hidden = R"({"profiles": {"list": [{"guid": ")" + upper + R"(", "hidden": true}]}})";
    CHECK_FALSE(wt::AddFragmentStub(hidden, guid, "WinSerial").added);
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
    CHECK_FALSE(none.added);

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


TEST_CASE("RenameFragmentStubs sets the names of WinSerial stubs only", "[wt]")
{
    const std::string settings = "\xEF\xBB\xBF{\r\n"
                                 "  // comment\r\n"
                                 "  \"profiles\": {\r\n"
                                 "    \"list\": [\r\n"
                                 "      { \"guid\": \"{A1}\", \"hidden\": false, \"name\": \"WinSerial: CB2\", \"source\": \"WinSerial\" },\r\n"
                                 "      { \"guid\": \"{a2}\", \"name\": \"WinSerial: ok\", \"source\": \"WinSerial\" },\r\n"
                                 "      { \"guid\": \"{a3}\", \"name\": \"WinSSH: CB2\", \"source\": \"WinSSH\" },\r\n"
                                 "      { \"guid\": \"{a4}\", \"source\": \"WinSerial\" },\r\n"
                                 "      { \"guid\": \"{a5}\", \"name\": \"WinSerial\", \"commandline\": \"WinSerial.exe\" },\r\n"
                                 "      { \"guid\": \"{a6}\", \"hidden\": true, \"name\": \"Mine\", \"source\": \"WinSerial\" },\r\n"
                                 "    ]\r\n"
                                 "  }\r\n"
                                 "}\r\n";
    const std::vector<wt::FragmentEntry> entries = {{"{a1}", "WinSerial: CB2 \"lab\"\t1"},
                                                    {"{A2}", "WinSerial: ok"},
                                                    {"{a3}", "x"},
                                                    {"{a4}", "x"},
                                                    {"{a5}", "x"}};
    const auto r = wt::RenameFragmentStubs(settings, entries);
    REQUIRE(r.ok);
    REQUIRE(r.renamed.size() == 1);
    CHECK(r.renamed[0] == "WinSerial: CB2 \"lab\"\t1");

    // Only that name changed, in place; "{a6}" is not in the list, so its name stays.
    std::string expected = settings;
    const std::string from = "\"WinSerial: CB2\"";
    expected.replace(expected.find(from), from.size(), R"("WinSerial: CB2 \"lab\"\t1")");
    CHECK(r.text == expected);

    // Already in step: nothing to do.
    const auto again = wt::RenameFragmentStubs(r.text, entries);
    REQUIRE(again.ok);
    CHECK(again.renamed.empty());
    CHECK(again.text == r.text);

    // The older "profiles" array; no list at all.
    const auto old = wt::RenameFragmentStubs(R"({"profiles": [{"guid": "{g}", "name": "a", "source": "WinSerial"}]})",
                                             {{"{g}", "b"}});
    REQUIRE(old.ok);
    CHECK(json::parse(old.text)["profiles"][0]["name"] == "b");
    const auto none = wt::RenameFragmentStubs(R"({"profiles": {}})", {{"{g}", "b"}});
    REQUIRE(none.ok);
    CHECK(none.renamed.empty());

    CHECK_FALSE(wt::RenameFragmentStubs("{ \"profiles\": ", entries).ok);
}

TEST_CASE("NewEntries and RenamedEntries compare fragments by GUID", "[wt]")
{
    const std::vector<wt::FragmentEntry> before = {{"{A}", "WinSerial: a"}, {"{b}", "WinSerial: b"}};
    const std::vector<wt::FragmentEntry> now = {
        {"{a}", "WinSerial: a2"}, {"{b}", "WinSerial: b"}, {"{c}", "WinSerial: c"}};

    const auto added = wt::NewEntries(before, now);
    REQUIRE(added.size() == 1);
    CHECK(added[0].guid == "{c}");
    CHECK(wt::NewEntries({}, now).size() == 3); // no old fragment: everything is new

    const auto renamed = wt::RenamedEntries(before, now);
    REQUIRE(renamed.size() == 1);
    CHECK(renamed[0].name == "WinSerial: a2");
    CHECK(wt::RenamedEntries({}, now).empty());
}

TEST_CASE("FragmentEntries reads BuildFragment's output", "[wt]")
{
    std::vector<config::Profile> ps(1);
    ps[0].id = "Pi4";
    ps[0].name = "Pi4 console";
    ps[0].port = "COM3";
    const auto entries = wt::FragmentEntries(wt::BuildFragment(ps, std::filesystem::path(L"C:\\WinSerial.exe")));
    REQUIRE(entries.size() == 2);
    CHECK(entries[0].guid == wt::ProfileGuid(""));
    CHECK(entries[0].name == "WinSerial");
    CHECK(entries[1].guid == wt::ProfileGuid("pi4"));
    CHECK(entries[1].name == "WinSerial: Pi4 console");

    CHECK(wt::FragmentEntries("").empty());
    CHECK(wt::FragmentEntries(R"({"profiles": {}})").empty());
}

// --- WriteFragment and Terminal's settings.json (wt/TerminalSettings) ---

namespace
{

// Sets an environment variable for the scope, puts the old value back after.
class ScopedEnv
{
public:
    ScopedEnv(const wchar_t *name, const std::wstring &value) : name_(name)
    {
        std::wstring buf(32768, L'\0');
        const DWORD n = ::GetEnvironmentVariableW(name, buf.data(), static_cast<DWORD>(buf.size()));
        had_ = n > 0 && n < buf.size();
        if (had_)
            old_.assign(buf.data(), n);
        ::SetEnvironmentVariableW(name, value.c_str());
    }
    ~ScopedEnv()
    {
        ::SetEnvironmentVariableW(name_, had_ ? old_.c_str() : nullptr);
    }
    ScopedEnv(const ScopedEnv &) = delete;
    ScopedEnv &operator=(const ScopedEnv &) = delete;

private:
    const wchar_t *name_;
    std::wstring old_;
    bool had_ = false;
};

std::string ReadAll(const std::filesystem::path &p)
{
    std::ifstream in(p, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

void WriteAll(const std::filesystem::path &p, const std::string &text)
{
    std::filesystem::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

config::Profile MakeProfile(const std::string &id)
{
    config::Profile p;
    p.id = id;
    p.name = id;
    p.port = "COM3";
    return p;
}

std::string Stub(const std::string &guid, const std::string &name)
{
    return R"({"guid": ")" + guid + R"(", "hidden": false, "name": ")" + name + R"(", "source": "WinSerial"})";
}

// A temporary folder for the fragment, settings.json and state.json; never the real ones.
class WtFiles
{
public:
    explicit WtFiles(const char *tag)
        : dir_(std::filesystem::temp_directory_path() /
               (std::string("winserial-") + tag + "-" + std::to_string(::GetCurrentProcessId()))),
          fragments_(L"WINSERIAL_WT_FRAGMENTS_DIR", (dir_ / L"Fragments").wstring()),
          settings_(L"WINSERIAL_WT_SETTINGS", (dir_ / L"settings.json").wstring())
    {
        std::filesystem::remove_all(dir_);
        std::filesystem::create_directories(dir_);
    }
    ~WtFiles()
    {
        std::error_code ec;
        std::filesystem::remove_all(dir_, ec);
    }
    std::filesystem::path operator/(const wchar_t *name) const
    {
        return dir_ / name;
    }

private:
    std::filesystem::path dir_;
    ScopedEnv fragments_;
    ScopedEnv settings_;
};

} // namespace

TEST_CASE("WriteFragment puts back only the stubs of profiles entering the fragment", "[wt]")
{
    const WtFiles files("wt-restore");

    // The fragment has the picker and "kept". Terminal has seen picker, kept and "back" (removed
    // from WinSerial earlier, so Terminal dropped its stub). The user deleted "kept" in Terminal.
    std::string error;
    REQUIRE(wt::WriteFragment({MakeProfile("kept")}, &error));
    const std::string settings = R"({"profiles": {"list": [)" + Stub(wt::ProfileGuid(""), "WinSerial") + "]}}";
    WriteAll(files / L"settings.json", settings);
    WriteAll(files / L"state.json", R"({"generatedProfiles": [")" + wt::ProfileGuid("") + R"(", ")" +
                                        wt::ProfileGuid("kept") + R"(", ")" + wt::ProfileGuid("back") + R"("]})");

    // "back" comes back; "fresh" is new to Terminal, which adds its stub itself.
    std::string note;
    REQUIRE(wt::WriteFragment({MakeProfile("kept"), MakeProfile("back"), MakeProfile("fresh")}, &error, &note));
    CHECK(note == "shown again in Windows Terminal: WinSerial: back");

    const auto j = json::parse(ReadAll(files / L"settings.json"));
    const auto &list = j["profiles"]["list"];
    REQUIRE(list.size() == 2);
    CHECK(list[1]["guid"] == wt::ProfileGuid("back"));
    CHECK(list[1]["name"] == "WinSerial: back");
    CHECK(list[1]["source"] == "WinSerial");
    CHECK(ReadAll(files / L"settings.json.winserial.bak") == settings);

    // Nothing enters the fragment: settings.json is not touched again.
    const std::string after = ReadAll(files / L"settings.json");
    REQUIRE(wt::WriteFragment({MakeProfile("kept"), MakeProfile("back"), MakeProfile("fresh")}, &error, &note));
    CHECK(note.empty());
    CHECK(ReadAll(files / L"settings.json") == after);
}

TEST_CASE("WriteFragment renames a stub only when the profile's name changes", "[wt]")
{
    const WtFiles files("wt-rename");

    auto cb2 = MakeProfile("cb2");
    auto fw = MakeProfile("fw");
    std::string error;
    REQUIRE(wt::WriteFragment({cb2, fw}, &error));
    // Terminal's stubs; the user renamed "fw" in Terminal's settings.
    const std::string settings = R"({"profiles": {"list": [)" + Stub(wt::ProfileGuid(""), "WinSerial") + ", " +
                                 Stub(wt::ProfileGuid("cb2"), "WinSerial: cb2") + ", " +
                                 Stub(wt::ProfileGuid("fw"), "Firmware box") + "]}}";
    WriteAll(files / L"settings.json", settings);

    // Saving profiles without a name change keeps the user's name (WinSerial's name no longer
    // always wins).
    fw.port = "COM9";
    std::string note;
    REQUIRE(wt::WriteFragment({cb2, fw}, &error, &note));
    CHECK(note.empty());
    CHECK(ReadAll(files / L"settings.json") == settings);
    CHECK_FALSE(std::filesystem::exists(files / L"settings.json.winserial.bak"));

    cb2.name = "CB2 lab";
    REQUIRE(wt::WriteFragment({cb2, fw}, &error, &note));
    CHECK(note == "renamed in Windows Terminal: WinSerial: CB2 lab");
    auto list = json::parse(ReadAll(files / L"settings.json"))["profiles"]["list"];
    CHECK(list[1]["name"] == "WinSerial: CB2 lab");
    CHECK(list[2]["name"] == "Firmware box"); // the user's name stays: "fw" did not change
    CHECK(ReadAll(files / L"settings.json.winserial.bak") == settings);

    // Nothing changed: settings.json is not touched.
    const std::string after = ReadAll(files / L"settings.json");
    REQUIRE(wt::WriteFragment({cb2, fw}, &error, &note));
    CHECK(note.empty());
    CHECK(ReadAll(files / L"settings.json") == after);

    // No old fragment (--wt-install after --wt-uninstall): every name is set again.
    REQUIRE(wt::RemoveFragment(&error));
    REQUIRE(wt::WriteFragment({cb2, fw}, &error, &note));
    CHECK(note == "renamed in Windows Terminal: WinSerial: fw");
    list = json::parse(ReadAll(files / L"settings.json"))["profiles"]["list"];
    CHECK(list[2]["name"] == "WinSerial: fw");
}

TEST_CASE("WriteFragment and the 1.x cleanup put back the picker's stub once", "[wt]")
{
    const WtFiles files("wt-picker");

    // 1.x's entry is still there; its uninstaller removed the picker's stub, Terminal remembers it.
    const std::string settings = R"({"profiles": {"list": [{"commandline": "C:\\WinSerial\\WinSerial.exe", )"
                                 R"("guid": "{0989c721-3227-4049-bfbf-bb70af979e0c}", "name": "WinSerial"}]}})";
    WriteAll(files / L"settings.json", settings);
    WriteAll(files / L"state.json", R"({"generatedProfiles": [")" + wt::ProfileGuid("") + R"("]})");

    // No old fragment: the picker enters it, so WriteFragment puts its stub back. 1.x's entry has
    // no "source", so its name is left alone.
    std::string error;
    std::string note;
    REQUIRE(wt::WriteFragment({}, &error, &note));
    CHECK(note == "shown again in Windows Terminal: WinSerial");

    const auto cleanup = wt::RemoveLegacyProfilesFromSettings();
    REQUIRE(cleanup.size() == 1);
    CHECK(cleanup[0].error.empty());
    CHECK(cleanup[0].removed == 1);
    CHECK_FALSE(cleanup[0].restoredPicker); // already there
    const auto list = json::parse(ReadAll(files / L"settings.json"))["profiles"]["list"];
    REQUIRE(list.size() == 1);
    CHECK(list[0]["guid"] == wt::ProfileGuid(""));
    CHECK(list[0]["source"] == "WinSerial");
}

TEST_CASE("WriteFragment: a broken settings.json is reported and left as it is", "[wt]")
{
    const WtFiles files("wt-broken");
    WriteAll(files / L"settings.json", "{ \"profiles\": ");
    WriteAll(files / L"state.json", R"({"generatedProfiles": [")" + wt::ProfileGuid("x") + R"("]})");

    std::string error;
    std::string note;
    REQUIRE(wt::WriteFragment({MakeProfile("x")}, &error, &note));
    CHECK(note.find("could not update Windows Terminal's settings") != std::string::npos);
    CHECK(ReadAll(files / L"settings.json") == "{ \"profiles\": ");
    CHECK_FALSE(std::filesystem::exists(files / L"settings.json.winserial.bak"));
    CHECK(std::filesystem::exists(files / L"Fragments" / L"winserial.json"));
}
