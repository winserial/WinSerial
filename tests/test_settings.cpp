// SPDX-License-Identifier: MIT
#include "serial/Link.h"
#include "serial/Settings.h"

#include <windows.h>

#include <catch2/catch_test_macros.hpp>

using namespace winserial::serial;

TEST_CASE("frame: parse and format", "[settings]")
{
    LineSettings s;
    REQUIRE(ParseFrame("7e2", s));
    CHECK(s.dataBits == 7);
    CHECK(s.parity == Parity::Even);
    CHECK(s.stopBits == StopBits::Two);
    CHECK(FormatFrame(s) == "7E2");

    REQUIRE(ParseFrame("5N1.5", s));
    CHECK(s.stopBits == StopBits::OnePointFive);
    CHECK(FormatFrame(s) == "5N1.5");
    REQUIRE(ParseFrame("5N15", s));
    CHECK(s.stopBits == StopBits::OnePointFive);

    REQUIRE(ParseFrame("8M1", s));
    CHECK(s.parity == Parity::Mark);
    REQUIRE(ParseFrame("8S1", s));
    CHECK(s.parity == Parity::Space);
    REQUIRE(ParseFrame("8O1", s));
    CHECK(s.parity == Parity::Odd);
}

TEST_CASE("frame: invalid text leaves the settings alone", "[settings]")
{
    LineSettings s;
    for (const char *bad : {"", "8N", "9N1", "4N1", "8X1", "8N3", "8N1x", "N81"})
    {
        INFO(bad);
        CHECK_FALSE(ParseFrame(bad, s));
    }
    CHECK(s == LineSettings{});
}

TEST_CASE("settings: Windows limits", "[settings]")
{
    LineSettings s;
    CHECK_FALSE(CheckSettings(s).has_value());
    s.baud = 0;
    CHECK(CheckSettings(s).has_value());
    s.baud = 921600;
    s.dataBits = 4;
    CHECK(CheckSettings(s).has_value());
    s.dataBits = 8;
    s.stopBits = StopBits::OnePointFive;
    CHECK(CheckSettings(s) == "1.5 stop bits only work with 5 data bits");
    s.dataBits = 5;
    CHECK_FALSE(CheckSettings(s).has_value());
    s.stopBits = StopBits::Two;
    CHECK(CheckSettings(s).has_value());
}

TEST_CASE("settings: baud, flow and enter values", "[settings]")
{
    CHECK(ParseBaud("115200") == 115200u);
    CHECK(ParseBaud("921600") == 921600u);
    CHECK_FALSE(ParseBaud("0"));
    CHECK_FALSE(ParseBaud("12000001"));
    CHECK_FALSE(ParseBaud("96OO"));
    CHECK_FALSE(ParseBaud(""));

    CHECK(ParseFlowControl("RTSCTS") == FlowControl::RtsCts);
    CHECK(ParseFlowControl("xon/xoff") == FlowControl::XonXoff);
    CHECK_FALSE(ParseFlowControl("dtr"));

    CHECK(ParseEnterMode("CRLF") == EnterMode::CrLf);
    CHECK(EnterBytes(EnterMode::Cr) == "\r");
    CHECK(EnterBytes(EnterMode::Lf) == "\n");
    CHECK(EnterBytes(EnterMode::CrLf) == "\r\n");
    CHECK_FALSE(ParseEnterMode("enter"));
}

TEST_CASE("settings: description", "[settings]")
{
    LineSettings s;
    CHECK(Describe(s) == "115200 8N1");
    s.baud = 9600;
    s.dataBits = 7;
    s.parity = Parity::Even;
    s.flow = FlowControl::RtsCts;
    CHECK(Describe(s) == "9600 7E1, RTS/CTS");
}

