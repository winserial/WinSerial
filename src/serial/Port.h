// SPDX-License-Identifier: Apache-2.0
// Derived from SerialPortForWindowsTerminal by Zhou-zhi-peng
// (https://github.com/Zhou-zhi-peng/SerialPortForWindowsTerminal), with changes by wjdready.
// Modified by winserial: moved out of WinSerial.cpp.
//
// Applies the saved line settings (baud, data bits, stop bits, parity, flow control) to an open port.
#pragma once

#include "config/RegistrySettings.h"

#include <boost/asio/serial_port.hpp>

namespace winserial::serial
{

// Returns the first error (and stops there), or a cleared error code.
boost::system::error_code ApplySettings(boost::asio::serial_port &port, const config::SerialConfig &cfg,
                                        boost::system::error_code &ec);

} // namespace winserial::serial
