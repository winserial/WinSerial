// SPDX-License-Identifier: MIT
#include "cli/CommandLine.h"

#include "serial/Link.h"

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
    bool sessionFlags = false;  // flags that only make sense with a port
    bool highlightSets = false; // --highlight: with a port, --check-rules or --test-rules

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
        else if (a == "--list-ports" || a == "--check-rules" || a == "--init-rules")
        {
            const Action act = a == "--list-ports"    ? Action::ListPorts
                               : a == "--check-rules" ? Action::CheckRules
                                                      : Action::InitRules;
            if (!setSpecial(act))
                return Fail("use only one of --list-ports, --check-rules, --test-rules, --init-rules");
        }
        else if (a == "--test-rules")
        {
            auto v = value();
            if (!v)
                return Fail("--test-rules needs a text, e.g. --test-rules \"link down at 10.0.0.1\"");
            if (!setSpecial(Action::TestRules))
                return Fail("use only one of --list-ports, --check-rules, --test-rules, --init-rules");
            o.testText = *v;
        }
        else if (a == "--highlight")
        {
            auto v = value();
            o.highlightSets = v ? SplitList(*v) : std::vector<std::string>{};
            if (o.highlightSets.empty())
                return Fail("--highlight needs rule set names, e.g. --highlight default,kernel");
            highlightSets = true;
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
            sessionFlags = true;
        }
        else if (a == "--enter")
        {
            auto v = value();
            auto enter = v ? serial::ParseEnterMode(*v) : std::nullopt;
            if (!enter)
                return Fail("--enter needs cr, lf or crlf");
            o.enter = *enter;
            sessionFlags = true;
        }
        else if (a == "--echo" || a == "--no-echo")
        {
            o.echo = a == "--echo";
            sessionFlags = true;
        }
        else if (a == "--no-highlight")
        {
            o.highlight = false;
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
            return Fail("only one port can be given ('" + *target + "' and '" + a + "')");
        else
            target = a;
    }

    if (special)
    {
        if (target || sessionFlags || !o.testPipe.empty())
            return Fail("this option does not take a port or port settings");
        if (highlightSets && *special != Action::CheckRules && *special != Action::TestRules)
            return Fail("--highlight is used with a port, --check-rules or --test-rules");
        o.action = *special;
        return {true, o, {}};
    }

    bool baudGiven = false;
    bool frameGiven = false;
    if (target)
    {
        if (!o.testPipe.empty())
            return Fail("--test-pipe does not take a port");
        std::string error;
        if (!ParsePortTarget(*target, o, &baudGiven, &frameGiven, &error))
            return Fail(error);
    }
    if (baudFlag)
    {
        if (baudGiven && *baudFlag != o.settings.baud)
            return Fail("the baud rate is given twice with different values");
        o.settings.baud = *baudFlag;
    }
    if (frameFlag)
    {
        serial::LineSettings parsed = o.settings;
        if (!serial::ParseFrame(*frameFlag, parsed))
            return Fail("invalid frame '" + *frameFlag + "' (e.g. 8N1, 7E1, 8N2)");
        if (frameGiven && !(parsed == o.settings))
            return Fail("the frame is given twice with different values");
        o.settings = parsed;
    }

    if (!target && o.testPipe.empty())
    {
        if (sessionFlags)
            return Fail("port settings need a port, e.g. winserial COM5 --baud 115200");
        o.action = Action::Dialog; // --highlight sets also apply to the port chosen in the dialog
        return {true, o, {}};
    }
    if (auto problem = serial::CheckSettings(o.settings))
        return Fail(*problem);
    o.action = Action::Connect;
    return {true, o, {}};
}

std::string UsageText()
{
    return "Usage:\n"
           "  winserial                        Choose a port and settings in a dialog\n"
           "  winserial [options] COM5[:baud[:frame]]\n"
           "                                   Open a port, e.g. COM5, COM5:115200, COM5:9600:7E1\n"
           "\n"
           "Options:\n"
           "  -b, --baud <n>          Baud rate (default 115200)\n"
           "  --frame <8N1>           Data bits (5-8), parity (N, O, E, M, S), stop bits (1, 1.5, 2);\n"
           "                          default 8N1\n"
           "  --flow <mode>           Flow control: none (default), xonxoff, rtscts\n"
           "  --echo                  Local echo: edit a line locally, send it with Enter\n"
           "                          (for devices that do not echo); --no-echo\n"
           "  --enter <cr|lf|crlf>    What the Enter key sends (default cr)\n"
           "  --highlight <sets>      Highlight rule sets, comma separated (default: default)\n"
           "  --no-highlight          Turn off keyword highlighting (Ctrl+] f turns it on)\n"
           "  --list-ports            List the COM ports with their names and USB ids\n"
           "  -V, --version           Show version\n"
           "  -h, --help              Show this help\n"
           "\n"
           "Highlight rules (%APPDATA%\\WinSerial\\highlight.json, reloaded during a session):\n"
           "  winserial --init-rules             Create a commented starter file\n"
           "  winserial --check-rules            Check the file and preview each rule's color\n"
           "  winserial --test-rules \"<text>\"    Show <text> highlighted with the selected sets\n"
           "\n"
           "In a session, press Ctrl+] then h for local commands (highlighting, echo, info, exit).\n";
}

} // namespace winserial::cli
