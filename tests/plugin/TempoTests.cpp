// SPDX-License-Identifier: AGPL-3.0-only
// CONF-24: the plug-in takes the tempo from the host's playhead, and 120 BPM without one.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <limits>

#include "PluginProcessor.h"

using Catch::Approx;

namespace
{
struct Head final : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> info;
    juce::Optional<PositionInfo> getPosition() const override { return info; }

    void tempo (double bpm)
    {
        PositionInfo position;
        position.setBpm (bpm);
        info = position;
    }
};

void set (ConfineProcessor& p, const char* id, float v)
{
    auto* r = p.getAPVTS().getParameter (id);
    REQUIRE (r != nullptr);
    r->setValueNotifyingHost (r->convertTo0to1 (v));
}

void block (ConfineProcessor& p)
{
    juce::AudioBuffer<float> buffer (2, 64);
    buffer.clear();
    juce::MidiBuffer midi;
    p.processBlock (buffer, midi);
}
} // namespace

TEST_CASE ("the announced tail follows the synced Pre-delay at the host's tempo, or at 120 BPM")
{
    ConfineProcessor p;
    set (p, "decay", 8.0f);
    set (p, "pre_delay_sync", 9.0f); // 1/4
    constexpr double kFirstPass = 0.32 + 0.12; // default Size, diffusion and modulation
    CHECK (p.getTailLengthSeconds() == Approx (8.5 + kFirstPass)); // before any block

    Head head;
    p.setPlayHead (&head);
    p.prepareToPlay (48000.0, 64);
    const auto tail = [&] { block (p); return p.getTailLengthSeconds(); };
    const auto at90 = [&] { head.tempo (90.0); CHECK (tail() == Approx (8.0 + 2.0 / 3.0 + kFirstPass)); };

    at90();
    head.info = {}; // no position
    CHECK (tail() == Approx (8.5 + kFirstPass));
    at90();
    head.info = juce::AudioPlayHead::PositionInfo(); // a position without a tempo
    CHECK (tail() == Approx (8.5 + kFirstPass));
    for (const double bad : { 0.0, -1.0, std::numeric_limits<double>::quiet_NaN() })
    {
        CAPTURE (bad);
        at90();
        head.tempo (bad);
        CHECK (tail() == Approx (8.5 + kFirstPass));
    }
    at90();
    p.setPlayHead (nullptr);
    CHECK (tail() == Approx (8.5 + kFirstPass));
}

TEST_CASE ("tempo changes under 0.1 % are ignored, and a slow drift still gets through")
{
    ConfineProcessor p;
    set (p, "pre_delay_sync", 9.0f); // 1/4
    Head head;
    head.tempo (120.0);
    p.setPlayHead (&head);
    p.prepareToPlay (48000.0, 64);
    const auto tail = [&] (double bpm) { head.tempo (bpm); block (p); return p.getTailLengthSeconds(); };
    const double at120 = tail (120.0);
    CHECK (tail (120.1) == at120); // 0.08 %
    CHECK (tail (119.9) == at120);
    CHECK (tail (120.2) == Approx (at120 - 0.5 + 60.0 / 120.2).margin (1.0e-9)); // 0.17 % from the tempo held
}

TEST_CASE ("the host's tempo reaches the echoes")
{
    ConfineProcessor p;
    Head head;
    head.tempo (90.0);
    p.setPlayHead (&head);
    for (const auto& [id, value] : { std::pair { "mix", 100.0f }, { "pre_delay", 0.0f }, { "spread", 0.0f },
                                     { "density", 0.0f }, { "mod_depth", 0.0f }, { "size_sync", 9.0f } })
        set (p, id, value);
    set (p, "decay", 0.2f);
    p.prepareToPlay (48000.0, 48000);

    juce::AudioBuffer<float> buffer (2, 48000);
    juce::MidiBuffer midi;
    buffer.clear();
    p.processBlock (buffer, midi); // the first block brings the tempo in
    buffer.clear();
    buffer.setSample (0, 0, 1.0f);
    buffer.setSample (1, 0, 1.0f);
    p.processBlock (buffer, midi);
    CHECK (std::abs (buffer.getSample (0, 32000) - 1.0f) < 1.0e-3f); // a quarter note at 90 BPM
    CHECK (p.getTailLengthSeconds() * 48000.0 > 32000.0);
    CHECK (p.getTailLengthSeconds() < 1.0);
}

TEST_CASE ("the host tail includes the first echo even when Size exceeds Decay")
{
    ConfineProcessor p;
    for (const auto& [id, value] : { std::pair { "mix", 100.0f }, { "pre_delay", 0.0f }, { "spread", 0.0f },
                                     { "density", 0.0f }, { "mod_depth", 0.0f }, { "size", 2000.0f }, { "decay", 0.2f } })
        set (p, id, value);
    constexpr int rate = 192000;
    constexpr int echo = 2 * rate;
    p.prepareToPlay (rate, 128);
    juce::AudioBuffer<float> buffer (2, echo + 1);
    juce::MidiBuffer midi;
    buffer.clear();
    buffer.setSample (0, 0, 1.0f);
    p.processBlock (buffer, midi);
    REQUIRE (buffer.getSample (0, echo) == Approx (1.0f).margin (0.001));
    CHECK (p.getTailLengthSeconds() * rate > echo);
}

TEST_CASE ("lost tempo bypasses jitter filtering at the whole-note boundary", "[j3-regression]")
{
    ConfineProcessor p;
    Head head;
    p.setPlayHead (&head);
    set (p, "pre_delay_sync", 13.0f);
    p.prepareToPlay (48000.0, 64);
    const double fallback = p.getTailLengthSeconds();
    for (const bool missing : { true, false })
    {
        head.tempo (90.0);
        block (p);
        head.tempo (119.95);
        block (p);
        REQUIRE (p.getTailLengthSeconds() < fallback - 0.9);
        if (missing)
            head.info = {};
        else
            head.tempo (0.0);
        block (p);
        CHECK (p.getTailLengthSeconds() == Approx (fallback));
    }
}

TEST_CASE ("the host is told that a tail sustained by Heat never ends")
{
    ConfineProcessor p;
    CHECK (std::isfinite (p.getTailLengthSeconds()));
    p.editorContext().parameters.write (confine::Param::heat, 100.0);
    CHECK (std::isinf (p.getTailLengthSeconds()));
}
