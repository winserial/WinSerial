// SPDX-License-Identifier: MIT
#include "cli/CommandLine.h"

#include <catch2/catch_test_macros.hpp>

using namespace winserial::cli;
using winserial::serial::EnterMode;
using winserial::serial::FlowControl;
using winserial::serial::Parity;

namespace
{
Options MustParse(std::vector<std::string> args)
{
    auto r = ParseCommandLine(args);
    INFO("error: " << r.error);
    REQUIRE(r.ok);
    return r.options;
}

std::string ParseError(std::vector<std::string> args)
{
    auto r = ParseCommandLine(args);
    REQUIRE_FALSE(r.ok);
    return r.error;
}
} // namespace

TEST_CASE("cli: no arguments opens the dialog", "[cli]")
{
    CHECK(MustParse({}).action == Action::Dialog);
}

TEST_CASE("cli: port with defaults", "[cli]")
{
    auto o = MustParse({"com6"});
    CHECK(o.action == Action::Connect);
    CHECK(o.port == "COM6");
    CHECK(o.settings.baud == 115200);
    CHECK(o.settings.dataBits == 8);
    CHECK(o.settings.parity == Parity::None);
    CHECK_FALSE(o.echo);
    CHECK(o.enter == EnterMode::Cr);
    CHECK(o.highlight);
}

TEST_CASE("cli: baud and frame in the port", "[cli]")
{
    auto o = MustParse({"COM5:9600:7E1"});
    CHECK(o.port == "COM5");
    CHECK(o.settings.baud == 9600);
    CHECK(o.settings.dataBits == 7);
    CHECK(o.settings.parity == Parity::Even);

    o = MustParse({"COM5:921600"});
    CHECK(o.settings.baud == 921600);
}

TEST_CASE("cli: flags", "[cli]")
{
    auto o = MustParse({"-b", "57600", "--frame", "8O2", "--flow", "rtscts", "--echo", "--enter", "crlf",
                        "--no-highlight", "COM3"});
    CHECK(o.settings.baud == 57600);
    CHECK(o.settings.parity == Parity::Odd);
    CHECK(o.settings.flow == FlowControl::RtsCts);
    CHECK(o.echo);
    CHECK(o.enter == EnterMode::CrLf);
    CHECK_FALSE(o.highlight);
}

TEST_CASE("cli: the same value in the port and a flag is fine, different values are not", "[cli]")
{
    CHECK(MustParse({"COM3:9600", "--baud", "9600"}).settings.baud == 9600);
    CHECK(ParseError({"COM3:9600", "--baud", "115200"}) == "the baud rate is given twice with different values");
    CHECK(ParseError({"COM3:9600:8N1", "--frame", "7E1"}) == "the frame is given twice with different values");
}

TEST_CASE("cli: errors", "[cli]")
{
    CHECK(ParseError({"COM0"}) == "'COM0' is not a port name (COM1 to COM255)");
    CHECK(ParseError({"/dev/ttyUSB0"}) == "'/dev/ttyUSB0' is not a port name (COM1 to COM255)");
    CHECK(ParseError({"ttyUSB0"}) == "'ttyUSB0' is not a port name (COM1 to COM255)");
    CHECK(ParseError({"COM3:fast"}) == "invalid baud rate 'fast'");
    CHECK(ParseError({"COM3:9600:9N1"}) == "invalid frame '9N1' (e.g. 8N1, 7E1, 8N2)");
    CHECK(ParseError({"COM3:9600:8N1:x"}) == "too many ':' parts (expected COM5[:baud[:frame]])");
    CHECK(ParseError({"COM3", "COM4"}) == "only one port can be given ('COM3' and 'COM4')");
    CHECK(ParseError({"--baud"}) == "--baud needs a value, e.g. --baud 115200");
    CHECK(ParseError({"--baud", "9600"}) == "port settings need a port, e.g. winserial COM5 --baud 115200");
    CHECK(ParseError({"--flow", "dtr", "COM3"}) == "--flow needs none, xonxoff or rtscts");
    CHECK(ParseError({"--enter", "x", "COM3"}) == "--enter needs cr, lf or crlf");
    CHECK(ParseError({"--frame", "8N1.5", "COM3"}) == "1.5 stop bits only work with 5 data bits");
    CHECK(ParseError({"--list-ports", "COM3"}) == "this option does not take a port or port settings");
    CHECK(ParseError({"--color"}) == "unknown option '--color'");
}

TEST_CASE("cli: other actions", "[cli]")
{
    CHECK(MustParse({"--list-ports"}).action == Action::ListPorts);
    CHECK(MustParse({"-V"}).action == Action::ShowVersion);
    CHECK(MustParse({"--help"}).action == Action::ShowHelp);
}

TEST_CASE("cli: test pipe instead of a port", "[cli]")
{
    auto o = MustParse({"--test-pipe", "winserial-e2e", "--echo"});
    CHECK(o.action == Action::Connect);
    CHECK(o.testPipe == "winserial-e2e");
    CHECK(o.port.empty());
    CHECK(ParseError({"--test-pipe", "x", "COM3"}) == "--test-pipe does not take a port");
}
