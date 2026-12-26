// SPDX-License-Identifier: AGPL-3.0-only
// CONF-02: at Mix 0 or bypassed, the plug-in is a strict passthrough, bit for bit.
// CONF-10: parameters reach the engine.
#include <catch2/catch_test_macros.hpp>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cstring>
#include <limits>
#include <random>
#include <vector>

#include "PluginProcessor.h"

namespace
{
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

void setReal (ConfineProcessor& p, const char* id, float v)
{
    auto* r = p.getAPVTS().getParameter (id);
    REQUIRE (r != nullptr);
    r->setValueNotifyingHost (r->convertTo0to1 (v));
}

bool configure (ConfineProcessor& p, juce::AudioChannelSet in, double sr, int block)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (in);
    layout.outputBuses.add (juce::AudioChannelSet::stereo());
    layout.inputBuses.add (juce::AudioChannelSet::disabled()); // side-chain
    if (! p.setBusesLayout (layout))
        return false;
    setReal (p, "mix", 0.0f);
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

TEST_CASE ("bypass is a bit-exact passthrough whatever the other parameters")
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
        l.inputBuses.add (juce::AudioChannelSet::disabled()); // side-chain
        return p.checkBusesLayoutSupported (l);
    };
    CHECK (supports (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo()));
    CHECK (supports (juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo()));
    CHECK_FALSE (supports (juce::AudioChannelSet::mono(), juce::AudioChannelSet::mono()));
    CHECK_FALSE (supports (juce::AudioChannelSet::create5point1(), juce::AudioChannelSet::stereo()));
    CHECK (p.getLatencySamples() == 0);
}

TEST_CASE ("parameters reach the engine and the tail length follows Decay")
{
    ConfineProcessor p;
    REQUIRE (configure (p, juce::AudioChannelSet::stereo(), 48000.0, 4800));
    setReal (p, "mix", 100.0f);
    setReal (p, "pre_delay", 0.0f);
    setReal (p, "spread", 0.0f);
    setReal (p, "density", 0.0f);
    setReal (p, "size", 50.0f);
    setReal (p, "mod_depth", 0.0f);
    p.prepareToPlay (48000.0, 4800);
    juce::AudioBuffer<float> buf (2, 4800);
    buf.clear();
    buf.setSample (0, 0, 1.0f);
    buf.setSample (1, 0, 1.0f);
    juce::MidiBuffer midi;
    p.processBlock (buf, midi);
    CHECK (buf.getSample (0, 0) == 0.0f);
    CHECK (std::abs (buf.getSample (0, 2400) - 1.0f) < 1.0e-3f);

    setReal (p, "decay", 12.0f);
    setReal (p, "pre_delay", 500.0f);
    CHECK (std::abs (p.getTailLengthSeconds() - 12.67) < 1.0e-3); // Pre-delay, Size 50 ms, 120 ms and Decay
}

// CLAP counts the tail in samples and reads "endless" from INT32_MAX: rounding an infinite time gives 0.
TEST_CASE ("a frozen tail is endless for every plug-in format")
{
    ConfineProcessor p;
    REQUIRE (configure (p, juce::AudioChannelSet::stereo(), 48000.0, 512));
    setReal (p, "freeze", 1.0f);
    CHECK (std::isinf (p.getTailLengthSeconds()));
    p.is_clap = true;
    CHECK (juce::roundToIntAccurate (48000.0 * p.getTailLengthSeconds()) == std::numeric_limits<int>::max());

    setReal (p, "freeze", 0.0f);
    setReal (p, "decay", 60.0f);
    CHECK (juce::roundToIntAccurate (48000.0 * p.getTailLengthSeconds()) == std::numeric_limits<int>::max());
}
