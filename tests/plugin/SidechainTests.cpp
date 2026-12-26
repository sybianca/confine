// SPDX-License-Identifier: AGPL-3.0-only
// CONF-61: the side-chain bus, and the main input that it must never leak into.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <random>
#include <utility>
#include <vector>

#include "PluginProcessor.h"

namespace
{
using Set = juce::AudioChannelSet;
constexpr int kLength = 48000;
constexpr int kBlock = 480;

juce::AudioProcessor::BusesLayout layoutOf (Set main, Set side)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (main);
    layout.inputBuses.add (side);
    layout.outputBuses.add (Set::stereo());
    return layout;
}

void setReal (ConfineProcessor& p, const char* id, float v)
{
    auto* r = p.getAPVTS().getParameter (id);
    REQUIRE (r != nullptr);
    r->setValueNotifyingHost (r->convertTo0to1 (v));
}

// One second of noise on the main bus, `sideLevel` of another noise on the side-chain, processed in place
// as a host does: main channels first, then those of the side-chain, the outputs over the first two.
std::vector<float> run (Set main, Set side, float sideLevel, std::initializer_list<std::pair<const char*, float>> settings,
                        int channel = 0)
{
    ConfineProcessor p;
    REQUIRE (p.setBusesLayout (layoutOf (main, side)));
    for (const auto& [id, value] : settings)
        setReal (p, id, value);
    p.setRateAndBufferSizeDetails (48000.0, kBlock);
    p.prepareToPlay (48000.0, kBlock);

    std::mt19937 mainRng (1), sideRng (2);
    std::uniform_real_distribution<float> u (-0.5f, 0.5f);
    const int numMain = main.size(), numSide = side.size();
    juce::AudioBuffer<float> buffer (std::max (numMain + numSide, 2), kBlock);
    juce::MidiBuffer midi;
    std::vector<float> out;
    for (int start = 0; start < kLength; start += kBlock)
    {
        buffer.clear();
        for (int i = 0; i < kBlock; ++i)
        {
            for (int c = 0; c < numMain; ++c)
                buffer.setSample (c, i, u (mainRng));
            for (int c = 0; c < numSide; ++c)
                buffer.setSample (numMain + c, i, sideLevel * u (sideRng));
        }
        p.processBlock (buffer, midi);
        out.insert (out.end(), buffer.getReadPointer (channel), buffer.getReadPointer (channel) + kBlock);
    }
    return out;
}

double energy (const std::vector<float>& x)
{
    double sum = 0.0;
    for (std::size_t i = x.size() / 2; i < x.size(); ++i)
        sum += static_cast<double> (x[i]) * x[i];
    return sum;
}
} // namespace

TEST_CASE ("the side-chain is optional, mono or stereo, and off to begin with")
{
    ConfineProcessor p;
    REQUIRE (p.getBusCount (true) == 2);
    CHECK_FALSE (p.getBus (true, 1)->isEnabled());
    CHECK (p.getTotalNumInputChannels() == 2);
    for (const auto& main : { Set::mono(), Set::stereo() })
    {
        for (const auto& side : { Set::disabled(), Set::mono(), Set::stereo() })
            CHECK (p.checkBusesLayoutSupported (layoutOf (main, side)));
        CHECK_FALSE (p.checkBusesLayoutSupported (layoutOf (main, Set::create5point1())));
    }
}

TEST_CASE ("the side-chain never reaches the output")
{
    for (const auto& main : { Set::mono(), Set::stereo() })
        for (const auto& side : { Set::mono(), Set::stereo() })
            for (const float source : { 0.0f, 1.0f }) // Input, Sidechain: at Duck 0 neither matters
                for (const int channel : { 0, 1 })
                {
                    CAPTURE (main.size(), side.size(), source, channel);
                    const auto quiet = run (main, side, 0.0f, { { "duck_source", source } }, channel);
                    const auto loud = run (main, side, 1.0f, { { "duck_source", source } }, channel);
                    CHECK (quiet == loud);
                }
}

TEST_CASE ("with Source on Sidechain, the side-chain lowers the effect")
{
    for (const auto& main : { Set::mono(), Set::stereo() })
        for (const auto& side : { Set::mono(), Set::stereo() })
        {
            CAPTURE (main.size(), side.size());
            const auto settings = { std::pair { "mix", 100.0f }, std::pair { "duck", 100.0f }, std::pair { "duck_source", 1.0f } };
            const double quiet = energy (run (main, side, 0.0f, settings));
            const double loud = energy (run (main, side, 1.0f, settings));
            REQUIRE (quiet > 0.0);
            CHECK (10.0 * std::log10 (loud / quiet) == Catch::Approx (-24.0).margin (0.5));
        }
}

TEST_CASE ("with Source on Input, the side-chain is ignored")
{
    const auto settings = { std::pair { "mix", 100.0f }, std::pair { "duck", 100.0f } };
    CHECK (run (Set::mono(), Set::stereo(), 0.0f, settings) == run (Set::mono(), Set::stereo(), 1.0f, settings));
}

// CONF-65: what the meter of the window reads.
TEST_CASE ("processBlock leaves the depth of the ducking for the meter")
{
    ConfineProcessor p;
    REQUIRE (p.enableAllBuses());
    setReal (p, "duck_dry", 50.0f);
    setReal (p, "duck_source", 1.0f);
    p.prepareToPlay (48000.0, 4800);
    auto* reduction = p.editorContext().duckReductionDb;
    REQUIRE (reduction != nullptr);

    juce::AudioBuffer<float> buffer (4, 4800);
    juce::MidiBuffer midi;
    buffer.clear();
    p.processBlock (buffer, midi);
    CHECK (reduction->load() == 0.0f);

    for (int i = 0; i < 4800; ++i)
        buffer.setSample (2, i, i % 2 == 0 ? 0.5f : -0.5f);
    p.processBlock (buffer, midi);
    CHECK (reduction->load() == Catch::Approx (12.0f).margin (0.5f));
}
