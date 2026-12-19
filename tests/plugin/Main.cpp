// SPDX-License-Identifier: AGPL-3.0-only
// JUCE is initialised inside main(): doing it from a namespace-scope object runs before JUCE's own
// statics are guaranteed to exist.
#include <catch2/catch_session.hpp>
#include <juce_events/juce_events.h>

int main (int argc, char* argv[])
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    return Catch::Session().run (argc, argv);
}
