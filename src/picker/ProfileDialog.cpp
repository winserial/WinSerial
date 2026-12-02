// SPDX-License-Identifier: MIT
#include "picker/ProfileDialog.h"

#include "picker/DialogUtil.h"
#include "resources/resource.h"
#include "serial/PortList.h"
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
    ProfileForm *form = nullptr;
    const std::vector<config::Profile> *existing = nullptr;
    DialogMode mode = DialogMode::New;
    DialogResult result = DialogResult::Cancel;
    bool nameFollowsPort = false; // not an existing profile: the name is the port until you type one
    bool idFollowsName = false;   // not an existing profile: the id is derived from the name as you type
    bool settingName = false;     // the name box is being set by code, not typed
    bool settingId = false;       // the id box is being set by code, not typed
};

// Port list entries ("USB Serial Port (COM3)"), keeping what is typed in the box.
void FillPorts(HWND dlg)
{
    HWND combo = ::GetDlgItem(dlg, IDC_PF_PORT);
    const std::string current = GetText(dlg, IDC_PF_PORT);
    ::SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    for (const auto &p : serial::ListPorts())
        ::SendMessageW(combo, CB_ADDSTRING, 0,
                       reinterpret_cast<LPARAM>(util::Utf8ToWide(serial::DisplayName(p)).c_str()));
    SetText(dlg, IDC_PF_PORT, current);
}

void SetId(HWND dlg, Context &ctx, const std::string &id)
{
    ctx.settingId = true;
    SetText(dlg, IDC_PF_ID, id);
    ctx.settingId = false;
}

// The id follows the name, or the port while the name is empty.
void FollowName(HWND dlg, Context &ctx)
{
    if (!ctx.idFollowsName)
        return;
    std::string source = GetText(dlg, IDC_PF_NAME);
    if (source.find_first_not_of(" \t") == std::string::npos)
        source = PortFromText(GetText(dlg, IDC_PF_PORT));
    SetId(dlg, ctx, source.empty() ? std::string() : SuggestId(source, *ctx.existing));
}

// The name follows the port ("COM3") until the user types a name; the id follows the name.
void FollowPort(HWND dlg, Context &ctx)
{
    if (ctx.nameFollowsPort)
    {
        ctx.settingName = true;
        SetText(dlg, IDC_PF_NAME, PortFromText(GetText(dlg, IDC_PF_PORT)));
        ctx.settingName = false;
    }
    FollowName(dlg, ctx);
}

// "with times on each line" only means something when the log is on.
void UpdateLog(HWND dlg)
{
    const bool on = ::IsDlgButtonChecked(dlg, IDC_PF_LOG) == BST_CHECKED;
    ::EnableWindow(::GetDlgItem(dlg, IDC_PF_LOG_TIMES), on ? TRUE : FALSE);
}

bool SavingProfile(HWND dlg)
{
    return ::IsDlgButtonChecked(dlg, IDC_PF_SAVE_AS) == BST_CHECKED;
}

// The name and id only matter when "Save as profile" is checked. In profile mode, unchecking it
// turns the dialog into a plain connect: Save is disabled and Save & Connect becomes Connect.
void UpdateSaveAs(HWND dlg, const Context &ctx)
{
    const bool saving = SavingProfile(dlg);
    for (int id : {IDC_PF_NAME, IDC_PF_ID_LABEL, IDC_PF_ID})
        ::EnableWindow(::GetDlgItem(dlg, id), saving ? TRUE : FALSE);
    if (ctx.mode == DialogMode::Connect)
        return;
    ::EnableWindow(::GetDlgItem(dlg, IDC_PF_SAVE), saving ? TRUE : FALSE);
    ::SetDlgItemTextW(dlg, IDOK, saving ? L"Save && C&onnect" : L"&Connect");
}

