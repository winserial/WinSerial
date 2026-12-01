// SPDX-License-Identifier: MIT
// winserial --save / --delete / --list
#pragma once

#include "cli/CommandLine.h"

namespace winserial::app
{

int RunSaveProfile(const cli::Options &options);
int RunDeleteProfile(const cli::Options &options);
int RunListProfiles();

} // namespace winserial::app
