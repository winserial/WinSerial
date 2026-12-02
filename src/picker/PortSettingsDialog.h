// SPDX-License-Identifier: MIT
// Ctrl+] p: a Win32 dialog to change the open port's settings (baud rate, frame, flow control,
// Enter, DTR/RTS, paste delay) without closing it.
#pragma once

#include "picker/ProfileForm.h"

#include <string>

namespace winserial::picker
{

// Shows the dialog centered on the terminal window; gives focus back to the terminal when it
// closes. Returns true with `form` updated (and valid) on Apply, false on Cancel. Safe to call
// from a thread other than the session's (the session keeps reading the port meanwhile).
bool ShowPortSettingsDialog(PortSettingsForm &form, const std::string &portName);

} // namespace winserial::picker