TEST_CASE("link: port names", "[link]")
{
    CHECK(PortNumber("COM5") == 5);
    CHECK(PortNumber("com12") == 12);
    CHECK(PortNumber("COM255") == 255);
    CHECK(PortNumber("COM256") == 0);
    CHECK(PortNumber("COM0") == 0);
    CHECK(PortNumber("COM05") == 0);
    CHECK(PortNumber("COM") == 0);
    CHECK(PortNumber("LPT1") == 0);
    CHECK(PortNumber("COM5x") == 0);
}

TEST_CASE("link: open errors in words", "[link]")
{
    CHECK(DescribeOpenError("COM5", ERROR_FILE_NOT_FOUND) ==
          "COM5 does not exist (winserial --list-ports shows the ports)");
    CHECK(DescribeOpenError("COM5", ERROR_ACCESS_DENIED) == "COM5 is in use by another program");
    CHECK(DescribeOpenError("COM5", ERROR_GEN_FAILURE).rfind("cannot open COM5: ", 0) == 0);
}

TEST_CASE("link: why a session ended", "[link]")
{
    using boost::system::error_code;
    using boost::system::system_category;
    const std::string unplugged = "the device was unplugged or the port was closed";
    for (int code : {ERROR_OPERATION_ABORTED, ERROR_ACCESS_DENIED, ERROR_BAD_COMMAND, ERROR_GEN_FAILURE,
                     ERROR_DEVICE_NOT_CONNECTED, ERROR_DEVICE_REMOVED})
    {
        INFO("code " << code);
        CHECK(DescribeLostError(error_code(code, system_category())) == unplugged);
    }
    CHECK(DescribeLostError(error_code(ERROR_BROKEN_PIPE, system_category())) == "the other end closed it");
    CHECK(DescribeLostError(boost::asio::error::eof) == "the other end closed it");
    CHECK(DescribeLostError(error_code(ERROR_NOT_ENOUGH_MEMORY, system_category())) ==
          error_code(ERROR_NOT_ENOUGH_MEMORY, system_category()).message());
}

TEST_CASE("link: settings to DCB values", "[link]")
{
    LineSettings s;
    auto f = ToDcbFields(s);
    CHECK(f.baud == 115200);
    CHECK(f.byteSize == 8);
    CHECK(f.parity == NOPARITY);
    CHECK(f.stopBits == ONESTOPBIT);
    CHECK_FALSE(f.outxCtsFlow);
    CHECK_FALSE(f.xonXoff);

    s.dataBits = 5;
    s.parity = Parity::Space;
    s.stopBits = StopBits::OnePointFive;
    s.flow = FlowControl::RtsCts;
    f = ToDcbFields(s);
    CHECK(f.byteSize == 5);
    CHECK(f.parity == SPACEPARITY);
    CHECK(f.stopBits == ONE5STOPBITS);
    CHECK(f.outxCtsFlow);
    CHECK(f.rtsHandshake);

    s.flow = FlowControl::XonXoff;
    f = ToDcbFields(s);
    CHECK(f.xonXoff);
    CHECK_FALSE(f.rtsHandshake);
}

TEST_CASE("link: a port that does not exist", "[link]")
{
    boost::asio::io_context io;
    std::string error;
    auto link = Link::OpenPort(io, "COM254", LineSettings{}, &error);
    CHECK(link == nullptr);
    CHECK(error == "COM254 does not exist (winserial --list-ports shows the ports)");

    link = Link::OpenPort(io, "COM5", LineSettings{9600, 4}, &error);
    CHECK(link == nullptr);
    CHECK(error == "COM5: data bits must be 5, 6, 7 or 8");
}

TEST_CASE("settings: character time", "[settings]")
{
    LineSettings s; // 115200 8N1: 10 bits
    CHECK(CharTimeMicroseconds(s) > 86.8);
    CHECK(CharTimeMicroseconds(s) < 86.9);
    s.baud = 9600;
    s.parity = Parity::Even;
    s.stopBits = StopBits::Two; // 12 bits
    CHECK(CharTimeMicroseconds(s) == 1250.0);
}
