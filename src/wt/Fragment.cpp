// SPDX-License-Identifier: MIT
#include "wt/Fragment.h"

#include "config/JsonFile.h"
#include "util/Utf8.h"
#include "wt/TerminalSettings.h"

#include <windows.h>

#include <bcrypt.h>

#include <boost/system/error_code.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>

#pragma comment(lib, "bcrypt.lib")

namespace winserial::wt
{
namespace
{
using nlohmann::json;

// WinSerial's UUID namespace (random, fixed forever: changing it would duplicate everyone's WT profiles).
constexpr std::array<unsigned char, 16> kNamespace = {0xe3, 0x5e, 0x70, 0x4d, 0x17, 0x32, 0x2c, 0x4b,
                                                      0xb0, 0xca, 0x73, 0xc9, 0x74, 0x6c, 0x8c, 0xf1};

std::array<unsigned char, 20> Sha1(const std::string &data)
{
    std::array<unsigned char, 20> out{};
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCRYPT_SUCCESS(::BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA1_ALGORITHM, nullptr, 0)))
    {
        ::BCryptHash(alg, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<char *>(data.data())),
                     static_cast<ULONG>(data.size()), out.data(), static_cast<ULONG>(out.size()));
        ::BCryptCloseAlgorithmProvider(alg, 0);
    }
    return out;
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

std::string Lower(std::string_view s)
{
    std::string out(s);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

// "#2d7d46" from the profile's "wtTab": { "color": ... }, if any.
std::string TabColor(const config::Profile &p)
{
    if (p.extraJson.empty())
        return {};
    const json extra = json::parse(p.extraJson, nullptr, false);
    if (!extra.is_object() || !extra.contains("wtTab") || !extra["wtTab"].is_object())
        return {};
    const json &tab = extra["wtTab"];
    if (!tab.contains("color") || !tab["color"].is_string())
        return {};
    const std::string c = tab["color"].get<std::string>();
    const bool ok = c.size() == 7 && c[0] == '#' &&
                    std::all_of(c.begin() + 1, c.end(), [](unsigned char ch) { return std::isxdigit(ch); });
    return ok ? c : std::string();
}

} // namespace

std::string GuidV5(std::string_view name)
{
    std::string data(reinterpret_cast<const char *>(kNamespace.data()), kNamespace.size());
    data.append(name);
    auto h = Sha1(data);
    h[6] = static_cast<unsigned char>((h[6] & 0x0F) | 0x50); // version 5
    h[8] = static_cast<unsigned char>((h[8] & 0x3F) | 0x80); // RFC 4122 variant
    char buf[40];
    std::snprintf(buf, sizeof(buf), "{%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x}", h[0],
                  h[1], h[2], h[3], h[4], h[5], h[6], h[7], h[8], h[9], h[10], h[11], h[12], h[13], h[14], h[15]);
    return buf;
}

std::string ProfileGuid(std::string_view profileId)
{
    return GuidV5(profileId.empty() ? std::string("winserial:picker") : "winserial:profile:" + Lower(profileId));
}

std::filesystem::path FragmentDir()
{
    const std::wstring custom = GetEnv(L"WINSERIAL_WT_FRAGMENTS_DIR");
    if (!custom.empty())
        return std::filesystem::path(custom);
    return std::filesystem::path(GetEnv(L"LOCALAPPDATA")) / L"Microsoft" / L"Windows Terminal" / L"Fragments" /
           L"WinSerial";
}

std::filesystem::path FragmentPath()
{
    return FragmentDir() / L"winserial.json";
}

std::string EntryName(const config::Profile &profile)
{
    return "WinSerial: " + (profile.name.empty() ? profile.id : profile.name);
}

std::string BuildFragment(const std::vector<config::Profile> &profiles, const std::filesystem::path &exePath)
{
    const std::string exe = util::WideToUtf8(exePath.wstring());
    const std::string quoted = "\"" + exe + "\"";

    json list = json::array();
    list.push_back({{"guid", ProfileGuid("")},
                    {"name", "WinSerial"},
                    {"commandline", quoted},
                    {"icon", exe},
                    {"hidden", false}});
    for (const auto &p : profiles)
    {
        json wtp = {{"guid", ProfileGuid(p.id)},
                    {"name", EntryName(p)},
                    {"commandline", quoted + " " + p.id}, // ids contain no spaces or quotes
                    {"icon", exe},
                    {"hidden", false}};
        if (const std::string color = TabColor(p); !color.empty())
            wtp["tabColor"] = color;
        list.push_back(std::move(wtp));
    }
    return json{{"profiles", std::move(list)}}.dump(2) + "\n";
}

std::filesystem::path CurrentExePath()
{
    std::wstring buf(MAX_PATH, L'\0');
    for (;;)
    {
        const DWORD n = ::GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (n < buf.size())
        {
            buf.resize(n);
            return std::filesystem::path(buf);
        }
        buf.resize(buf.size() * 2);
    }
}

bool WriteFragment(const std::vector<config::Profile> &profiles, std::string *error, std::string *note)
{
    if (note)
        note->clear();

    // Entries already in the fragment: Terminal knows them. A missing stub for one of those is a
    // deletion by the user, and a stub name that differs is a name the user gave: both are kept.
    std::vector<FragmentEntry> before;
    if (const auto old = config::ReadTextFile(FragmentPath()))
        before = FragmentEntries(*old);

    const std::string text = BuildFragment(profiles, CurrentExePath());
    if (!config::WriteTextFileAtomic(FragmentPath(), text, error))
        return false;

    // After the fragment, so Terminal finds the profiles when it reloads settings.json. Without an
    // old fragment (first --wt-install, or after --wt-uninstall) every name is set, which also
    // fixes stubs left with old names.
    const std::vector<FragmentEntry> now = FragmentEntries(text);
    const StubUpdate r =
        UpdateTerminalStubs(NewEntries(before, now), before.empty() ? now : RenamedEntries(before, now));
    if (note)
    {
        auto add = [&](const std::string &what) { *note += (note->empty() ? "" : "; ") + what; };
        auto addNames = [&](const char *what, const std::vector<std::string> &names) {
            if (names.empty())
                return;
            std::string line = what;
            for (size_t i = 0; i < names.size(); ++i)
                line += (i ? ", " : " ") + names[i];
            add(line);
        };
        addNames("shown again in Windows Terminal:", r.restored);
        addNames("renamed in Windows Terminal:", r.renamed);
        if (!r.error.empty())
            add("could not update Windows Terminal's settings: " + r.error);
    }
    return true;
}

bool RemoveFragment(std::string *error)
{
    std::error_code ec;
    std::filesystem::remove(FragmentPath(), ec);
    if (ec)
    {
        if (error)
            // Through Boost.System, which gives the text in UTF-8 (BOOST_SYSTEM_USE_UTF8); the
            // standard library gives it in the ANSI code page.
            *error = boost::system::error_code(ec.value(), boost::system::system_category()).message();
        return false;
    }
    std::filesystem::remove(FragmentDir(), ec); // only if empty; ignore errors
    return true;
}

bool IsInstalled()
{
    std::error_code ec;
    return std::filesystem::is_regular_file(FragmentPath(), ec);
}

std::string SyncIfInstalled(const std::vector<config::Profile> &profiles)
{
    if (!IsInstalled())
        return {};
    std::string error;
    std::string note;
    if (!WriteFragment(profiles, &error, &note))
        return "could not update the Windows Terminal profiles: " + error;
    return note;
}

} // namespace winserial::wt
