// SPDX-License-Identifier: Apache-2.0
// Derived from SerialPortForWindowsTerminal by Zhou-zhi-peng
// (https://github.com/Zhou-zhi-peng/SerialPortForWindowsTerminal), with changes by wjdready.
// Modified by winserial: moved out of WinSerial.cpp; keyword highlighting and echo mode fields,
// About dialog.
#include "ui/Dialogs.h"

#include "config/RegistrySettings.h"
#include "resources/resource.h"
#include "serial/PortList.h"

#include <windowsx.h>

#include <cwchar>
#include <string>

namespace winserial::ui
{

namespace
{

void UpdatePortControl(HWND hDlg)
{
    auto hWndPort = GetDlgItem(hDlg, IDC_COMBO_PORT);
    ComboBox_ResetContent(hWndPort);
    for (const auto &port : serial::GetAllPorts())
    {
        auto index = ComboBox_AddString(hWndPort, port.first.c_str());
        ComboBox_SetItemData(hWndPort, index, port.second);
    }
}

void AddStrings(HWND combo, std::initializer_list<const wchar_t *> items)
{
    for (auto item : items)
        ComboBox_AddString(combo, item);
}

void InitSettingsDialog(HWND hDlg)
{
    CenterParentWindow(hDlg);
    auto cfg = config::ReadSerialConfig();

    auto hWndPort = GetDlgItem(hDlg, IDC_COMBO_PORT);
    UpdatePortControl(hDlg);
    auto portCount = ComboBox_GetCount(hWndPort);
    if (cfg.Serial != 0)
    {
        for (int i = 0; i < portCount; ++i)
        {
            if (static_cast<DWORD>(ComboBox_GetItemData(hWndPort, i)) == cfg.Serial)
            {
                ComboBox_SetCurSel(hWndPort, i);
                break;
            }
        }
    }
    else
    {
        ComboBox_SetCurSel(hWndPort, 0);
    }

    auto hWndBaudRate = GetDlgItem(hDlg, IDC_COMBO_SPEED);
    AddStrings(hWndBaudRate, {L"50", L"75", L"100", L"105", L"300", L"600", L"1200", L"2400", L"4800", L"9600",
                              L"19200", L"38400", L"57600", L"115200", L"128000", L"256000"});
    ComboBox_SetText(hWndBaudRate, std::to_wstring(cfg.BaudRate).c_str());

    auto hWndWordLength = GetDlgItem(hDlg, IDC_COMBO_WORD);
    AddStrings(hWndWordLength, {L"4", L"5", L"6", L"7", L"8", L"9", L"10"});
    ComboBox_SetCurSel(hWndWordLength, static_cast<int>(cfg.WordLength - 4));

    auto hWndStopBit = GetDlgItem(hDlg, IDC_COMBO_STOP);
    AddStrings(hWndStopBit, {L"1", L"1.5", L"2"});
    ComboBox_SetCurSel(hWndStopBit, static_cast<int>(cfg.StopBit));

    auto hWndParity = GetDlgItem(hDlg, IDC_COMBO_PARITY);
    AddStrings(hWndParity, {L"None", L"Odd", L"Even"});
    ComboBox_SetCurSel(hWndParity, static_cast<int>(cfg.Parity));

    auto hWndFlowControl = GetDlgItem(hDlg, IDC_COMBO_FLOW_CONTROL);
    AddStrings(hWndFlowControl, {L"None", L"XON/XOFF", L"RTS/CTS"});
    ComboBox_SetCurSel(hWndFlowControl, static_cast<int>(cfg.FlowControl));

    auto hWndKeywordHighlighting = GetDlgItem(hDlg, IDC_COMBO_HIGHLIGHT);
    AddStrings(hWndKeywordHighlighting, {L"Off", L"On"});
    ComboBox_SetCurSel(hWndKeywordHighlighting, static_cast<int>(cfg.KeywordHighlighting));

    auto hWndEchoMode = GetDlgItem(hDlg, IDC_COMBO_ECHO);
    AddStrings(hWndEchoMode, {L"Off", L"On"});
    ComboBox_SetCurSel(hWndEchoMode, static_cast<int>(cfg.EchoMode));
}

void SaveSettingsDialog(HWND hDlg)
{
    config::SerialConfig cfg;
    auto hWndPort = GetDlgItem(hDlg, IDC_COMBO_PORT);

    wchar_t txtBuffer[32] = {0};
    auto curSel = ComboBox_GetCurSel(hWndPort);
    if (curSel >= 0)
    {
        cfg.Serial = static_cast<DWORD>(ComboBox_GetItemData(hWndPort, curSel));
    }
    else
    {
        // Typed by hand, e.g. "COM12"
        ComboBox_GetText(hWndPort, txtBuffer, 32);
        cfg.Serial = std::wcstoul(txtBuffer + 3, nullptr, 10);
    }
    ComboBox_GetText(GetDlgItem(hDlg, IDC_COMBO_SPEED), txtBuffer, 32);
    cfg.BaudRate = std::wcstoul(txtBuffer, nullptr, 10);
    cfg.WordLength = ComboBox_GetCurSel(GetDlgItem(hDlg, IDC_COMBO_WORD)) + 4;
    cfg.StopBit = ComboBox_GetCurSel(GetDlgItem(hDlg, IDC_COMBO_STOP));
    cfg.Parity = ComboBox_GetCurSel(GetDlgItem(hDlg, IDC_COMBO_PARITY));
    cfg.FlowControl = ComboBox_GetCurSel(GetDlgItem(hDlg, IDC_COMBO_FLOW_CONTROL));
    cfg.EchoMode = ComboBox_GetCurSel(GetDlgItem(hDlg, IDC_COMBO_ECHO));
    cfg.KeywordHighlighting = ComboBox_GetCurSel(GetDlgItem(hDlg, IDC_COMBO_HIGHLIGHT));

    config::WriteSerialConfig(cfg);
}

INT_PTR CALLBACK SettingsProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM)
{
    switch (message)
    {
    case WM_INITDIALOG:
        InitSettingsDialog(hDlg);
        return TRUE;
    case WM_DEVICECHANGE:
        UpdatePortControl(hDlg);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)
        {
            if (LOWORD(wParam) == IDOK)
                SaveSettingsDialog(hDlg);
            EndDialog(hDlg, LOWORD(wParam));
            return TRUE;
        }
        break;
    }
    return FALSE;
}

