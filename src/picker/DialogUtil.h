// SPDX-License-Identifier: MIT
// Helpers shared by the Win32 dialogs (profile dialog, port settings in a session): control text,
// combo boxes, tooltips, and placement on the terminal window.
#pragma once

#include <windows.h>

#include <initializer_list>
#include <string>

namespace winserial::picker::dialog
{

inline constexpr const wchar_t *kBauds[] = {L"300",     L"1200",    L"2400",    L"4800",   L"9600",
                                            L"19200",   L"38400",   L"57600",   L"115200", L"230400",
                                            L"460800",  L"921600",  L"1000000", L"2000000", L"3000000"};
inline constexpr const wchar_t *kDataBits[] = {L"5", L"6", L"7", L"8"};
inline constexpr const wchar_t *kParity[] = {L"None", L"Odd", L"Even", L"Mark", L"Space"};
inline constexpr const wchar_t *kStopBits[] = {L"1", L"1.5", L"2"};
inline constexpr const wchar_t *kFlow[] = {L"None", L"XON/XOFF", L"RTS/CTS"};
inline constexpr const wchar_t *kEnter[] = {L"CR", L"LF", L"CR LF"};

// The window that had focus at startup: in Windows Terminal, the terminal window.
HWND &TerminalWindow();

// Common controls for tooltips; safe to call more than once.
void InitDialogControls();

std::string GetText(HWND dlg, int id); // UTF-8
void SetText(HWND dlg, int id, const std::string &utf8);
void SetCue(HWND dlg, int id, const wchar_t *text);
int Selection(HWND dlg, int id);

template <size_t N>
void FillCombo(HWND dlg, int id, const wchar_t *const (&items)[N], int selected)
{
    for (const wchar_t *item : items)
        ::SendDlgItemMessageW(dlg, id, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item));
    ::SendDlgItemMessageW(dlg, id, CB_SETCURSEL, static_cast<WPARAM>(selected), 0);
}

// Windows only lets the foreground process move focus to another window; attaching to the
// foreground thread's input makes SetForegroundWindow work from a console app in Windows Terminal.
void BringToFront(HWND hwnd);

// Centers the dialog on the terminal window, kept inside that monitor's work area.
void CenterOnTerminal(HWND dlg);

// A tooltip window owned by the dialog (destroyed with it), or null.
HWND CreateTooltips(HWND dlg);
// Hover help for the controls in `ids` (labels need SS_NOTIFY to receive the mouse).
void AddTooltip(HWND dlg, HWND tip, std::initializer_list<int> ids, const wchar_t *text);

// Shows `message` in the error label (red, see ErrorColor) and selects the control's text.
void ShowError(HWND dlg, int errorLabel, int control, const std::string &message);
// WM_CTLCOLORSTATIC for the error label: red text. Returns 0 for other controls.
INT_PTR ErrorColor(HWND dlg, int errorLabel, WPARAM wp, LPARAM lp);

} // namespace winserial::picker::dialog
