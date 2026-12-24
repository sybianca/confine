// SPDX-License-Identifier: AGPL-3.0-only
// JUCE is initialised inside main(), as in tests/plugin/Main.cpp.
#include <catch2/catch_session.hpp>
#include <juce_events/juce_events.h>

int main (int argc, char* argv[])
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    return Catch::Session().run (argc, argv);
}
