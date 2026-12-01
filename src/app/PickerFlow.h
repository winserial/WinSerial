// SPDX-License-Identifier: MIT
// `winserial` with no port or profile: the picker and the profile dialog (docs/PLAN.md 6.3).
#pragma once

#include "cli/CommandLine.h"

namespace winserial::app
{

// Shows the picker until the user opens a port (returns the session's exit code) or quits (0).
// With `dialogFirst` (--dialog, the 1.x start) the new-profile dialog opens first, filled with the
// last connection; Cancel there exits. Command-line options such as --highlight apply to the port
// opened from the picker.
int RunPicker(const cli::Options &flags, bool dialogFirst);

} // namespace winserial::app