// Sets up one mode: the check box (off to connect, on for a profile), the buttons, the title.
void SetupMode(HWND dlg, const Context &ctx)
{
    const bool connect = ctx.mode == DialogMode::Connect;
    ::CheckDlgButton(dlg, IDC_PF_SAVE_AS, connect ? BST_UNCHECKED : BST_CHECKED);
    ::ShowWindow(::GetDlgItem(dlg, IDC_PF_SAVE), connect ? SW_HIDE : SW_SHOW);
    ::SetDlgItemTextW(dlg, IDOK, connect ? L"&Connect" : L"Save && C&onnect");
    if (connect)
        ::SetWindowTextW(dlg, L"WinSerial: connect");
    else if (ctx.mode == DialogMode::Edit)
        ::SetWindowTextW(dlg, util::Utf8ToWide("WinSerial: profile " + ctx.form->originalId).c_str());
    else
        ::SetWindowTextW(dlg, L"WinSerial: new profile");
    UpdateSaveAs(dlg, ctx);
}

// The tooltip window is owned by the dialog and destroyed with it.
void AddTooltips(HWND dlg)
{
    HWND tip = CreateTooltips(dlg);
    if (!tip)
        return;
    AddTooltip(dlg, tip, {IDC_PF_NAME},
               L"Profile display name, shown in the picker and the tab title. It follows the port until you change it.");
    AddTooltip(dlg, tip, {IDC_PF_SAVE_AS},
               L"Also save these settings as a profile, to open them later from the picker or with winserial <ID>.");
    AddTooltip(dlg, tip, {IDC_PF_ID_LABEL, IDC_PF_ID},
               L"Short name to open it from any terminal: winserial <ID>.\n"
               L"Letters, digits, '.', '_' and '-'. For a new profile it follows the name until you change it.");
    AddTooltip(dlg, tip, {IDC_PF_HIGHLIGHT_LABEL, IDC_PF_HIGHLIGHT},
               L"Rule sets from %APPDATA%\\WinSerial\\highlight.json, e.g. default,kernel.\n"
               L"Empty = default. winserial --init-rules creates a starter file.");
    AddTooltip(dlg, tip, {IDC_PF_LOG, IDC_PF_LOG_TIMES},
               L"What the device sends, as plain text, in %LOCALAPPDATA%\\WinSerial\\logs.\n"
               L"Ctrl+] l turns it on and off during the session.");
    AddTooltip(dlg, tip, {IDC_PF_SCREEN_TIMES}, L"[HH:MM:SS.mmm] at the start of each line. Ctrl+] t turns it on and off.");
    AddTooltip(dlg, tip, {IDC_PF_ON_CONNECT_LABEL, IDC_PF_ON_CONNECT},
               L"Commands typed to the device once the port is open and the device is quiet,\n"
               L"one per line, each followed by Enter. Only on the first open, not after a reconnect.");
}

void Load(HWND dlg, Context &ctx)
{
    const ProfileForm &f = *ctx.form;
    SetText(dlg, IDC_PF_NAME, f.name);
    SetId(dlg, ctx, f.id);
    FillPorts(dlg);
    SetText(dlg, IDC_PF_PORT, f.port);
    for (const wchar_t *b : kBauds)
        ::SendDlgItemMessageW(dlg, IDC_PF_BAUD, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(b));
    SetText(dlg, IDC_PF_BAUD, f.baud);
    FillCombo(dlg, IDC_PF_DATABITS, kDataBits, std::clamp(f.dataBits, 5, 8) - 5);
    FillCombo(dlg, IDC_PF_PARITY, kParity, static_cast<int>(f.parity));
    FillCombo(dlg, IDC_PF_STOPBITS, kStopBits, static_cast<int>(f.stopBits));
    FillCombo(dlg, IDC_PF_FLOW, kFlow, static_cast<int>(f.flow));
    FillCombo(dlg, IDC_PF_ENTER, kEnter, static_cast<int>(f.enter));
    ::CheckDlgButton(dlg, IDC_PF_ECHO, f.localEcho ? BST_CHECKED : BST_UNCHECKED);
    ::CheckDlgButton(dlg, IDC_PF_RECONNECT, f.autoReconnect ? BST_CHECKED : BST_UNCHECKED);
    ::CheckDlgButton(dlg, IDC_PF_SCREEN_TIMES, f.screenTimestamps ? BST_CHECKED : BST_UNCHECKED);
    ::CheckDlgButton(dlg, IDC_PF_LOG, f.logEnabled ? BST_CHECKED : BST_UNCHECKED);
    ::CheckDlgButton(dlg, IDC_PF_LOG_TIMES, f.logTimestamps ? BST_CHECKED : BST_UNCHECKED);
    UpdateLog(dlg);
    SetText(dlg, IDC_PF_HIGHLIGHT, f.highlight);
    SetText(dlg, IDC_PF_ON_CONNECT, f.onConnect);

    SetCue(dlg, IDC_PF_NAME, L"e.g. Pi4 console");
    SetCue(dlg, IDC_PF_ID, L"from the name");
    SetCue(dlg, IDC_PF_HIGHLIGHT, L"default");
}

