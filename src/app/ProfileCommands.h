// SPDX-License-Identifier: MIT
// winserial --save / --delete / --list / --wt-install / --wt-uninstall
#pragma once

#include "cli/CommandLine.h"

namespace winserial::app
{

int RunSaveProfile(const cli::Options &options);
int RunDeleteProfile(const cli::Options &options);
int RunListProfiles();
int RunWtInstall();
int RunWtUninstall();

} // namespace winserial::app
