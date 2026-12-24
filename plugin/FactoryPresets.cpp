// SPDX-License-Identifier: AGPL-3.0-only
// Six per category (CONF-41). What a preset does not set is the parameter default; Output evens out
// their loudness.
#include "FactoryPresets.h"

#include <initializer_list>
#include <utility>

#include "Strings.h"

namespace confine
{
namespace
{
using Settings = std::initializer_list<std::pair<Param, double>>;
constexpr int kPresetsPerCategory = 6;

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
        make (0, {}), // the defaults
        make (1, { { P::size, 38.0 }, { P::decay, 0.9 }, { P::density, 100.0 }, { P::spread, 85.0 }, { P::preDelay, 8.0 }, { P::width, 140.0 }, { P::output, -2.5 } }),
        make (2, { { P::size, 160.0 }, { P::decay, 2.8 }, { P::density, 95.0 }, { P::spread, 70.0 }, { P::preDelay, 20.0 }, { P::highDecay, 70.0 }, { P::output, -1.5 } }),
        make (3, { { P::size, 90.0 }, { P::decay, 1.8 }, { P::density, 65.0 }, { P::spread, 30.0 }, { P::preDelay, 5.0 }, { P::highDecay, 75.0 }, { P::output, -2.0 } }),
        make (4, { { P::size, 55.0 }, { P::decay, 2.2 }, { P::density, 60.0 }, { P::spread, 45.0 }, { P::highDecay, 90.0 }, { P::lowCut, 250.0 }, { P::sweep, 25.0 }, { P::sweepRate, 0.6 }, { P::sweepRes, 60.0 }, { P::output, -1.5 } }),
        make (5, { { P::size, 240.0 }, { P::decay, 5.0 }, { P::density, 90.0 }, { P::highDecay, 30.0 }, { P::highCut, 4000.0 }, { P::heat, 20.0 }, { P::preDelay, 15.0 }, { P::output, -1.0 } }),
        // Echoes
        make (6, { { P::size, 500.0 }, { P::spread, 22.0 }, { P::density, 25.0 }, { P::decay, 7.0 }, { P::preDelay, 0.0 }, { P::output, -1.0 } }),
        make (7, { { P::size, 500.0 }, { P::spread, 0.0 }, { P::density, 0.0 }, { P::decay, 6.0 }, { P::preDelay, 0.0 }, { P::output, -1.0 } }),
        make (8, { { P::sizeSync, 8.0 }, { P::spread, 4.0 }, { P::density, 10.0 }, { P::decay, 5.0 }, { P::preDelay, 0.0 }, { P::output, -1.5 } }),
        make (9, { { P::sizeSync, 9.0 }, { P::spread, 12.0 }, { P::density, 30.0 }, { P::decay, 6.0 }, { P::preDelay, 0.0 }, { P::width, 150.0 }, { P::output, -1.0 } }),
        make (10, { { P::size, 340.0 }, { P::spread, 4.0 }, { P::density, 12.0 }, { P::decay, 6.0 }, { P::preDelay, 0.0 }, { P::heat, 45.0 }, { P::highDecay, 35.0 }, { P::swirl, 20.0 }, { P::modDepth, 14.0 }, { P::modRate, 0.8 }, { P::output, -1.0 } }),
        make (11, { { P::size, 420.0 }, { P::spread, 10.0 }, { P::density, 15.0 }, { P::decay, 7.0 }, { P::preDelay, 0.0 }, { P::sweep, 70.0 }, { P::sweepRes, 80.0 }, { P::sweepRate, 0.18 }, { P::output, -1.5 } }),
        // Swells
        make (12, { { P::shape, -100.0 }, { P::decay, 3.0 }, { P::preDelay, 0.0 }, { P::mix, 60.0 }, { P::output, 5.0 } }),
        make (13, { { P::shape, 70.0 }, { P::decay, 14.0 }, { P::size, 700.0 }, { P::output, 2.0 } }),
        make (14, { { P::shape, 45.0 }, { P::decay, 9.0 }, { P::size, 450.0 }, { P::density, 100.0 }, { P::swirl, 35.0 }, { P::modDepth, 14.0 }, { P::width, 140.0 }, { P::output, 2.0 } }),
        make (15, { { P::shape, -70.0 }, { P::decay, 1.5 }, { P::size, 120.0 }, { P::preDelay, 0.0 }, { P::mix, 55.0 }, { P::output, 3.0 } }),
        make (16, { { P::shape, 60.0 }, { P::decay, 8.0 }, { P::shimmer, 35.0 }, { P::highDecay, 85.0 }, { P::density, 95.0 }, { P::output, 2.5 } }),
        make (17, { { P::shape, -60.0 }, { P::decay, 4.0 }, { P::swirl, 60.0 }, { P::modDepth, 20.0 }, { P::highCut, 5000.0 }, { P::mix, 50.0 }, { P::output, 4.0 } }),
        // Endless
        make (18, { { P::decay, 60.0 }, { P::size, 900.0 }, { P::density, 100.0 }, { P::spread, 90.0 }, { P::output, 2.5 } }),
        make (19, { { P::decay, 60.0 }, { P::size, 600.0 }, { P::density, 100.0 }, { P::modDepth, 14.0 }, { P::output, 2.5 } }),
        make (20, { { P::decay, 60.0 }, { P::size, 520.0 }, { P::density, 100.0 }, { P::shimmer, 50.0 }, { P::highDecay, 100.0 }, { P::mix, 40.0 }, { P::output, 0.5 } }),
        make (21, { { P::decay, 60.0 }, { P::size, 700.0 }, { P::density, 100.0 }, { P::heat, 70.0 }, { P::highCut, 3000.0 }, { P::lowDecay, 100.0 }, { P::output, 2.5 } }),
        make (22, { { P::decay, 60.0 }, { P::size, 800.0 }, { P::density, 100.0 }, { P::swirl, 70.0 }, { P::modDepth, 25.0 }, { P::modRate, 0.4 } }),
        make (23, { { P::decay, 60.0 }, { P::size, 750.0 }, { P::density, 100.0 }, { P::sweep, 85.0 }, { P::sweepRate, 0.05 }, { P::sweepRes, 75.0 }, { P::output, 2.0 } }),
    };
    static_assert (ui::strings::kFactoryPresets.size() == 24);
    return presets;
}

} // namespace confine
