// SPDX-License-Identifier: MIT
#include "wt/LegacyProfile.h"

#include "config/JsonFile.h"
#include "util/Utf8.h"
#include "wt/Fragment.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <optional>
#include <sstream>
#include <utility>

namespace winserial::wt
{
namespace
{

// A value in a JSONC text: its byte range and, for objects and arrays, its members.
struct Node
{
    enum class Kind
    {
        Object,
        Array,
        String,
        Other, // number, true, false, null
    };
    Kind kind = Kind::Other;
    size_t begin = 0;
    size_t end = 0;     // one past the last byte
    std::string string; // decoded, for strings
    std::vector<std::pair<std::string, Node>> members; // objects
    std::vector<Node> items;                           // arrays

    const Node *Member(std::string_view key) const
    {
        for (const auto &m : members)
        {
            if (m.first == key)
                return &m.second;
        }
        return nullptr;
    }
};

// Windows Terminal's settings.json dialect: JSON plus // and /* */ comments and trailing commas.
class Parser
{
public:
    explicit Parser(std::string_view text) : t_(text) {}

    std::optional<Node> ParseDocument()
    {
        if (t_.substr(0, 3) == "\xEF\xBB\xBF")
            p_ = 3; // UTF-8 BOM
        Node root;
        if (!Value(root, 0))
            return std::nullopt;
        SkipSpace();
        if (p_ != t_.size())
            return Fail("unexpected text after the end");
        return root;
    }

    const std::string &Error() const
    {
        return error_;
    }

private:
    std::nullopt_t Fail(const std::string &what)
    {
        if (error_.empty())
            error_ = what + " at byte " + std::to_string(p_);
        return std::nullopt;
    }

    bool Bad(const std::string &what)
    {
        Fail(what);
        return false;
    }

