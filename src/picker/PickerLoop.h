// SPDX-License-Identifier: MIT
// Runs the picker on the console until an action leaves it.
#pragma once

#include "picker/PickerModel.h"
#include "picker/PickerView.h"

#include <functional>
#include <string>

namespace winserial::picker
{

// Called about once a second while no key is pressed; returns true when the model changed (e.g. a
// USB adapter was plugged in) and the picker must be redrawn.
using RefreshFn = std::function<bool()>;

// Draws the picker and reads keys (console must be in raw VT input mode, alternate screen entered).
// Redraws on every key, on window resize and when `refresh` reports a change. The returned
// Action's item points into `model` and stays valid until the model's data changes again.
Action RunPickerLoop(PickerModel &model, PickerView &view, const RefreshFn &refresh = {});

// Puts keys back into the console input queue (e.g. Action::rest before connecting), so the
// next reader gets what the user typed ahead.
void PushBackKeys(const std::string &utf8);

} // namespace winserial::picker
