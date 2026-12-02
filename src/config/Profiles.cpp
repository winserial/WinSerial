// SPDX-License-Identifier: MIT
#include "config/Profiles.h"

#include "config/JsonFile.h"
#include "serial/Link.h"
#include "util/Paths.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <ctime>
#include <set>

namespace winserial::config
{
namespace
{
using nlohmann::json;

const std::set<std::string> kKnownFields = {"id",         "name",     "port",        "baud",      "dataBits",
                                            "parity",     "stopBits", "flowControl", "localEcho", "enter",
                                            "highlight",  "autoReconnect", "log",
                                            "screenTimestamps", "onConnect", "dtr",
                                            "rts",        "pasteDelayMs"};

std::string StringOr(const json &j, const char *key, const std::string &fallback)
{
    const auto it = j.find(key);
    return it != j.end() && it->is_string() ? it->get<std::string>() : fallback;
}

// "COM5" / "com5" -> "COM5"; empty when it is not a port name.
std::string NormalizePort(const std::string &text)
{
    const int n = serial::PortNumber(text);
    return n == 0 ? std::string() : "COM" + std::to_string(n);
}

std::optional<unsigned> BaudFrom(const json &v)
{
    if (!v.is_number_integer() || v.get<std::int64_t>() <= 0 || v.get<std::int64_t>() > 12000000)
        return std::nullopt;
    return static_cast<unsigned>(v.get<std::int64_t>());
}

// "1", "1.5", "2", or the numbers 1, 1.5, 2
std::optional<serial::StopBits> StopBitsFrom(const json &v)
{
    if (v.is_string())
        return serial::ParseStopBits(v.get<std::string>());
    if (v.is_number())
    {
        const double d = v.get<double>();
        if (d == 1.0)
            return serial::StopBits::One;
        if (d == 1.5)
            return serial::StopBits::OnePointFive;
        if (d == 2.0)
            return serial::StopBits::Two;
    }
    return std::nullopt;
}

// Reads the line settings fields of a profile into `s`. Returns an error message, or empty.
std::string ReadSettings(const json &j, serial::LineSettings &s)
{
    if (j.contains("baud"))
    {
        auto baud = BaudFrom(j["baud"]);
        if (!baud)
            return "\"baud\" must be a number from 1 to 12000000";
        s.baud = *baud;
    }
    if (j.contains("dataBits"))
    {
        const json &v = j["dataBits"];
        if (!v.is_number_integer() || v.get<int>() < 5 || v.get<int>() > 8)
            return "\"dataBits\" must be 5, 6, 7 or 8";
        s.dataBits = v.get<int>();
    }
    if (j.contains("parity"))
    {
        auto p = j["parity"].is_string() ? serial::ParseParity(j["parity"].get<std::string>()) : std::nullopt;
        if (!p)
            return "\"parity\" must be none, odd, even, mark or space";
        s.parity = *p;
    }
    if (j.contains("stopBits"))
    {
        auto sb = StopBitsFrom(j["stopBits"]);
        if (!sb)
            return "\"stopBits\" must be \"1\", \"1.5\" or \"2\"";
        s.stopBits = *sb;
    }
    if (j.contains("flowControl"))
    {
        auto f = j["flowControl"].is_string() ? serial::ParseFlowControl(j["flowControl"].get<std::string>())
                                              : std::nullopt;
        if (!f)
            return "\"flowControl\" must be none, xonxoff or rtscts";
        s.flow = *f;
    }
    if (auto problem = serial::CheckSettings(s))
        return *problem;
    return {};
}

std::string Lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

} // namespace

bool IsValidProfileId(std::string_view id)
{
    if (id.empty() || id.size() > 64 || id.front() == '-')
        return false;
    if (serial::LooksLikePortName(std::string(id)))
        return false;
    return std::all_of(id.begin(), id.end(), [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_' || c == '-';
    });
}

ProfileFile ParseProfiles(std::string_view text)
{
    ProfileFile pf;
    pf.fileFound = true;
    json root;
    try
    {
        root = json::parse(text.begin(), text.end(), nullptr, true, /*ignore_comments=*/true);
    }
    catch (const json::parse_error &e)
    {
        pf.errors.push_back(std::string("not valid JSON: ") + e.what());
        return pf;
    }
    if (!root.is_object() || !root.contains("profiles") || !root["profiles"].is_array())
    {
        pf.errors.push_back("expected { \"profiles\": [ ... ] }");
        return pf;
    }

    std::set<std::string> seen;
    size_t index = 0;
    for (const json &j : root["profiles"])
    {
        const std::string where = "profiles[" + std::to_string(index++) + "]";
        if (!j.is_object())
        {
            pf.errors.push_back(where + ": expected an object");
            continue;
        }
        Profile p;
        p.id = StringOr(j, "id", {});
        const std::string label = where + (p.id.empty() ? "" : " ('" + p.id + "')");
        auto fail = [&](const std::string &message) { pf.errors.push_back(label + ": " + message); };

        if (!IsValidProfileId(p.id))
        {
            fail("\"id\" must be 1-64 letters, digits, '.', '_' or '-', and not a port name");
            continue;
        }
        if (j.contains("name") && !j["name"].is_string())
        {
            fail("\"name\" must be a string");
            continue;
        }
        p.name = StringOr(j, "name", p.id);
        p.port = NormalizePort(StringOr(j, "port", {}));
        if (p.port.empty())
        {
            fail("\"port\" must be a port name, e.g. \"COM5\"");
            continue;
        }
        if (const std::string problem = ReadSettings(j, p.settings); !problem.empty())
        {
            fail(problem);
            continue;
        }
        if (j.contains("localEcho"))
        {
            if (!j["localEcho"].is_boolean())
            {
                fail("\"localEcho\" must be true or false");
                continue;
            }
            p.localEcho = j["localEcho"].get<bool>();
        }
        if (j.contains("autoReconnect"))
        {
            if (!j["autoReconnect"].is_boolean())
            {
                fail("\"autoReconnect\" must be true or false");
                continue;
            }
            p.autoReconnect = j["autoReconnect"].get<bool>();
        }
        if (j.contains("enter"))
        {
            auto e = j["enter"].is_string() ? serial::ParseEnterMode(j["enter"].get<std::string>()) : std::nullopt;
            if (!e)
            {
                fail("\"enter\" must be cr, lf or crlf");
                continue;
            }
            p.enter = *e;
        }
        if (j.contains("highlight"))
        {
            const json &h = j["highlight"];
            if (!h.is_array() || !std::all_of(h.begin(), h.end(), [](const json &v) { return v.is_string(); }))
            {
                fail("\"highlight\" must be an array of rule set names");
                continue;
            }
            for (const json &v : h)
                p.highlight.push_back(v.get<std::string>());
        }
        bool linesOk = true;
        for (auto [key, field] : {std::pair{"dtr", &p.lines.dtr}, std::pair{"rts", &p.lines.rts}})
        {
            if (!j.contains(key))
                continue;
            if (!j[key].is_boolean())
            {
                fail(std::string("\"") + key + "\" must be true or false");
                linesOk = false;
                break;
            }
            *field = j[key].get<bool>();
        }
        if (!linesOk)
            continue;
        if (j.contains("pasteDelayMs"))
        {
            const json &d = j["pasteDelayMs"];
            if (!d.is_number_unsigned() || d.get<unsigned long long>() > serial::kMaxPasteDelayMs)
            {
                fail("\"pasteDelayMs\" must be 0 to " + std::to_string(serial::kMaxPasteDelayMs));
                continue;
            }
            p.pasteDelayMs = d.get<unsigned>();
        }
        if (j.contains("screenTimestamps"))
        {
            if (!j["screenTimestamps"].is_boolean())
            {
                fail("\"screenTimestamps\" must be true or false");
                continue;
            }
            p.screenTimestamps = j["screenTimestamps"].get<bool>();
        }
        if (j.contains("log"))
        {
            const json &l = j["log"];
            const bool okShape = l.is_object() && (!l.contains("enabled") || l["enabled"].is_boolean()) &&
                                 (!l.contains("timestamps") || l["timestamps"].is_boolean());
            if (!okShape)
            {
                fail("\"log\" must be { \"enabled\": true/false, \"timestamps\": true/false }");
                continue;
            }
            p.logEnabled = l.value("enabled", false);
            p.logTimestamps = l.value("timestamps", true);
        }
        if (j.contains("onConnect"))
        {
            const json &c = j["onConnect"];
            const auto isLine = [](const json &v) {
                return v.is_string() && v.get<std::string>().find_first_of("\r\n") == std::string::npos;
            };
            if (!c.is_array() || !std::all_of(c.begin(), c.end(), isLine))
            {
                fail("\"onConnect\" must be an array of commands, one line each");
                continue;
            }
            for (const json &v : c)
                p.onConnect.push_back(v.get<std::string>());
        }
        if (!seen.insert(Lower(p.id)).second)
        {
            fail("duplicate id (ids are not case-sensitive)");
            continue;
        }
        if (p.name.empty())
            p.name = p.id;

        json extra = json::object();
        for (auto it = j.begin(); it != j.end(); ++it)
            if (kKnownFields.count(it.key()) == 0)
                extra[it.key()] = it.value();
        if (!extra.empty())
            p.extraJson = extra.dump();
        pf.profiles.push_back(std::move(p));
    }
    return pf;
}

ProfileFile LoadProfiles(const std::filesystem::path &path)
{
    std::string error;
    const auto text = ReadTextFile(path, &error);
    if (!text)
    {
        // No file yet is fine; a file we cannot read must not be overwritten by a save.
        ProfileFile pf;
        if (!error.empty())
            pf.errors.push_back(error);
        return pf;
    }
    return ParseProfiles(*text);
}

std::string SerializeProfiles(const std::vector<Profile> &profiles, std::string_view previous)
{
    json arr = json::array();
    for (const Profile &p : profiles)
    {
        json j = json::object();
        j["id"] = p.id;
        if (!p.name.empty() && p.name != p.id)
            j["name"] = p.name;
        j["port"] = p.port;
        j["baud"] = p.settings.baud;
        j["dataBits"] = p.settings.dataBits;
        j["parity"] = serial::ToString(p.settings.parity);
        j["stopBits"] = serial::ToString(p.settings.stopBits);
        j["flowControl"] = serial::ToString(p.settings.flow);
        if (p.localEcho)
            j["localEcho"] = true;
        if (p.enter != serial::EnterMode::Cr)
            j["enter"] = serial::ToString(p.enter);
        if (!p.autoReconnect)
            j["autoReconnect"] = false;
        if (!p.lines.dtr)
            j["dtr"] = false;
        if (!p.lines.rts)
            j["rts"] = false;
        if (p.pasteDelayMs > 0)
            j["pasteDelayMs"] = p.pasteDelayMs;
        if (!p.highlight.empty())
            j["highlight"] = p.highlight;
        if (p.logEnabled || !p.logTimestamps)
            j["log"] = {{"enabled", p.logEnabled}, {"timestamps", p.logTimestamps}};
        if (p.screenTimestamps)
            j["screenTimestamps"] = true;
        if (!p.onConnect.empty())
            j["onConnect"] = p.onConnect;
        if (!p.extraJson.empty())
        {
            const json extra = json::parse(p.extraJson, nullptr, false);
            if (extra.is_object())
                for (auto it = extra.begin(); it != extra.end(); ++it)
                    j[it.key()] = it.value();
        }
        arr.push_back(std::move(j));
    }
    json root = json::object();
    if (!previous.empty())
    {
        const json old = json::parse(previous.begin(), previous.end(), nullptr, false, true);
        if (old.is_object())
            for (auto it = old.begin(); it != old.end(); ++it)
                if (it.key() != "version" && it.key() != "profiles")
                    root[it.key()] = it.value();
    }
    root["version"] = 1;
    root["profiles"] = std::move(arr);
    return root.dump(2) + "\n";
}

bool SaveProfiles(const std::filesystem::path &path, const std::vector<Profile> &profiles, std::string *error)
{
    std::string ignored;
    const auto previous = ReadTextFile(path, &ignored);
    return WriteTextFileAtomic(path, SerializeProfiles(profiles, previous ? *previous : std::string()), error);
}

bool SameProfileId(std::string_view a, std::string_view b)
{
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
           });
}

