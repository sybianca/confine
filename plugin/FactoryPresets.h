// SPDX-License-Identifier: AGPL-3.0-only
// The factory presets (CONF-41): six per category. Names and
// descriptions come from ui/Strings.h, in the order of strings::kFactoryPresets.
#pragma once

#include <vector>

#include "PresetFile.h"

namespace confine
{

const std::vector<Preset>& factoryPresets();

} // namespace confine
