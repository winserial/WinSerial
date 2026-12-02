// SPDX-License-Identifier: MIT
#include "wt/LegacyProfile.h"

#include "config/JsonFile.h"
#include "util/Utf8.h"
#include "wt/Fragment.h"
#include "wt/Jsonc.h"
#include "wt/TerminalSettings.h"

#include <algorithm>
#include <utility>

namespace winserial::wt
{
namespace
{

using jsonc::Lower;
using jsonc::Node;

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

} // namespace

LegacyRemoval RemoveLegacyProfiles(std::string_view settingsJson)
{
    LegacyRemoval r;
    const auto root = jsonc::Parse(settingsJson, &r.error);
    if (!root)
        return r;
    r.ok = true;
    r.text = std::string(settingsJson);

    const Node *list = jsonc::ProfileList(*root);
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

std::vector<LegacyCleanup> RemoveLegacyProfilesFromSettings()
{
    std::vector<LegacyCleanup> results;
    const std::string picker = ProfileGuid("");
    for (const auto &path : SettingsPaths())
    {
        LegacyCleanup c;
        c.path = path;
        const auto bytes = jsonc::ReadBytes(path);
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
        if (const auto state = jsonc::ReadBytes(path.parent_path() / L"state.json"))
        {
            if (StateRemembersProfile(*state, picker))
            {
                const StubEdit added = AddFragmentStub(text, picker, "WinSerial");
                if (added.ok && added.added)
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

} // namespace winserial::wt
