// SPDX-License-Identifier: Apache-2.0
// Derived from SerialPortForWindowsTerminal by Zhou-zhi-peng
// (https://github.com/Zhou-zhi-peng/SerialPortForWindowsTerminal), with changes by wjdready.
// Modified by winserial: moved out of WinSerial.cpp.
//
// Win32 settings dialog, shown when no port is given on the command line (1.x start).
#pragma once

#include <windows.h>

namespace winserial::ui
{

// Centers a dialog on its parent window's client area.
void CenterParentWindow(HWND hWnd);

// Shows the settings dialog. On OK the settings are saved to the Registry and true is returned.
bool ShowSettingsDialog(HWND parent);

} // namespace winserial::ui
