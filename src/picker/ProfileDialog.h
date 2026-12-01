// SPDX-License-Identifier: MIT
// Win32 dialog to choose settings and connect, or to create or edit a profile (from the picker,
// or first thing with --dialog). Placement and focus handling from WinSSH.
#pragma once

#include "picker/ProfileForm.h"

#include <vector>

namespace winserial::picker
{

enum class DialogMode
{
    Connect, // Enter on a port, --dialog: settings, then Connect; "Save as profile" is optional
    New,     // Ctrl+N, Ctrl+S: a new profile
    Edit,    // Ctrl+E: an existing profile (form.originalId)
};

enum class DialogResult
{
    Cancel,
    Save,           // save, back to the picker
    Connect,        // open the port without saving
    SaveAndConnect, // save, then open it
};

// Remembers the window that has focus at startup: in Windows Terminal this is the terminal window
// (GetConsoleWindow() is a hidden pseudo window there). Call once at the start of main().
void CaptureTerminalWindow();

// Shows the dialog centered on the terminal window and brings it to the front; gives focus back
// to the terminal when it closes. `form` is updated with what the user typed. Validation happens
// in the dialog (it stays open until the form is valid or the user cancels).
DialogResult ShowProfileDialog(ProfileForm &form, const std::vector<config::Profile> &existing, DialogMode mode);

} // namespace winserial::picker
