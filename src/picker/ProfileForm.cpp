// SPDX-License-Identifier: MIT
#include "picker/ProfileForm.h"

#include "serial/Link.h"

#include <cctype>

namespace winserial::picker
{
namespace
{

std::string Trim(const std::string &s)
{
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos)
        return {};
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

std::vector<std::string> SplitSets(const std::string &text)
{
    std::vector<std::string> out;
    size_t pos = 0;
    while (pos <= text.size())
    {
        size_t end = text.find(',', pos);
        if (end == std::string::npos)
            end = text.size();
        const std::string item = Trim(text.substr(pos, end - pos));
        if (!item.empty())
            out.push_back(item);
        pos = end + 1;
    }
    return out;
}

std::string JoinSets(const std::vector<std::string> &sets)
{
    std::string s;
    for (const auto &x : sets)
        s += (s.empty() ? "" : ",") + x;
    return s;
}

ProfileForm FromSettings(const serial::LineSettings &s)
{
    ProfileForm f;
    f.baud = std::to_string(s.baud);
    f.dataBits = s.dataBits;
    f.parity = s.parity;
    f.stopBits = s.stopBits;
    f.flow = s.flow;
    return f;
}

} // namespace

std::vector<std::string> SplitCommands(const std::string &text)
{
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start <= text.size())
    {
        std::size_t end = text.find('\n', start);
        if (end == std::string::npos)
            end = text.size();
        std::string line = text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (!Trim(line).empty())
            out.push_back(line); // as typed: leading spaces may matter to the device
        start = end + 1;
    }
    return out;
}

ProfileForm FormFromProfile(const config::Profile &p)
{
    ProfileForm f = FromSettings(p.settings);
    f.name = p.name;
    f.id = p.id;
    f.port = p.port;
    f.enter = p.enter;
    f.localEcho = p.localEcho;
    f.autoReconnect = p.autoReconnect;
    f.screenTimestamps = p.screenTimestamps;
    f.logEnabled = p.logEnabled;
    f.logTimestamps = p.logTimestamps;
    for (const auto &c : p.onConnect)
        f.onConnect += (f.onConnect.empty() ? "" : "\r\n") + c;
    f.highlight = JoinSets(p.highlight);
    f.originalId = p.id;
    return f;
}

ProfileForm FormFromRecent(const config::RecentEntry &r, const std::vector<config::Profile> &existing)
{
    ProfileForm f = FormFromPort(r.port, r.settings, existing);
    f.localEcho = r.localEcho;
    return f;
}

ProfileForm FormFromPort(const std::string &port, const serial::LineSettings &settings,
                         const std::vector<config::Profile> &existing)
{
    ProfileForm f = FromSettings(settings);
    f.port = port;
    f.id = SuggestId(port, existing);
    return f;
}

std::string PortFromText(const std::string &text)
{
    const std::string t = Trim(text);
    if (const int n = serial::PortNumber(t))
        return "COM" + std::to_string(n);
    // "USB Serial Port (COM5)"
    const auto open = t.rfind("(COM");
    if (open != std::string::npos && !t.empty() && t.back() == ')')
    {
        if (const int n = serial::PortNumber(t.substr(open + 1, t.size() - open - 2)))
            return "COM" + std::to_string(n);
    }
    return {};
}

std::optional<FormError> ValidateForm(const ProfileForm &f, const std::vector<config::Profile> &existing, bool forSave)
{
    if (forSave)
    {
        const std::string id = Trim(f.id);
        if (!config::IsValidProfileId(id))
            return FormError{kFieldId, "Profile ID: 1-64 letters, digits, '.', '_' or '-' (not a port name like COM5)."};
        const config::Profile *other = config::FindProfile(existing, id);
        if (other && !config::SameProfileId(other->id, f.originalId))
            return FormError{kFieldId, "Profile ID '" + id + "' is already used by another profile."};
    }
    if (PortFromText(f.port).empty())
        return FormError{kFieldPort, "Port: choose a port or type one, e.g. COM5."};
    const auto baud = serial::ParseBaud(Trim(f.baud));
    if (!baud)
        return FormError{kFieldBaud, "Baud rate: a number from 1 to 12000000, e.g. 115200."};
    serial::LineSettings s;
    s.baud = *baud;
    s.dataBits = f.dataBits;
    s.parity = f.parity;
    s.stopBits = f.stopBits;
    if (auto problem = serial::CheckSettings(s))
    {
        std::string message = *problem;
        message[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(message[0])));
        const int field = f.dataBits < 5 || f.dataBits > 8 ? kFieldDataBits : kFieldStopBits;
        return FormError{field, message + "."};
    }
    for (const auto &set : SplitSets(f.highlight))
    {
        for (char c : set)
        {
            if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_' && c != '.')
                return FormError{kFieldHighlight, "Highlight sets: names separated by commas, e.g. default,kernel."};
        }
    }
    return std::nullopt;
}

config::Profile ProfileFromForm(const ProfileForm &f, const config::Profile *original)
{
    config::Profile p = original ? *original : config::Profile{};
    p.id = Trim(f.id);
    p.name = Trim(f.name).empty() ? p.id : Trim(f.name);
    p.port = PortFromText(f.port);
    p.settings.baud = serial::ParseBaud(Trim(f.baud)).value_or(p.settings.baud);
    p.settings.dataBits = f.dataBits;
    p.settings.parity = f.parity;
    p.settings.stopBits = f.stopBits;
    p.settings.flow = f.flow;
    p.enter = f.enter;
    p.localEcho = f.localEcho;
    p.autoReconnect = f.autoReconnect;
    p.screenTimestamps = f.screenTimestamps;
    p.logEnabled = f.logEnabled;
    p.logTimestamps = f.logTimestamps;
    p.onConnect = SplitCommands(f.onConnect);
    p.highlight = SplitSets(f.highlight);
    if (p.highlight == std::vector<std::string>{"default"})
        p.highlight.clear(); // the default anyway
    return p;
}

std::string SuggestId(const std::string &nameOrPort, const std::vector<config::Profile> &existing)
{
    std::string base;
    for (char c : Trim(nameOrPort))
    {
        const unsigned char u = static_cast<unsigned char>(c);
        const char out = (std::isalnum(u) || c == '.' || c == '_' || c == '-')
                             ? static_cast<char>(std::tolower(u))
                             : '-';
        if (out == '-' && !base.empty() && base.back() == '-')
            continue; // "Pi4 - lab" -> "Pi4-lab"
        base += out;
    }
    while (!base.empty() && base.front() == '-')
        base.erase(0, 1);
    if (base.size() > 56)
        base.resize(56);
    while (!base.empty() && base.back() == '-')
        base.pop_back();
    if (base.empty())
        base = "port";
    if (serial::LooksLikePortName(base))
        base = "port-" + base; // "com5" is a port on the command line, not an id
    std::string id = base;
    for (int n = 2; config::FindProfile(existing, id); ++n)
        id = base + "-" + std::to_string(n);
    return id;
}

} // namespace winserial::picker
