// SPDX-License-Identifier: MIT
#include "cli/CommandLine.h"

#include "serial/Link.h"

#include <cctype>
#include <optional>

namespace winserial::cli
{
namespace
{

ParseResult Fail(std::string message)
{
    ParseResult r;
    r.error = std::move(message);
    return r;
}

// Profile ids: letters, digits, '.', '_', '-', and not a port name (config::IsValidProfileId).
bool LooksLikeProfileId(const std::string &text)
{
    if (text.empty() || text.size() > 64 || text[0] == '-' || serial::LooksLikePortName(text))
        return false;
    for (char c : text)
    {
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '.' && c != '_' && c != '-')
            return false;
    }
    return true;
}

// "a, b,,c" -> {"a", "b", "c"}
std::vector<std::string> SplitList(const std::string &text)
{
    std::vector<std::string> out;
    size_t pos = 0;
    while (pos <= text.size())
    {
        size_t end = text.find(',', pos);
        if (end == std::string::npos)
            end = text.size();
        std::string item = text.substr(pos, end - pos);
        const auto first = item.find_first_not_of(" \t");
        const auto last = item.find_last_not_of(" \t");
        if (first != std::string::npos)
            out.push_back(item.substr(first, last - first + 1));
        pos = end + 1;
    }
    return out;
}

std::string Lower(std::string s)
{
    for (char &c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// "0".."1000" (serial::kMaxPasteDelayMs)
bool ParseMs(const std::string &text, unsigned *ms)
{
    if (text.empty() || text.size() > 4)
        return false;
    unsigned n = 0;
    for (char c : text)
    {
        if (!std::isdigit(static_cast<unsigned char>(c)))
            return false;
        n = n * 10 + static_cast<unsigned>(c - '0');
    }
    if (n > serial::kMaxPasteDelayMs)
        return false;
    *ms = n;
    return true;
}

} // namespace

bool ParsePortTarget(std::string_view text, Options &options, bool *baudGiven, bool *frameGiven, std::string *error)
{
    std::vector<std::string> parts;
    size_t pos = 0;
    for (;;)
    {
        const size_t colon = text.find(':', pos);
        parts.emplace_back(text.substr(pos, colon == std::string_view::npos ? std::string_view::npos : colon - pos));
        if (colon == std::string_view::npos)
            break;
        pos = colon + 1;
    }
    if (parts.size() > 3)
    {
        *error = "too many ':' parts (expected COM5[:baud[:frame]])";
        return false;
    }
    const int number = serial::PortNumber(parts[0]);
    if (number == 0)
    {
        *error = "'" + parts[0] + "' is not a port name (COM1 to COM255)";
        return false;
    }
    options.port = "COM" + std::to_string(number);
    if (parts.size() >= 2)
    {
        auto baud = serial::ParseBaud(parts[1]);
        if (!baud)
        {
            *error = "invalid baud rate '" + parts[1] + "'";
            return false;
        }
        options.settings.baud = *baud;
        *baudGiven = true;
    }
    if (parts.size() == 3)
    {
        if (!serial::ParseFrame(parts[2], options.settings))
        {
            *error = "invalid frame '" + parts[2] + "' (e.g. 8N1, 7E1, 8N2)";
            return false;
        }
        *frameGiven = true;
    }
    return true;
}

ParseResult ParseCommandLine(const std::vector<std::string> &args)
{
    Options o;
    std::optional<Action> special;
    std::optional<std::string> target;
    std::optional<unsigned> baudFlag;
    std::optional<std::string> frameFlag;
    bool sessionFlags = false; // flags that need a port or profile (or --save)
    bool nameGiven = false;
    bool dialog = false; // --dialog
    bool picker = false; // --picker (tests)
    const char *kOneAction = "use only one of --list-ports, --check-rules, --test-rules, --init-rules, --save, "
                             "--delete, --list, --wt-install, --wt-uninstall";

    for (size_t i = 0; i < args.size(); ++i)
    {
        const std::string &a = args[i];
        auto value = [&]() -> std::optional<std::string> {
            if (i + 1 >= args.size())
                return std::nullopt;
            return args[++i];
        };
        auto setSpecial = [&](Action action) -> bool {
            if (special && *special != action)
                return false;
            special = action;
            return true;
        };

        if (a == "-h" || a == "--help")
            special = Action::ShowHelp;
        else if (a == "-V" || a == "--version")
            special = Action::ShowVersion;
        else if (a == "--list-ports" || a == "--check-rules" || a == "--init-rules" || a == "--list" ||
                 a == "--wt-install" || a == "--wt-uninstall")
        {
            const Action act = a == "--list-ports"     ? Action::ListPorts
                               : a == "--check-rules"  ? Action::CheckRules
                               : a == "--init-rules"   ? Action::InitRules
                               : a == "--wt-install"   ? Action::WtInstall
                               : a == "--wt-uninstall" ? Action::WtUninstall
                                                       : Action::ListProfiles;
            if (!setSpecial(act))
                return Fail(kOneAction);
        }
        else if (a == "--test-rules")
        {
            auto v = value();
            if (!v)
                return Fail("--test-rules needs a text, e.g. --test-rules \"link down at 10.0.0.1\"");
            if (!setSpecial(Action::TestRules))
                return Fail(kOneAction);
            o.testText = *v;
        }
        else if (a == "--save" || a == "--delete")
        {
            auto v = value();
            if (!v || v->empty() || (*v)[0] == '-')
                return Fail(a + " needs a profile id, e.g. " + a + " pi4-console");
            if (!setSpecial(a == "--save" ? Action::SaveProfile : Action::DeleteProfile))
                return Fail(kOneAction);
            o.profileId = *v;
        }
        else if (a == "--dialog")
            dialog = true;
        else if (a == "--picker")
            picker = true; // end-to-end tests: the picker with --test-pipe
        else if (a == "--name")
        {
            auto v = value();
            if (!v || v->empty())
                return Fail("--name needs a display name, e.g. --name \"Pi4 console\"");
            o.name = *v;
            nameGiven = true;
        }
        else if (a == "--highlight")
        {
            auto v = value();
            o.highlightSets = v ? SplitList(*v) : std::vector<std::string>{};
            if (o.highlightSets.empty())
                return Fail("--highlight needs rule set names, e.g. --highlight default,kernel");
            o.highlightSetsGiven = true;
        }
        else if (a == "-b" || a == "--baud")
        {
            auto v = value();
            if (!v)
                return Fail(a + " needs a value, e.g. " + a + " 115200");
            auto baud = serial::ParseBaud(*v);
            if (!baud)
                return Fail("invalid baud rate '" + *v + "'");
            baudFlag = *baud;
            sessionFlags = true;
        }
        else if (a == "--frame")
        {
            auto v = value();
            if (!v)
                return Fail("--frame needs a value, e.g. --frame 8N1");
            frameFlag = *v;
            sessionFlags = true;
        }
        else if (a == "--flow")
        {
            auto v = value();
            auto flow = v ? serial::ParseFlowControl(*v) : std::nullopt;
            if (!flow)
                return Fail("--flow needs none, xonxoff or rtscts");
            o.settings.flow = *flow;
            o.flowGiven = true;
            sessionFlags = true;
        }
        else if (a == "--enter")
        {
            auto v = value();
            auto enter = v ? serial::ParseEnterMode(*v) : std::nullopt;
            if (!enter)
                return Fail("--enter needs cr, lf or crlf");
            o.enter = *enter;
            o.enterGiven = true;
            sessionFlags = true;
        }
        else if (a == "--echo" || a == "--no-echo")
        {
            o.echo = a == "--echo";
            o.echoGiven = true;
            sessionFlags = true;
        }
        else if (a == "--reconnect" || a == "--no-reconnect")
        {
            o.reconnect = a == "--reconnect";
            o.reconnectGiven = true;
            sessionFlags = true;
        }
        else if (a == "--dtr" || a == "--rts")
        {
            const auto v = value();
            const std::string s = v ? Lower(*v) : std::string();
            if (s != "on" && s != "off")
                return Fail(a + " needs on or off, e.g. " + a + " off");
            (a == "--dtr" ? o.dtr : o.rts) = s == "on";
            sessionFlags = true;
        }
        else if (a == "--paste-delay")
        {
            const auto v = value();
            unsigned ms = 0;
            if (!v || !ParseMs(*v, &ms))
                return Fail("--paste-delay needs milliseconds from 0 to " + std::to_string(serial::kMaxPasteDelayMs) +
                            ", e.g. --paste-delay 5");
            o.pasteDelayMs = ms;
            sessionFlags = true;
        }
        else if (a == "--log" || a == "--no-log")
        {
            o.log = a == "--log";
            sessionFlags = true;
        }
        else if (a == "--log-no-timestamps")
        {
            o.logNoTimestamps = true;
            sessionFlags = true;
        }
        else if (a == "--timestamps")
        {
            o.screenTimestamps = true;
            sessionFlags = true;
        }
        else if (a == "--on-connect")
        {
            auto v = value();
            if (!v || v->empty() || v->find_first_of("\r\n") != std::string::npos)
                return Fail("--on-connect needs a command (one line), e.g. --on-connect \"dmesg -w\"");
            o.onConnect.push_back(*v);
            sessionFlags = true;
        }
        else if (a == "--no-on-connect")
        {
            o.noOnConnect = true;
            sessionFlags = true;
        }
        else if (a == "--no-highlight")
        {
            o.highlight = false;
            o.highlightGiven = true;
            sessionFlags = true;
        }
        else if (a == "--test-pipe")
        {
            auto v = value();
            if (!v || v->empty())
                return Fail("--test-pipe needs a pipe name");
            o.testPipe = *v;
        }
        else if (!a.empty() && a[0] == '-')
            return Fail("unknown option '" + a + "'");
        else if (target)
            return Fail("only one port or profile can be given ('" + *target + "' and '" + a + "')");
        else
            target = a;
    }

    if (nameGiven && special != Action::SaveProfile)
        return Fail("--name is used with --save");
    if ((dialog || picker) && (special || target || sessionFlags))
        return Fail("--dialog does not take a port, a profile or another action");
    if (picker)
    {
        // Hidden, for end-to-end tests: the picker, opening the test pipe whatever is chosen.
        o.action = dialog ? Action::Dialog : Action::Picker;
        return {true, o, {}};
    }

    // Actions that open nothing
    if (special && *special != Action::SaveProfile)
    {
        if (target || sessionFlags || !o.testPipe.empty())
            return Fail("this option does not take a port or port settings");
        if (o.highlightSetsGiven && *special != Action::CheckRules && *special != Action::TestRules)
            return Fail("--highlight is used with a port, a profile, --save, --check-rules or --test-rules");
        o.action = *special;
        return {true, o, {}};
    }

    // The target: a port ("COM5:9600") or a profile id ("pi4-console")
    bool targetIsPort = false;
    if (target)
    {
        std::string error;
        if (ParsePortTarget(*target, o, &o.baudGiven, &o.frameGiven, &error))
            targetIsPort = true;
        else if (LooksLikeProfileId(*target))
        {
            if (special == Action::SaveProfile)
                return Fail("--save needs a port, e.g. --save " + o.profileId + " COM5 --baud 115200");
            o.profileId = *target;
        }
        else
            return Fail(error);
    }
    if (baudFlag)
    {
        if (o.baudGiven && *baudFlag != o.settings.baud)
            return Fail("the baud rate is given twice with different values");
        o.settings.baud = *baudFlag;
        o.baudGiven = true;
    }
    if (frameFlag)
    {
        serial::LineSettings parsed = o.settings;
        if (!serial::ParseFrame(*frameFlag, parsed))
            return Fail("invalid frame '" + *frameFlag + "' (e.g. 8N1, 7E1, 8N2)");
        if (o.frameGiven && !(parsed == o.settings))
            return Fail("the frame is given twice with different values");
        o.settings = parsed;
        o.frameGiven = true;
    }
    if (auto problem = serial::CheckSettings(o.settings))
        return Fail(*problem);

    if (special == Action::SaveProfile)
    {
        if (!targetIsPort)
            return Fail("--save needs a port, e.g. --save " + o.profileId + " COM5 --baud 115200");
        if (!o.testPipe.empty())
            return Fail("--test-pipe is not saved in a profile");
        if (o.highlightGiven)
            return Fail("--no-highlight is not saved in a profile (use it when opening the profile)");
        o.action = Action::SaveProfile;
        return {true, o, {}};
    }

    if (targetIsPort && !o.testPipe.empty())
        return Fail("--test-pipe does not take a port");
    if (!target && o.testPipe.empty())
    {
        if (sessionFlags)
            return Fail("port settings need a port or a profile, e.g. winserial COM5 --baud 115200");
        // --highlight sets also apply to the port chosen in the picker or the dialog
        o.action = dialog ? Action::Dialog : Action::Picker;
        return {true, o, {}};
    }
    o.action = Action::Connect;
    return {true, o, {}};
}

std::string UsageText()
{
    return "Usage:\n"
           "  winserial                        Choose a profile, a port or a recent connection\n"
           "  winserial --dialog               Start with the connect dialog (as WinSerial 1.x)\n"
           "  winserial [options] COM5[:baud[:frame]]\n"
           "                                   Open a port, e.g. COM5, COM5:115200, COM5:9600:7E1\n"
           "  winserial [options] <profile>    Open a saved profile; options override its values\n"
           "\n"
           "Options:\n"
           "  -b, --baud <n>          Baud rate (default 115200)\n"
           "  --frame <8N1>           Data bits (5-8), parity (N, O, E, M, S), stop bits (1, 1.5, 2);\n"
           "                          default 8N1\n"
           "  --flow <mode>           Flow control: none (default), xonxoff, rtscts\n"
           "  --echo                  Local echo: edit a line locally, send it with Enter\n"
           "                          (for devices that do not echo); --no-echo\n"
           "  --enter <cr|lf|crlf>    What the Enter key sends (default cr)\n"
           "  --no-reconnect          Exit when the port is lost, instead of waiting for it to\n"
           "                          come back and reopening it (the default); --reconnect\n"
           "  --highlight <sets>      Highlight rule sets, comma separated (default: default)\n"
           "  --no-highlight          Turn off keyword highlighting (Ctrl+] f turns it on)\n"
           "  --dtr <on|off>          DTR when the port opens (default on; Ctrl+] d toggles it)\n"
           "  --rts <on|off>          RTS when the port opens (default on; Ctrl+] s toggles it)\n"
           "  --paste-delay <ms>      Pause after each character sent, for devices that lose bytes\n"
           "                          when you paste (0-1000, default 0)\n"
           "  --log                   Log the session to %LOCALAPPDATA%\\WinSerial\\logs (--no-log: off;\n"
           "                          Ctrl+] l turns it on and off)\n"
           "  --log-no-timestamps     Leave out the time on each log file line (on by default)\n"
           "  --timestamps            Show the time at the start of each line on screen (Ctrl+] t)\n"
           "  --on-connect <command>  Type a command to the device once the port is open; repeat for\n"
           "                          more (--no-on-connect: skip the profile's)\n"
           "  --list-ports            List the COM ports with their names and USB ids\n"
           "  -V, --version           Show version\n"
           "  -h, --help              Show this help\n"
           "\n"
           "Profiles (%APPDATA%\\WinSerial\\profiles.json):\n"
           "  winserial --save <id> COM5 [options] [--name \"<name>\"]\n"
           "                                   Save a port and its settings as a profile\n"
           "  winserial --list                 List profiles and recent connections\n"
           "  winserial --delete <id>          Delete a profile\n"
           "\n"
           "Windows Terminal:\n"
           "  winserial --wt-install           Add WinSerial and your profiles to the Windows Terminal menu\n"
           "                                   (kept up to date when profiles change)\n"
           "  winserial --wt-uninstall         Remove them again\n"
           "\n"
           "Highlight rules (%APPDATA%\\WinSerial\\highlight.json, reloaded during a session):\n"
           "  winserial --init-rules             Create a commented starter file\n"
           "  winserial --check-rules            Check the file and preview each rule's color\n"
           "  winserial --test-rules \"<text>\"    Show <text> highlighted with the selected sets\n"
           "\n"
           "In a session, press Ctrl+] then h for local commands (highlighting, echo, log,\n"
           "timestamps, break, DTR/RTS, port settings, info, reopen, exit).\n";
}

} // namespace winserial::cli
