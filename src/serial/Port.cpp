// SPDX-License-Identifier: Apache-2.0
// Derived from SerialPortForWindowsTerminal by Zhou-zhi-peng
// (https://github.com/Zhou-zhi-peng/SerialPortForWindowsTerminal), with changes by wjdready.
// Modified by winserial: moved out of WinSerial.cpp.
#include "serial/Port.h"

namespace winserial::serial
{

using boost::asio::serial_port;

boost::system::error_code ApplySettings(serial_port &port, const config::SerialConfig &cfg,
                                        boost::system::error_code &ec)
{
    port.set_option(serial_port::baud_rate(cfg.BaudRate), ec);
    if (ec)
        return ec;
    port.set_option(serial_port::character_size(cfg.WordLength), ec);
    if (ec)
        return ec;

    switch (cfg.StopBit)
    {
    case 1:
        port.set_option(serial_port::stop_bits(serial_port::stop_bits::onepointfive), ec);
        break;
    case 2:
        port.set_option(serial_port::stop_bits(serial_port::stop_bits::two), ec);
        break;
    default:
        port.set_option(serial_port::stop_bits(serial_port::stop_bits::one), ec);
        break;
    }
    if (ec)
        return ec;

    switch (cfg.Parity)
    {
    case 1:
        port.set_option(serial_port::parity(serial_port::parity::odd), ec);
        break;
    case 2:
        port.set_option(serial_port::parity(serial_port::parity::even), ec);
        break;
    default:
        port.set_option(serial_port::parity(serial_port::parity::none), ec);
        break;
    }
    if (ec)
        return ec;

    switch (cfg.FlowControl)
    {
    case 1:
        port.set_option(serial_port::flow_control(serial_port::flow_control::software), ec);
        break;
    case 2:
        port.set_option(serial_port::flow_control(serial_port::flow_control::hardware), ec);
        break;
    default:
        port.set_option(serial_port::flow_control(serial_port::flow_control::none), ec);
        break;
    }
    return ec;
}

} // namespace winserial::serial
