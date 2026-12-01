// SPDX-License-Identifier: Apache-2.0
// Derived from SerialPortForWindowsTerminal by Zhou-zhi-peng
// (https://github.com/Zhou-zhi-peng/SerialPortForWindowsTerminal), with changes by wjdready.
// Modified by winserial: moved out of WinSerial.cpp; the two stream directions are separate
// methods of one class instead of a template with global flags.
//
// The interactive session: serial port -> console (with keyword highlighting) and
// keyboard -> serial port (raw, or line mode with local echo), plus the Ctrl+A hotkeys.
#pragma once

#include "config/RegistrySettings.h"

#include <boost/asio/io_context.hpp>
#include <boost/asio/serial_port.hpp>

namespace winserial::app
{

// Runs until both directions stop (read errors) or the user exits with Ctrl+A, Ctrl+X, which
// ends the process. `cfg` is changed by the hotkeys and saved to the Registry.
boost::system::error_code RunSession(boost::asio::io_context &io, boost::asio::serial_port &port,
                                     config::SerialConfig &cfg);

} // namespace winserial::app
