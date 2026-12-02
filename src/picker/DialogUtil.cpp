// SPDX-License-Identifier: MIT
#include "picker/DialogUtil.h"

#include "util/Utf8.h"

#include <commctrl.h>

#include <algorithm>

#pragma comment(lib, "comctl32.lib")

namespace winserial::picker::dialog
{

HWND &TerminalWindow()
{
    static HWND terminal = nullptr;
    return terminal;
}

void InitDialogControls()
{
    static const bool ready = [] {
        INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_STANDARD_CLASSES | ICC_BAR_CLASSES}; // tooltips
        return ::InitCommonControlsEx(&icc) != FALSE;
    }();
    (void)ready;
}

std::string GetText(HWND dlg, int id)
{
    HWND ctl = ::GetDlgItem(dlg, id);
    const int len = ::GetWindowTextLengthW(ctl);
    std::wstring w(static_cast<size_t>(len) + 1, L'\0');
    ::GetWindowTextW(ctl, w.data(), len + 1);
    w.resize(static_cast<size_t>(len));
    return util::WideToUtf8(w);
}

void SetText(HWND dlg, int id, const std::string &utf8)
{
    ::SetDlgItemTextW(dlg, id, util::Utf8ToWide(utf8).c_str());
}

void SetCue(HWND dlg, int id, const wchar_t *text)
{
    ::SendDlgItemMessageW(dlg, id, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(text));
}

int Selection(HWND dlg, int id)
{
    return static_cast<int>(::SendDlgItemMessageW(dlg, id, CB_GETCURSEL, 0, 0));
}

void BringToFront(HWND hwnd)
{
    if (!hwnd || !::IsWindow(hwnd))
        return;
    HWND fg = ::GetForegroundWindow();
    const DWORD me = ::GetCurrentThreadId();
    const DWORD fgThread = fg ? ::GetWindowThreadProcessId(fg, nullptr) : 0;
    const bool attach = fgThread && fgThread != me && ::AttachThreadInput(me, fgThread, TRUE);
    ::ShowWindow(hwnd, ::IsIconic(hwnd) ? SW_RESTORE : SW_SHOW);
    ::BringWindowToTop(hwnd);
    ::SetForegroundWindow(hwnd);
    if (attach)
        ::AttachThreadInput(me, fgThread, FALSE);
}

void CenterOnTerminal(HWND dlg)
{
    RECT dr{};
    ::GetWindowRect(dlg, &dr);
    RECT anchor{};
    HMONITOR mon = nullptr;
    const HWND terminal = TerminalWindow();
    if (terminal && ::IsWindow(terminal) && ::IsWindowVisible(terminal) && !::IsIconic(terminal))
    {
        ::GetWindowRect(terminal, &anchor);
        mon = ::MonitorFromWindow(terminal, MONITOR_DEFAULTTONEAREST);
    }
    else
    {
        POINT pt{};
        ::GetCursorPos(&pt);
        mon = ::MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    }
    MONITORINFO mi{sizeof(mi)};
    ::GetMonitorInfoW(mon, &mi);
    if (anchor.right <= anchor.left)
        anchor = mi.rcWork;
    const int w = dr.right - dr.left;
    const int h = dr.bottom - dr.top;
    int x = anchor.left + ((anchor.right - anchor.left) - w) / 2;
    int y = anchor.top + ((anchor.bottom - anchor.top) - h) / 2;
    x = std::max(static_cast<int>(mi.rcWork.left), std::min(x, static_cast<int>(mi.rcWork.right) - w));
    y = std::max(static_cast<int>(mi.rcWork.top), std::min(y, static_cast<int>(mi.rcWork.bottom) - h));
    ::SetWindowPos(dlg, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

HWND CreateTooltips(HWND dlg)
{
    HWND tip = ::CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                                 CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, dlg, nullptr,
                                 ::GetModuleHandleW(nullptr), nullptr);
    if (!tip)
        return nullptr;
    ::SendMessageW(tip, TTM_SETMAXTIPWIDTH, 0, 320); // wrap long text
    ::SendMessageW(tip, TTM_SETDELAYTIME, TTDT_AUTOPOP, 20000);
    return tip;
}

void AddTooltip(HWND dlg, HWND tip, std::initializer_list<int> ids, const wchar_t *text)
{
    for (int id : ids)
    {
        TOOLINFOW ti{};
        ti.cbSize = sizeof(ti);
        ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        ti.hwnd = dlg;
        ti.uId = reinterpret_cast<UINT_PTR>(::GetDlgItem(dlg, id));
        ti.lpszText = const_cast<wchar_t *>(text);
        ::SendMessageW(tip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
    }
}

void ShowError(HWND dlg, int errorLabel, int control, const std::string &message)
{
    SetText(dlg, errorLabel, message);
    if (control)
    {
        ::SetFocus(::GetDlgItem(dlg, control));
        ::SendDlgItemMessageW(dlg, control, EM_SETSEL, 0, -1);
    }
}

INT_PTR ErrorColor(HWND dlg, int errorLabel, WPARAM wp, LPARAM lp)
{
    if (reinterpret_cast<HWND>(lp) != ::GetDlgItem(dlg, errorLabel))
        return 0;
    HDC dc = reinterpret_cast<HDC>(wp);
    ::SetTextColor(dc, RGB(192, 0, 0));
    ::SetBkMode(dc, TRANSPARENT);
    return reinterpret_cast<INT_PTR>(::GetSysColorBrush(COLOR_BTNFACE));
}

} // namespace winserial::picker::dialog
