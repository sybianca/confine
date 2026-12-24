// SPDX-License-Identifier: AGPL-3.0-only
// The values are those of docs/ui/mockup.html; what a preset does not set is the parameter default.
#include "FactoryPresets.h"

#include <initializer_list>
#include <utility>

#include "Strings.h"

namespace confine
{
namespace
{
using Settings = std::initializer_list<std::pair<Param, double>>;
constexpr int kPresetsPerCategory = 2;

Preset make (std::size_t index, Settings settings)
{
    const auto& text = ui::strings::kFactoryPresets[index];
    Preset preset;
    preset.name = juce::String::fromUTF8 (text.name);
    preset.description = juce::String::fromUTF8 (text.description);
    preset.category = static_cast<int> (index) / kPresetsPerCategory;
    for (const auto& [param, value] : settings)
        preset.values[indexOf (param)] = value;
    return preset;
}
} // namespace

const std::vector<Preset>& factoryPresets()
{
    using P = Param;
    static const std::vector<Preset> presets {
        // Spaces
        make (0, {}),
        make (1, { { P::size, 38.0 }, { P::decay, 0.9 }, { P::density, 100.0 }, { P::spread, 85.0 },
                   { P::preDelay, 8.0 }, { P::width, 140.0 } }),
        // Echoes
        make (2, { { P::size, 500.0 }, { P::spread, 22.0 }, { P::density, 25.0 }, { P::decay, 7.0 }, { P::preDelay, 0.0 } }),
        make (3, { { P::size, 500.0 }, { P::spread, 0.0 }, { P::density, 0.0 }, { P::decay, 6.0 }, { P::preDelay, 0.0 } }),
        // Swells
        make (4, { { P::shape, -100.0 }, { P::decay, 3.0 }, { P::preDelay, 0.0 }, { P::mix, 60.0 } }),
        make (5, { { P::shape, 70.0 }, { P::decay, 14.0 }, { P::size, 700.0 } }),
        // Endless
        make (6, { { P::decay, 60.0 }, { P::size, 900.0 }, { P::density, 100.0 }, { P::spread, 90.0 } }),
        make (7, { { P::decay, 30.0 }, { P::size, 600.0 }, { P::density, 100.0 }, { P::modDepth, 14.0 } }),
    };
    static_assert (ui::strings::kFactoryPresets.size() == 8);
    return presets;
}

} // namespace confine