void Read(HWND dlg, ProfileForm &f)
{
    f.name = GetText(dlg, IDC_PF_NAME);
    f.id = GetText(dlg, IDC_PF_ID);
    f.port = GetText(dlg, IDC_PF_PORT);
    f.baud = GetText(dlg, IDC_PF_BAUD);
    f.dataBits = Selection(dlg, IDC_PF_DATABITS) + 5;
    f.parity = static_cast<serial::Parity>(std::max(0, Selection(dlg, IDC_PF_PARITY)));
    f.stopBits = static_cast<serial::StopBits>(std::max(0, Selection(dlg, IDC_PF_STOPBITS)));
    f.flow = static_cast<serial::FlowControl>(std::max(0, Selection(dlg, IDC_PF_FLOW)));
    f.enter = static_cast<serial::EnterMode>(std::max(0, Selection(dlg, IDC_PF_ENTER)));
    f.localEcho = ::IsDlgButtonChecked(dlg, IDC_PF_ECHO) == BST_CHECKED;
    f.autoReconnect = ::IsDlgButtonChecked(dlg, IDC_PF_RECONNECT) == BST_CHECKED;
    f.screenTimestamps = ::IsDlgButtonChecked(dlg, IDC_PF_SCREEN_TIMES) == BST_CHECKED;
    f.logEnabled = ::IsDlgButtonChecked(dlg, IDC_PF_LOG) == BST_CHECKED;
    f.logTimestamps = ::IsDlgButtonChecked(dlg, IDC_PF_LOG_TIMES) == BST_CHECKED;
    f.highlight = GetText(dlg, IDC_PF_HIGHLIGHT);
    f.onConnect = GetText(dlg, IDC_PF_ON_CONNECT);
}

int ControlFor(int field)
{
    switch (field)
    {
    case kFieldId: return IDC_PF_ID;
    case kFieldPort: return IDC_PF_PORT;
    case kFieldBaud: return IDC_PF_BAUD;
    case kFieldDataBits: return IDC_PF_DATABITS;
    case kFieldStopBits: return IDC_PF_STOPBITS;
    case kFieldHighlight: return IDC_PF_HIGHLIGHT;
    default: return 0;
    }
}

// Validates and closes with `result`, or shows the problem and keeps the dialog open.
void Finish(HWND dlg, Context &ctx, DialogResult result)
{
    Read(dlg, *ctx.form);
    const bool forSave = result != DialogResult::Connect;
    if (const auto err = ValidateForm(*ctx.form, *ctx.existing, forSave))
    {
        ShowError(dlg, IDC_PF_ERROR, ControlFor(err->field), err->message);
        return;
    }
    ctx.result = result;
    ::EndDialog(dlg, 1);
}

// The default button: Connect (connect mode, saving first if the box is checked) or Save & Connect.
void FinishDefault(HWND dlg, Context &ctx)
{
    Finish(dlg, ctx, SavingProfile(dlg) ? DialogResult::SaveAndConnect : DialogResult::Connect);
}

