// SPDX-License-Identifier: MIT
#include "picker/PortSettingsDialog.h"

#include "picker/DialogUtil.h"
#include "resources/resource.h"
#include "util/Utf8.h"

#include <windows.h>

#include <algorithm>

namespace winserial::picker
{
namespace
{

using namespace dialog;

struct Context
{
    PortSettingsForm *form = nullptr;
    std::string portName;
    bool applied = false;
};

// With RTS/CTS flow control the driver drives RTS.
void UpdateRts(HWND dlg)
{
    const bool handshake = Selection(dlg, IDC_PS_FLOW) == static_cast<int>(serial::FlowControl::RtsCts);
    ::EnableWindow(::GetDlgItem(dlg, IDC_PS_RTS), handshake ? FALSE : TRUE);
}

void Load(HWND dlg, const PortSettingsForm &f)
{
    for (const wchar_t *b : kBauds)
        ::SendDlgItemMessageW(dlg, IDC_PS_BAUD, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(b));
    SetText(dlg, IDC_PS_BAUD, f.baud);
    FillCombo(dlg, IDC_PS_DATABITS, kDataBits, std::clamp(f.dataBits, 5, 8) - 5);
    FillCombo(dlg, IDC_PS_PARITY, kParity, static_cast<int>(f.parity));
    FillCombo(dlg, IDC_PS_STOPBITS, kStopBits, static_cast<int>(f.stopBits));
    FillCombo(dlg, IDC_PS_FLOW, kFlow, static_cast<int>(f.flow));
    FillCombo(dlg, IDC_PS_ENTER, kEnter, static_cast<int>(f.enter));
    ::CheckDlgButton(dlg, IDC_PS_DTR, f.dtr ? BST_CHECKED : BST_UNCHECKED);
    ::CheckDlgButton(dlg, IDC_PS_RTS, f.rts ? BST_CHECKED : BST_UNCHECKED);
    SetText(dlg, IDC_PS_PASTE, f.pasteDelay);
    UpdateRts(dlg);
}

void Read(HWND dlg, PortSettingsForm &f)
{
    f.baud = GetText(dlg, IDC_PS_BAUD);
    f.dataBits = Selection(dlg, IDC_PS_DATABITS) + 5;
    f.parity = static_cast<serial::Parity>(std::max(0, Selection(dlg, IDC_PS_PARITY)));
    f.stopBits = static_cast<serial::StopBits>(std::max(0, Selection(dlg, IDC_PS_STOPBITS)));
    f.flow = static_cast<serial::FlowControl>(std::max(0, Selection(dlg, IDC_PS_FLOW)));
    f.enter = static_cast<serial::EnterMode>(std::max(0, Selection(dlg, IDC_PS_ENTER)));
    f.dtr = ::IsDlgButtonChecked(dlg, IDC_PS_DTR) == BST_CHECKED;
    f.rts = ::IsDlgButtonChecked(dlg, IDC_PS_RTS) == BST_CHECKED;
    f.pasteDelay = GetText(dlg, IDC_PS_PASTE);
}

int ControlFor(int field)
{
    switch (field)
    {
    case kFieldBaud: return IDC_PS_BAUD;
    case kFieldDataBits: return IDC_PS_DATABITS;
    case kFieldStopBits: return IDC_PS_STOPBITS;
    case kFieldPasteDelay: return IDC_PS_PASTE;
    default: return 0;
    }
}

void AddTooltips(HWND dlg)
{
    HWND tip = CreateTooltips(dlg);
    if (!tip)
        return;
    AddTooltip(dlg, tip, {IDC_PS_DTR, IDC_PS_RTS},
               L"Some boards reset, or stay in reset, while DTR or RTS is on.\n"
               L"Ctrl+] d and Ctrl+] s toggle them during the session.");
    AddTooltip(dlg, tip, {IDC_PS_PASTE_LABEL, IDC_PS_PASTE},
               L"For devices that lose characters when you paste (small receive buffer). 0 = no pause.");
}

INT_PTR CALLBACK DialogProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
{
    auto *ctx = reinterpret_cast<Context *>(::GetWindowLongPtrW(dlg, DWLP_USER));
    switch (msg)
    {
    case WM_INITDIALOG:
        ctx = reinterpret_cast<Context *>(lp);
        ::SetWindowLongPtrW(dlg, DWLP_USER, reinterpret_cast<LONG_PTR>(ctx));
        ::SetWindowTextW(dlg, util::Utf8ToWide("WinSerial: " + ctx->portName + " settings").c_str());
        Load(dlg, *ctx->form);
        AddTooltips(dlg);
        CenterOnTerminal(dlg);
        BringToFront(dlg);
        ::SetFocus(::GetDlgItem(dlg, IDC_PS_BAUD));
        return FALSE; // focus set above
    case WM_CTLCOLORSTATIC:
        return ErrorColor(dlg, IDC_PS_ERROR, wp, lp);
    case WM_COMMAND:
        if (!ctx)
            return FALSE;
        switch (LOWORD(wp))
        {
        case IDC_PS_FLOW:
            if (HIWORD(wp) == CBN_SELCHANGE)
                UpdateRts(dlg);
            return TRUE;
        case IDOK:
        {
            PortSettingsForm f = *ctx->form;
            Read(dlg, f);
            if (const auto err = ValidatePortSettings(f))
            {
                ShowError(dlg, IDC_PS_ERROR, ControlFor(err->field), err->message);
                return TRUE;
            }
            *ctx->form = f;
            ctx->applied = true;
            ::EndDialog(dlg, 1);
            return TRUE;
        }
        case IDCANCEL: ::EndDialog(dlg, 0); return TRUE;
        default: return FALSE;
        }
    default:
        return FALSE;
    }
}

} // namespace

bool ShowPortSettingsDialog(PortSettingsForm &form, const std::string &portName)
{
    InitDialogControls();
    Context ctx;
    ctx.form = &form;
    ctx.portName = portName;
    // No owner, as the profile dialog: the terminal window belongs to another process.
    ::DialogBoxParamW(::GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_PORT_SETTINGS), nullptr, DialogProc,
                      reinterpret_cast<LPARAM>(&ctx));
    BringToFront(TerminalWindow());
    return ctx.applied;
}

} // namespace winserial::picker
