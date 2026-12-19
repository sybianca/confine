// SPDX-License-Identifier: AGPL-3.0-only
// CONF-02: the J0 plug-in is a strict passthrough, bit for bit.
#include <catch2/catch_test_macros.hpp>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cstring>
#include <limits>
#include <random>
#include <vector>

#include "PluginProcessor.h"

namespace
{
juce::ScopedJuceInitialiser_GUI gJuce;

bool sameBits (float a, float b) { return std::memcmp (&a, &b, sizeof (float)) == 0; }

std::vector<float> noise (int n, unsigned seed)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> u (-1.f, 1.f);
    std::vector<float> v (static_cast<std::size_t> (n));
    for (auto& s : v) s = u (rng);
    // Edge values: denormals, zeros, extremes. The denormal guard must not alter them.
    if (n > 8)
    {
        v[0] = 0.0f;
        v[1] = -0.0f;
        v[2] = std::numeric_limits<float>::denorm_min();
        v[3] = -std::numeric_limits<float>::denorm_min();
        v[4] = std::numeric_limits<float>::min() / 2;
        v[5] = std::numeric_limits<float>::max();
        v[6] = 1.0f;
        v[7] = -1.0f;
    }
    return v;
}

bool configure (ConfineProcessor& p, juce::AudioChannelSet in, double sr, int block)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (in);
    layout.outputBuses.add (juce::AudioChannelSet::stereo());
    if (! p.setBusesLayout (layout))
        return false;
    p.setRateAndBufferSizeDetails (sr, block);
    p.prepareToPlay (sr, block);
    return true;
}
} // namespace

TEST_CASE ("stereo to stereo is bit-identical for every block size and rate")
{
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (int block : { 1, 2, 7, 64, 128, 512, 4096 })
        {
            ConfineProcessor p;
            REQUIRE (configure (p, juce::AudioChannelSet::stereo(), sr, block));
            const auto l = noise (block, 1), r = noise (block, 2);
            juce::AudioBuffer<float> buf (2, block);
            std::memcpy (buf.getWritePointer (0), l.data(), sizeof (float) * static_cast<std::size_t> (block));
            std::memcpy (buf.getWritePointer (1), r.data(), sizeof (float) * static_cast<std::size_t> (block));
            juce::MidiBuffer midi;
            p.processBlock (buf, midi);
            for (int i = 0; i < block; ++i)
            {
                REQUIRE (sameBits (buf.getSample (0, i), l[static_cast<std::size_t> (i)]));
                REQUIRE (sameBits (buf.getSample (1, i), r[static_cast<std::size_t> (i)]));
            }
        }
}

TEST_CASE ("mono to stereo copies the input to both channels, bit for bit")
{
    for (double sr : { 48000.0, 192000.0 })
    {
        ConfineProcessor p;
        REQUIRE (configure (p, juce::AudioChannelSet::mono(), sr, 4096));
        for (int block : { 1, 5, 128, 4096, 1, 17 })
        {
            const auto in = noise (block, 3);
            juce::AudioBuffer<float> buf (2, block);
            std::memcpy (buf.getWritePointer (0), in.data(), sizeof (float) * static_cast<std::size_t> (block));
            buf.clear (1, 0, block);
            // Hosts may leave garbage in the extra output channel.
            for (int i = 0; i < block; ++i) buf.setSample (1, i, 123.0f);
            juce::MidiBuffer midi;
            p.processBlock (buf, midi);
            for (int i = 0; i < block; ++i)
            {
                REQUIRE (sameBits (buf.getSample (0, i), in[static_cast<std::size_t> (i)]));
                REQUIRE (sameBits (buf.getSample (1, i), in[static_cast<std::size_t> (i)]));
            }
        }
    }
}

TEST_CASE ("parameters do not change the J0 output, bypass included")
{
    ConfineProcessor p;
    REQUIRE (configure (p, juce::AudioChannelSet::stereo(), 48000.0, 256));
    for (auto* prm : p.getParameters())
        prm->setValueNotifyingHost (1.0f);
    const auto left = noise (256, 4), right = noise (256, 5);
    juce::AudioBuffer<float> buf (2, 256);
    std::memcpy (buf.getWritePointer (0), left.data(), sizeof (float) * 256);
    std::memcpy (buf.getWritePointer (1), right.data(), sizeof (float) * 256);
    juce::MidiBuffer midi;
    p.processBlock (buf, midi);
    for (int i = 0; i < 256; ++i)
    {
        REQUIRE (sameBits (buf.getSample (0, i), left[static_cast<std::size_t> (i)]));
        REQUIRE (sameBits (buf.getSample (1, i), right[static_cast<std::size_t> (i)]));
    }
}

TEST_CASE ("layouts: mono and stereo inputs accepted, stereo output only; zero latency")
{
    ConfineProcessor p;
    auto supports = [&] (juce::AudioChannelSet in, juce::AudioChannelSet out)
    {
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add (in);
        l.outputBuses.add (out);
        return p.checkBusesLayoutSupported (l);
    };
    CHECK (supports (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo()));
    CHECK (supports (juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo()));
    CHECK_FALSE (supports (juce::AudioChannelSet::mono(), juce::AudioChannelSet::mono()));
    CHECK_FALSE (supports (juce::AudioChannelSet::create5point1(), juce::AudioChannelSet::stereo()));
    CHECK (p.getLatencySamples() == 0);
}
