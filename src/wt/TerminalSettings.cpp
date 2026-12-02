// SPDX-License-Identifier: MIT
#include "wt/TerminalSettings.h"

#include "config/JsonFile.h"
#include "util/Utf8.h"
#include "wt/Jsonc.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <utility>

namespace winserial::wt
{

using jsonc::JsonString;
using jsonc::Lower;
using jsonc::Node;

StubEdit AddFragmentStub(std::string_view settingsJson, std::string_view guid, std::string_view name)
{
    StubEdit r;
    const auto root = jsonc::Parse(settingsJson, &r.error);
    if (!root)
        return r;
    r.ok = true;
    r.text = std::string(settingsJson);
    const Node *list = jsonc::ProfileList(*root);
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
        const size_t nlBefore = t.find_last_of('\n', last.begin);
        const size_t lineStart = nlBefore == std::string_view::npos ? 0 : nlBefore + 1;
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
    r.added = true;
    return r;
}

StubRename RenameFragmentStubs(std::string_view settingsJson, const std::vector<FragmentEntry> &entries)
{
    StubRename r;
    const auto root = jsonc::Parse(settingsJson, &r.error);
    if (!root)
        return r;
    r.ok = true;
    r.text = std::string(settingsJson);
    const Node *list = jsonc::ProfileList(*root);
    if (!list)
        return r;

    // Name strings to replace, in file order; replaced from the end so earlier offsets stay valid.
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
        for (const auto &e : entries)
        {
            if (Lower(e.guid) == g)
            {
                if (name->string != e.name)
                {
                    edits.emplace_back(name, &e.name);
                    r.renamed.push_back(e.name);
                }
                break;
            }
        }
    }
    for (auto it = edits.rbegin(); it != edits.rend(); ++it)
        r.text.replace(it->first->begin, it->first->end - it->first->begin, JsonString(*it->second));
    return r;
}

bool StateRemembersProfile(std::string_view stateJson, std::string_view guid)
{
    const auto root = jsonc::Parse(stateJson);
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

std::vector<FragmentEntry> FragmentEntries(std::string_view fragmentJson)
{
    std::vector<FragmentEntry> out;
    const auto j = nlohmann::json::parse(fragmentJson, nullptr, false);
    if (!j.is_object() || !j.contains("profiles") || !j["profiles"].is_array())
        return out;
    for (const auto &p : j["profiles"])
    {
        if (!p.is_object() || !p.contains("guid") || !p["guid"].is_string())
            continue;
        FragmentEntry e;
        e.guid = p["guid"].get<std::string>();
        if (p.contains("name") && p["name"].is_string())
            e.name = p["name"].get<std::string>();
        out.push_back(std::move(e));
    }
    return out;
}

std::vector<FragmentEntry> NewEntries(const std::vector<FragmentEntry> &before, const std::vector<FragmentEntry> &now)
{
    std::vector<FragmentEntry> out;
    for (const auto &e : now)
    {
        const std::string g = Lower(e.guid);
        const bool known =
            std::any_of(before.begin(), before.end(), [&](const FragmentEntry &b) { return Lower(b.guid) == g; });
        if (!known)
            out.push_back(e);
    }
    return out;
}

std::vector<FragmentEntry> RenamedEntries(const std::vector<FragmentEntry> &before,
                                          const std::vector<FragmentEntry> &now)
{
    std::vector<FragmentEntry> out;
    for (const auto &e : now)
    {
        const std::string g = Lower(e.guid);
        const auto old =
            std::find_if(before.begin(), before.end(), [&](const FragmentEntry &b) { return Lower(b.guid) == g; });
        if (old != before.end() && old->name != e.name)
            out.push_back(e);
    }
    return out;
}

std::vector<std::filesystem::path> SettingsPaths()
{
    std::vector<std::filesystem::path> out;
    const std::wstring custom = jsonc::GetEnv(L"WINSERIAL_WT_SETTINGS");
    if (!custom.empty())
    {
        out.emplace_back(custom);
        return out;
    }
    const std::filesystem::path local = jsonc::GetEnv(L"LOCALAPPDATA");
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

namespace
{

void AddUnique(std::vector<std::string> &to, std::vector<std::string> &from)
{
    for (auto &name : from)
    {
        if (std::find(to.begin(), to.end(), name) == to.end())
            to.push_back(std::move(name));
    }
}

} // namespace

StubUpdate UpdateTerminalStubs(const std::vector<FragmentEntry> &added, const std::vector<FragmentEntry> &renamed)
{
    StubUpdate result;
    if (added.empty() && renamed.empty())
        return result;
    auto addError = [&](const std::filesystem::path &path, const std::string &what) {
        if (!result.error.empty())
            result.error += "; ";
        result.error += util::WideToUtf8(path.wstring()) + ": " + what;
    };
    for (const auto &path : SettingsPaths())
    {
        const auto bytes = jsonc::ReadBytes(path);
        if (!bytes)
        {
            std::error_code ec;
            if (std::filesystem::exists(path, ec))
                addError(path, "cannot read the file");
            continue; // no Terminal settings yet: Terminal writes its stubs with the current names
        }

        // Names first: a stub put back below already has the new name.
        const StubRename rename = RenameFragmentStubs(*bytes, renamed);
        if (!rename.ok)
        {
            // Terminal itself would not load such a file; report it, change nothing.
            addError(path, rename.error + "; it was not changed");
            continue;
        }
        std::string text = rename.text;
        std::vector<std::string> renamedHere = rename.renamed;

        std::vector<std::string> restoredHere;
        if (!added.empty())
        {
            if (const auto state = jsonc::ReadBytes(path.parent_path() / L"state.json"))
            {
                for (const auto &e : added)
                {
                    if (!StateRemembersProfile(*state, e.guid))
                        continue; // new to Terminal: it adds the stub itself
                    const StubEdit edit = AddFragmentStub(text, e.guid, e.name);
                    if (edit.added)
                    {
                        text = edit.text;
                        restoredHere.push_back(e.name);
                    }
                }
            }
        }
        if (renamedHere.empty() && restoredHere.empty())
            continue;

        std::filesystem::path backup = path;
        backup += L".winserial.bak";
        std::string error;
        if (!config::WriteTextFileAtomic(backup, *bytes, &error))
            addError(path, "cannot write the backup " + util::WideToUtf8(backup.wstring()) + ": " + error +
                               "; it was not changed");
        else if (!config::WriteTextFileAtomic(path, text, &error))
            addError(path, error);
        else
        {
            AddUnique(result.restored, restoredHere);
            AddUnique(result.renamed, renamedHere);
        }
    }
    return result;
}

} // namespace winserial::wt