    void SkipSpace()
    {
        while (p_ < t_.size())
        {
            const char c = t_[p_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
                ++p_;
            else if (c == '/' && p_ + 1 < t_.size() && t_[p_ + 1] == '/')
            {
                while (p_ < t_.size() && t_[p_] != '\n')
                    ++p_;
            }
            else if (c == '/' && p_ + 1 < t_.size() && t_[p_ + 1] == '*')
            {
                const size_t close = t_.find("*/", p_ + 2);
                p_ = close == std::string_view::npos ? t_.size() : close + 2;
            }
            else
                break;
        }
    }

    static void AppendUtf8(std::string &out, unsigned cp)
    {
        if (cp < 0x80)
            out += static_cast<char>(cp);
        else if (cp < 0x800)
        {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
        else
        {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }

    bool String(std::string &out)
    {
        ++p_; // opening quote
        while (p_ < t_.size())
        {
            const char c = t_[p_++];
            if (c == '"')
                return true;
            if (c != '\\')
            {
                out += c;
                continue;
            }
            if (p_ >= t_.size())
                break;
            const char e = t_[p_++];
            switch (e)
            {
            case 'n': out += '\n'; break;
            case 't': out += '\t'; break;
            case 'r': out += '\r'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'u':
            {
                if (p_ + 4 > t_.size())
                    return false;
                unsigned cp = 0;
                for (int i = 0; i < 4; ++i)
                {
                    const char h = t_[p_++];
                    if (!std::isxdigit(static_cast<unsigned char>(h)))
                        return false;
                    cp = cp * 16 + static_cast<unsigned>(std::isdigit(static_cast<unsigned char>(h))
                                                             ? h - '0'
                                                             : std::tolower(static_cast<unsigned char>(h)) - 'a' + 10);
                }
                AppendUtf8(out, cp); // surrogate pairs are not needed for the keys and paths we compare
                break;
            }
            default: out += e; break; // \" \\ \/
            }
        }
        return false;
    }

    bool Value(Node &node, int depth)
    {
        if (depth > 64)
            return Bad("nested too deeply");
        SkipSpace();
        if (p_ >= t_.size())
            return Bad("unexpected end");
        node.begin = p_;
        const char c = t_[p_];
        if (c == '{')
        {
            node.kind = Node::Kind::Object;
            ++p_;
            for (;;)
            {
                SkipSpace();
                if (p_ < t_.size() && t_[p_] == '}')
                {
                    ++p_;
                    break;
                }
                if (p_ >= t_.size() || t_[p_] != '"')
                    return Bad("expected a key");
                std::string key;
                if (!String(key))
                    return Bad("bad string");
                SkipSpace();
                if (p_ >= t_.size() || t_[p_] != ':')
                    return Bad("expected ':'");
                ++p_;
                Node child;
                if (!Value(child, depth + 1))
                    return false;
                node.members.emplace_back(std::move(key), std::move(child));
                SkipSpace();
                if (p_ < t_.size() && t_[p_] == ',')
                    ++p_; // a trailing comma is allowed
                else if (p_ < t_.size() && t_[p_] == '}')
                    continue;
                else
                    return Bad("expected ',' or '}'");
            }
        }
        else if (c == '[')
        {
            node.kind = Node::Kind::Array;
            ++p_;
            for (;;)
            {
                SkipSpace();
                if (p_ < t_.size() && t_[p_] == ']')
                {
                    ++p_;
                    break;
                }
                Node child;
                if (!Value(child, depth + 1))
                    return false;
                node.items.push_back(std::move(child));
                SkipSpace();
                if (p_ < t_.size() && t_[p_] == ',')
                    ++p_;
                else if (p_ < t_.size() && t_[p_] == ']')
                    continue;
                else
                    return Bad("expected ',' or ']'");
            }
        }
        else if (c == '"')
        {
            node.kind = Node::Kind::String;
            if (!String(node.string))
                return Bad("bad string");
        }
        else
        {
            // number, true, false, null: up to the next delimiter
            while (p_ < t_.size() && std::string_view(",]} \t\r\n/").find(t_[p_]) == std::string_view::npos)
                ++p_;
            if (p_ == node.begin)
                return Bad("unexpected character");
        }
        node.end = p_;
        return true;
    }

    std::string_view t_;
    size_t p_ = 0;
    std::string error_;
};

std::string Lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// "C:\Program Files\WinSerial\WinSerial.exe", quoted or not, without arguments.
bool RunsWinSerialExe(std::string commandline)
{
    const auto first = commandline.find_first_not_of(" \t");
    if (first == std::string::npos)
        return false;
    commandline = commandline.substr(first);
    std::string exe;
    if (commandline[0] == '"')
    {
        const auto close = commandline.find('"', 1);
        if (close == std::string::npos)
            return false;
        exe = commandline.substr(1, close - 1);
    }
    else
    {
        const auto last = commandline.find_last_not_of(" \t");
        exe = commandline.substr(0, last + 1); // 1.x wrote the path unquoted, spaces included
    }
    exe = Lower(exe);
    const std::string name = "winserial.exe";
    if (exe.size() < name.size() || exe.compare(exe.size() - name.size(), name.size(), name) != 0)
        return false;
    const size_t before = exe.size() - name.size();
    return before == 0 || exe[before - 1] == '\\' || exe[before - 1] == '/';
}

bool IsLegacyProfile(const Node &item)
{
    if (item.kind != Node::Kind::Object)
        return false;
    const Node *name = item.Member("name");
    const Node *cmd = item.Member("commandline");
    return name && cmd && name->kind == Node::Kind::String && cmd->kind == Node::Kind::String &&
           name->string == "WinSerial" && RunsWinSerialExe(cmd->string);
}

std::wstring GetEnv(const wchar_t *name)
{
    const DWORD n = ::GetEnvironmentVariableW(name, nullptr, 0);
    if (n <= 1)
        return {};
    std::wstring v(n, L'\0');
    v.resize(::GetEnvironmentVariableW(name, v.data(), n));
    return v;
}

// "profiles"."list", or the older "profiles" array; nullptr if there is none.
const Node *ProfileList(const Node &root)
{
    if (root.kind != Node::Kind::Object)
        return nullptr;
    const Node *profiles = root.Member("profiles");
    if (!profiles)
        return nullptr;
    const Node *list = profiles->kind == Node::Kind::Array ? profiles : profiles->Member("list");
    return list && list->kind == Node::Kind::Array ? list : nullptr;
}

std::string JsonString(std::string_view s)
{
    std::string out = "\"";
    for (char c : s)
    {
        if (static_cast<unsigned char>(c) < 0x20)
        {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
            out += buf;
            continue;
        }
        if (c == '"' || c == '\\')
            out += '\\';
        out += c;
    }
    return out + "\"";
}

std::optional<std::string> ReadBytes(const std::filesystem::path &path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return std::nullopt;
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

} // namespace

LegacyRemoval RemoveLegacyProfiles(std::string_view settingsJson)
{
    LegacyRemoval r;
    Parser parser(settingsJson);
    const auto root = parser.ParseDocument();
    if (!root)
    {
        r.error = "not valid JSON (" + parser.Error() + ")";
        return r;
    }
    r.ok = true;
    r.text = std::string(settingsJson);

    const Node *list = ProfileList(*root);
    if (!list)
        return r;

    // Byte ranges to cut, from the end so earlier offsets stay valid. An item is cut together with
    // the separator that follows it (up to the next item); the last one with the separator before it,
    // so the indentation and the commas of the rest stay as they were.
    const auto &items = list->items;
    std::vector<std::pair<size_t, size_t>> cuts;
    std::vector<bool> drop(items.size());
    for (size_t i = 0; i < items.size(); ++i)
        drop[i] = IsLegacyProfile(items[i]);
    for (size_t i = 0; i < items.size(); ++i)
    {
        if (!drop[i])
            continue;
        size_t next = i + 1;
        while (next < items.size() && drop[next])
            ++next;
        if (next < items.size())
            cuts.emplace_back(items[i].begin, items[next].begin);
        else
        {
            // Last kept item before this one (or the array start): cut from its end.
            // With nothing kept, empty the array up to its ']' (drops a trailing comma too).
            size_t prev = i;
            while (prev > 0 && drop[prev - 1])
                --prev;
            if (prev > 0)
                cuts.emplace_back(items[prev - 1].end, items.back().end);
            else
                cuts.emplace_back(items[i].begin, list->end - 1);
            r.removed += static_cast<int>(items.size() - i);
            break;
        }
        r.removed += static_cast<int>(next - i);
        i = next - 1;
    }
    std::sort(cuts.begin(), cuts.end());
    for (auto it = cuts.rbegin(); it != cuts.rend(); ++it)
        r.text.erase(it->first, it->second - it->first);
    return r;
}

LegacyRemoval AddFragmentStub(std::string_view settingsJson, std::string_view guid, std::string_view name)
{
    LegacyRemoval r;
    Parser parser(settingsJson);
    const auto root = parser.ParseDocument();
    if (!root)
    {
        r.error = "not valid JSON (" + parser.Error() + ")";
        return r;
    }
    r.ok = true;
    r.text = std::string(settingsJson);
    const Node *list = ProfileList(*root);
    if (!list)
        return r; // no profile list to add to: leave the file alone
    const std::string wanted = Lower(std::string(guid));
    for (const auto &item : list->items)
    {
        if (item.kind != Node::Kind::Object)
            continue;
        const Node *g = item.Member("guid");
        if (g && g->kind == Node::Kind::String && Lower(g->string) == wanted)
            return r; // already there (maybe hidden by the user: keep it as it is)
    }

    // The same object Windows Terminal writes for a fragment profile.
    const std::string fields[] = {"\"guid\": " + JsonString(guid), "\"hidden\": false",
                                  "\"name\": " + JsonString(name), "\"source\": \"WinSerial\""};
    std::string stub;
    if (list->items.empty())
    {
        stub = "{";
        for (size_t i = 0; i < std::size(fields); ++i)
            stub += (i ? ", " : " ") + fields[i];
        r.text.insert(list->begin + 1, " " + stub + " } ");
    }
    else
    {
        // After the last item, with its indentation and the file's line ends.
        const Node &last = list->items.back();
        const std::string_view t = settingsJson;
        const size_t lineStart = t.find_last_of('\n', last.begin) == std::string_view::npos
                                     ? 0
                                     : t.find_last_of('\n', last.begin) + 1;
        std::string indent(t.substr(lineStart, last.begin - lineStart));
        if (indent.find_first_not_of(" \t") != std::string::npos)
            indent = "    ";
        const std::string nl = t.find("\r\n") != std::string_view::npos ? "\r\n" : "\n";
        stub = "," + nl + indent + "{";
        for (size_t i = 0; i < std::size(fields); ++i)
            stub += nl + indent + "    " + fields[i] + (i + 1 < std::size(fields) ? "," : "");
        stub += nl + indent + "}";
        r.text.insert(last.end, stub);
    }
    r.removed = 1; // one change
    return r;
}

LegacyRemoval SyncStubNames(std::string_view settingsJson,
                            const std::vector<std::pair<std::string, std::string>> &names)
{
    LegacyRemoval r;
    Parser parser(settingsJson);
    const auto root = parser.ParseDocument();
    if (!root)
    {
        r.error = "not valid JSON (" + parser.Error() + ")";
        return r;
    }
    r.ok = true;
    r.text = std::string(settingsJson);
    const Node *list = ProfileList(*root);
    if (!list)
        return r;

    // Byte ranges of the name strings to replace, in file order.
    std::vector<std::pair<const Node *, const std::string *>> edits;
    for (const auto &item : list->items)
    {
        if (item.kind != Node::Kind::Object)
            continue;
        const Node *source = item.Member("source");
        const Node *guid = item.Member("guid");
        const Node *name = item.Member("name");
        if (!source || source->kind != Node::Kind::String || source->string != "WinSerial" || !guid ||
            guid->kind != Node::Kind::String || !name || name->kind != Node::Kind::String)
            continue;
        const std::string g = Lower(guid->string);
        for (const auto &[wantedGuid, wantedName] : names)
        {
            if (Lower(wantedGuid) == g)
            {
                if (name->string != wantedName)
                    edits.emplace_back(name, &wantedName);
                break;
            }
        }
    }
    for (auto it = edits.rbegin(); it != edits.rend(); ++it)
        r.text.replace(it->first->begin, it->first->end - it->first->begin, JsonString(*it->second));
    r.removed = static_cast<int>(edits.size());
    return r;
}

bool StateRemembersProfile(std::string_view stateJson, std::string_view guid)
{
    Parser parser(stateJson);
    const auto root = parser.ParseDocument();
    if (!root || root->kind != Node::Kind::Object)
        return false;
    const Node *generated = root->Member("generatedProfiles");
    if (!generated || generated->kind != Node::Kind::Array)
        return false;
    const std::string wanted = Lower(std::string(guid));
    for (const auto &g : generated->items)
    {
        if (g.kind == Node::Kind::String && Lower(g.string) == wanted)
            return true;
    }
    return false;
}

std::vector<std::filesystem::path> SettingsPaths()
{
    std::vector<std::filesystem::path> out;
    const std::wstring custom = GetEnv(L"WINSERIAL_WT_SETTINGS");
    if (!custom.empty())
    {
        out.emplace_back(custom);
        return out;
    }
    const std::filesystem::path local = GetEnv(L"LOCALAPPDATA");
    if (local.empty())
        return out;
    const std::filesystem::path candidates[] = {
        local / L"Packages" / L"Microsoft.WindowsTerminal_8wekyb3d8bbwe" / L"LocalState" / L"settings.json",
        local / L"Packages" / L"Microsoft.WindowsTerminalPreview_8wekyb3d8bbwe" / L"LocalState" / L"settings.json",
        local / L"Microsoft" / L"Windows Terminal" / L"settings.json", // unpackaged (portable, winget zip)
    };
    for (const auto &p : candidates)
    {
        std::error_code ec;
        if (std::filesystem::is_regular_file(p, ec))
            out.push_back(p);
    }
    return out;
}

std::vector<LegacyCleanup> RemoveLegacyProfilesFromSettings()
{
    std::vector<LegacyCleanup> results;
    const std::string picker = ProfileGuid("");
    for (const auto &path : SettingsPaths())
    {
        LegacyCleanup c;
        c.path = path;
        const auto bytes = ReadBytes(path);
        if (!bytes)
        {
            std::error_code ec;
            if (std::filesystem::exists(path, ec))
                c.error = "cannot read the file";
            else
                continue; // %WINSERIAL_WT_SETTINGS% pointing to nothing: nothing to clean
            results.push_back(c);
            continue;
        }
        const LegacyRemoval r = RemoveLegacyProfiles(*bytes);
        if (!r.ok)
        {
            c.error = r.error + "; it was not changed";
            results.push_back(c);
            continue;
        }
        std::string text = r.text;

        // 1.x's uninstaller removes every "WinSerial" entry, also the stub Windows Terminal keeps
        // for 2.x's picker. Terminal then takes the picker as deleted by the user (its GUID stays in
        // state.json) and hides it for good: put the stub back.
        bool restore = false;
        if (const auto state = ReadBytes(path.parent_path() / L"state.json"))
        {
            if (StateRemembersProfile(*state, picker))
            {
                const LegacyRemoval added = AddFragmentStub(text, picker, "WinSerial");
                if (added.ok && added.removed > 0)
                {
                    text = added.text;
                    restore = true;
                }
            }
        }
        if (r.removed == 0 && !restore)
            continue;
        c.backup = path;
        c.backup += L".winserial-1x.bak";
        std::string error;
        if (!config::WriteTextFileAtomic(c.backup, *bytes, &error))
            c.error = "cannot write the backup " + util::WideToUtf8(c.backup.wstring()) + ": " + error +
                      "; the file was not changed";
        else if (!config::WriteTextFileAtomic(path, text, &error))
            c.error = error;
        else
        {
            c.removed = r.removed;
            c.restoredPicker = restore;
        }
        results.push_back(c);
    }
    return results;
}

std::vector<StubSync> SyncStubNamesInSettings(const std::vector<config::Profile> &profiles)
{
    std::vector<std::pair<std::string, std::string>> names;
    names.emplace_back(ProfileGuid(""), "WinSerial");
    for (const auto &p : profiles)
        names.emplace_back(ProfileGuid(p.id), EntryName(p));

    std::vector<StubSync> results;
    for (const auto &path : SettingsPaths())
    {
        const auto bytes = ReadBytes(path);
        if (!bytes)
            continue; // no Terminal settings yet: Terminal writes its stubs with the new names
        StubSync s;
        s.path = path;
        const LegacyRemoval r = SyncStubNames(*bytes, names);
        if (!r.ok)
        {
            // Terminal itself would not load such a file; report it, change nothing.
            s.error = r.error + "; it was not changed";
            results.push_back(s);
            continue;
        }
        if (r.removed == 0)
            continue;
        s.backup = path;
        s.backup += L".winserial.bak";
        std::string error;
        if (!config::WriteTextFileAtomic(s.backup, *bytes, &error))
            s.error = "cannot write the backup " + util::WideToUtf8(s.backup.wstring()) + ": " + error +
                      "; the file was not changed";
        else if (!config::WriteTextFileAtomic(path, r.text, &error))
            s.error = error;
        else
            s.renamed = r.removed;
        results.push_back(s);
    }
    return results;
}

} // namespace winserial::wt
