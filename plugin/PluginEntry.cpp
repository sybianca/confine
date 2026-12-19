// SPDX-License-Identifier: AGPL-3.0-only
#include "PluginProcessor.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ConfineProcessor();
}
