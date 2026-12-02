// SPDX-License-Identifier: MIT
// winserial --init-rules / --check-rules / --test-rules
#pragma once

#include "cli/CommandLine.h"

namespace winserial::app
{

int RunInitRules();
int RunCheckRules(const cli::Options &options);
int RunTestRules(const cli::Options &options);

} // namespace winserial::app