const Profile *FindProfile(const std::vector<Profile> &profiles, std::string_view id)
{
    for (const Profile &p : profiles)
        if (SameProfileId(p.id, id))
            return &p;
    return nullptr;
}

Profile *FindProfile(std::vector<Profile> &profiles, std::string_view id)
{
    for (Profile &p : profiles)
        if (SameProfileId(p.id, id))
            return &p;
    return nullptr;
}

std::filesystem::path ProfilesPath()
{
    return util::ConfigDir() / L"profiles.json";
}

// ---- history ----

std::vector<RecentEntry> ParseHistory(std::string_view text)
{
    std::vector<RecentEntry> out;
    const json root = json::parse(text.begin(), text.end(), nullptr, false, true);
    if (!root.is_object() || !root.contains("recent") || !root["recent"].is_array())
        return out; // a broken history file is not worth an error: start fresh
    for (const json &j : root["recent"])
    {
        if (!j.is_object())
            continue;
        RecentEntry e;
        e.port = NormalizePort(StringOr(j, "port", {}));
        if (e.port.empty())
            continue;
        // Fields of the wrong type or with bad values are left at their defaults.
        if (auto it = j.find("baud"); it != j.end())
            e.settings.baud = BaudFrom(*it).value_or(e.settings.baud);
        serial::LineSettings framed = e.settings;
        if (serial::ParseFrame(StringOr(j, "frame", "8N1"), framed) && !serial::CheckSettings(framed))
            e.settings = framed;
        e.settings.flow = serial::ParseFlowControl(StringOr(j, "flowControl", "none")).value_or(serial::FlowControl::None);
        if (auto it = j.find("localEcho"); it != j.end() && it->is_boolean())
            e.localEcho = it->get<bool>();
        e.profileId = StringOr(j, "profileId", {});
        e.lastConnected = StringOr(j, "lastConnected", {});
        out.push_back(std::move(e));
        if (out.size() == kMaxRecent)
            break;
    }
    return out;
}