INT_PTR CALLBACK AboutProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM)
{
    switch (message)
    {
    case WM_INITDIALOG:
        CenterParentWindow(hDlg);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)
        {
            EndDialog(hDlg, LOWORD(wParam));
            return TRUE;
        }
        break;
    }
    return FALSE;
}

} // namespace

void CenterParentWindow(HWND hWnd)
{
    RECT rcDlg;
    ::GetWindowRect(hWnd, &rcDlg);
    RECT rcParent;
    HWND hWndParent = GetParent(hWnd);
    GetClientRect(hWndParent, &rcParent);
    POINT ptParentInScreen{rcParent.left, rcParent.top};
    ::ClientToScreen(hWndParent, &ptParentInScreen);
    SetWindowPos(hWnd, nullptr,
                 ptParentInScreen.x + (rcParent.right - rcParent.left - (rcDlg.right - rcDlg.left)) / 2,
                 ptParentInScreen.y + (rcParent.bottom - rcParent.top - (rcDlg.bottom - rcDlg.top)) / 2, 0, 0,
                 SWP_NOZORDER | SWP_NOSIZE);
}

bool ShowSettingsDialog(HWND parent)
{
    return DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_SETTING_DIALOG), parent, SettingsProc, 1) ==
           IDOK;
}

void ShowAboutDialog(HWND parent)
{
    DialogBoxW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_ABOUTBOX), parent, AboutProc);
}

} // namespace winserial::ui