INT_PTR CALLBACK DialogProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
{
    auto *ctx = reinterpret_cast<Context *>(::GetWindowLongPtrW(dlg, DWLP_USER));
    switch (msg)
    {
    case WM_INITDIALOG:
    {
        ctx = reinterpret_cast<Context *>(lp);
        ::SetWindowLongPtrW(dlg, DWLP_USER, reinterpret_cast<LONG_PTR>(ctx));
        Load(dlg, *ctx);
        if (ctx->mode != DialogMode::Edit)
        {
            ctx->idFollowsName = true;
            ctx->nameFollowsPort = ctx->form->name.empty() ||
                                   ctx->form->name == PortFromText(ctx->form->port);
            FollowPort(dlg, *ctx);
        }
        SetupMode(dlg, *ctx);
        AddTooltips(dlg);
        CenterOnTerminal(dlg);
        BringToFront(dlg);
        ::SetFocus(::GetDlgItem(dlg, IDC_PF_PORT));
        return FALSE; // focus set above
    }
    case WM_DEVICECHANGE:
        // A USB adapter was plugged in or removed: refresh the port list.
        FillPorts(dlg);
        return TRUE;
    case WM_CTLCOLORSTATIC:
        return ErrorColor(dlg, IDC_PF_ERROR, wp, lp);
    case WM_COMMAND:
        if (!ctx)
            return FALSE;
        switch (LOWORD(wp))
        {
        case IDC_PF_NAME:
            if (HIWORD(wp) == EN_CHANGE)
            {
                // Typed by the user: it no longer follows the port.
                if (!ctx->settingName)
                    ctx->nameFollowsPort = false;
                FollowName(dlg, *ctx);
            }
            return TRUE;
        case IDC_PF_SAVE_AS:
            if (HIWORD(wp) == BN_CLICKED)
                UpdateSaveAs(dlg, *ctx);
            return TRUE;
        case IDC_PF_LOG:
            if (HIWORD(wp) == BN_CLICKED)
                UpdateLog(dlg);
            return TRUE;
        case IDC_PF_PORT:
            if (HIWORD(wp) == CBN_EDITCHANGE || HIWORD(wp) == CBN_SELCHANGE)
            {
                // The edit box gets the selected text only after CBN_SELCHANGE has been handled.
                ::PostMessageW(dlg, WM_APP, 0, 0);
            }
            return TRUE;
        case IDC_PF_ID:
            // Typed by the user: it no longer follows the name.
            if (HIWORD(wp) == EN_CHANGE && !ctx->settingId)
                ctx->idFollowsName = false;
            return TRUE;
        case IDC_PF_SAVE: Finish(dlg, *ctx, DialogResult::Save); return TRUE;
        case IDOK: FinishDefault(dlg, *ctx); return TRUE;
        case IDCANCEL:
            ctx->result = DialogResult::Cancel;
            ::EndDialog(dlg, 0);
            return TRUE;
        default: return FALSE;
        }
    case WM_APP:
        if (ctx)
            FollowPort(dlg, *ctx);
        return TRUE;
    default:
        return FALSE;
    }
}

} // namespace

void CaptureTerminalWindow()
{
    TerminalWindow() = ::GetForegroundWindow();
}

DialogResult ShowProfileDialog(ProfileForm &form, const std::vector<config::Profile> &existing, DialogMode mode)
{
    InitDialogControls();
    Context ctx;
    ctx.form = &form;
    ctx.existing = &existing;
    ctx.mode = mode;
    // No owner: the terminal window belongs to another process (Windows Terminal), and a
    // cross-process owner can block input. The dialog is centered on it and brought to the front.
    ::DialogBoxParamW(::GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_PROFILE), nullptr, DialogProc,
                      reinterpret_cast<LPARAM>(&ctx));
    BringToFront(TerminalWindow());
    return ctx.result;
}

} // namespace winserial::picker
