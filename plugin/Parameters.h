// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace confine
{
// Builds the JUCE parameters from engine/ParamTable.h.
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
} // namespace confine
