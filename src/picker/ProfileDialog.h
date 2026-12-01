// SPDX-License-Identifier: MIT
// Win32 dialog to create or edit a profile (from the picker, or first thing with --dialog).
// Placement and focus handling from WinSSH.
#pragma once

#include "picker/ProfileForm.h"

#include <vector>

namespace winserial::picker
{

enum class DialogResult
{
    Cancel,
    Save,           // save, back to the picker
    Connect,        // open the port without saving
    SaveAndConnect, // Enter
};

// Remembers the window that has focus at startup: in Windows Terminal this is the terminal window
// (GetConsoleWindow() is a hidden pseudo window there). Call once at the start of main().
void CaptureTerminalWindow();

// Shows the dialog centered on the terminal window and brings it to the front; gives focus back
// to the terminal when it closes. `form` is updated with what the user typed. Validation happens
// in the dialog (it stays open until the form is valid or the user cancels).
DialogResult ShowProfileDialog(ProfileForm &form, const std::vector<config::Profile> &existing);

} // namespace winserial::picker
