// SPDX-License-Identifier: Apache-2.0
// Derived from SerialPortForWindowsTerminal by Zhou-zhi-peng
// (https://github.com/Zhou-zhi-peng/SerialPortForWindowsTerminal), with changes by wjdready.
// Modified by winserial: moved out of WinSerial.cpp; start banner and port name in the title;
// --version.
//
// WinSerial entry point: settings dialog, open the port, run the session.
#include "Version.h"
#include "app/Help.h"
#include "app/Session.h"
#include "config/RegistrySettings.h"
#include "serial/Port.h"
#include "ui/Dialogs.h"

#include <windows.h>

#include <boost/asio/io_context.hpp>
#include <boost/asio/serial_port.hpp>

#include <cstdio>
#include <cwchar>
#include <iostream>
#include <string>

namespace
{

void SetupConsole()
{
    DWORD consoleMode = 0;
    auto conin = GetStdHandle(STD_INPUT_HANDLE);
    auto conout = GetStdHandle(STD_OUTPUT_HANDLE);
    GetConsoleMode(conin, &consoleMode);
    consoleMode |= ENABLE_MOUSE_INPUT;
    consoleMode &= ~ENABLE_ECHO_INPUT;
    consoleMode &= ~ENABLE_PROCESSED_INPUT;
    consoleMode &= ~ENABLE_LINE_INPUT;
    consoleMode |= ENABLE_QUICK_EDIT_MODE;
    consoleMode |= ENABLE_WINDOW_INPUT;
    consoleMode |= ENABLE_VIRTUAL_TERMINAL_INPUT;
    SetConsoleMode(conin, consoleMode);

    GetConsoleMode(conout, &consoleMode);
    SetConsoleMode(conout, consoleMode | ENABLE_VIRTUAL_TERMINAL_PROCESSING | ENABLE_PROCESSED_OUTPUT);
}

void PrintPortError(const std::string &what, const std::string &portName, const boost::system::error_code &ec)
{
    std::cerr << "\033[31m" << what << " " << portName << "\033[0m" << std::endl;
    std::cerr << "\033[31m" << "error : " << ec.message() << "\033[0m" << std::endl;
}

} // namespace

int wmain(int argc, wchar_t *argv[])
{
    // The only command-line option so far (M1 adds the others); used by CI and packaging.
    if (argc > 1 && (std::wcscmp(argv[1], L"--version") == 0 || std::wcscmp(argv[1], L"-V") == 0))
    {
        std::printf("%s %s\n", APP_NAME, APP_VERSION_FULL);
        return ERROR_SUCCESS;
    }

    boost::system::error_code ec;
    boost::asio::io_context ioctx;
    boost::asio::serial_port serialPort(ioctx);

    SetupConsole();

    while (true)
    {
        auto hWndParent = ::GetForegroundWindow();
        if (hWndParent == nullptr)
            hWndParent = GetConsoleWindow();
        if (!winserial::ui::ShowSettingsDialog(hWndParent))
            return ERROR_CANCELLED;

        ioctx.restart();
        auto cfg = winserial::config::ReadSerialConfig();
        auto portName = std::string("COM") + std::to_string(cfg.Serial);
        if (serialPort.open(portName, ec))
        {
            PrintPortError("can not open", portName, ec);
            continue;
        }
        if (winserial::serial::ApplySettings(serialPort, cfg, ec))
        {
            PrintPortError("can not initialize", portName, ec);
            continue;
        }

        SetConsoleOutputCP(CP_UTF8);
        SetConsoleCP(CP_UTF8);

        std::cout << winserial::app::BannerText();
        std::wstring appTitle = L"WinSerial - " + std::wstring(portName.begin(), portName.end());
        SetConsoleTitleW(appTitle.c_str());

        winserial::app::RunSession(ioctx, serialPort, cfg);
        break;
    }
    return ERROR_SUCCESS;
}