std::vector<RecentEntry> LoadHistory(const std::filesystem::path &path)
{
    const auto text = ReadTextFile(path);
    return text ? ParseHistory(*text) : std::vector<RecentEntry>{};
}

std::string SerializeHistory(const std::vector<RecentEntry> &recent)
{
    json arr = json::array();
    for (const RecentEntry &e : recent)
    {
        json j = {{"port", e.port}, {"baud", e.settings.baud}, {"frame", serial::FormatFrame(e.settings)}};
        if (e.settings.flow != serial::FlowControl::None)
            j["flowControl"] = serial::ToString(e.settings.flow);
        if (e.localEcho)
            j["localEcho"] = true;
        if (!e.profileId.empty())
            j["profileId"] = e.profileId;
        if (!e.lastConnected.empty())
            j["lastConnected"] = e.lastConnected;
        arr.push_back(std::move(j));
    }
    return json{{"version", 1}, {"recent", std::move(arr)}}.dump(2) + "\n";
}

bool SaveHistory(const std::filesystem::path &path, const std::vector<RecentEntry> &recent, std::string *error)
{
    return WriteTextFileAtomic(path, SerializeHistory(recent), error);
}

void RecordRecent(std::vector<RecentEntry> &recent, RecentEntry entry)
{
    auto same = [&entry](const RecentEntry &e) {
        if (!entry.profileId.empty() || !e.profileId.empty())
            return SameProfileId(e.profileId, entry.profileId);
        return e.port == entry.port;
    };
    recent.erase(std::remove_if(recent.begin(), recent.end(), same), recent.end());
    recent.insert(recent.begin(), std::move(entry));
    if (recent.size() > kMaxRecent)
        recent.resize(kMaxRecent);
}

std::string NowUtcIso()
{
    const std::time_t now = std::time(nullptr);
    std::tm utc{};
    gmtime_s(&utc, &now);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &utc);
    return buf;
}

std::filesystem::path HistoryPath()
{
    return util::ConfigDir() / L"history.json";
}

} // namespace winserial::config
