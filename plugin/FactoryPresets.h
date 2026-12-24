// SPDX-License-Identifier: AGPL-3.0-only
// The factory presets (plan J3, D8): the eight of the mockup, provisional until CONF-41. Names and
// descriptions come from ui/Strings.h, in the order of strings::kFactoryPresets.
#pragma once

#include <vector>

#include "PresetFile.h"

namespace confine
{

const std::vector<Preset>& factoryPresets();

} // namespace confine
