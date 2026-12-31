// SPDX-License-Identifier: AGPL-3.0-only
// CONF-24: Pre-delay and Size in note values (ADR 0015).
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

#include "Engine.h"
#include "ParamTable.h"
#include "Tempo.h"

using Catch::Approx;
using confine::Engine;
namespace tempo = confine::tempo;

namespace
{
constexpr float kPresent = 1.0e-6f; // -120 dBFS

// The sync choices in beats (quarter notes), in the order of the parameter: 1/64, 1/64., ... 1/1, 1/1.
constexpr std::array<double, 14> kBeats { 0.0625, 0.09375, 0.125, 0.1875, 0.25, 0.375, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0, 4.0, 6.0 };

std::size_t samplesFor (double ms, double rate) { return static_cast<std::size_t> (std::lround (ms * rate / 1000.0)); }

// Wet only, nothing but equal delay lines: the echoes of an impulse.
Engine echoes()
{
    Engine e;
    for (const auto& [id, value] : { std::pair { "mix", 100.0 }, { "pre_delay", 0.0 }, { "spread", 0.0 },
                                     { "density", 0.0 }, { "mod_depth", 0.0 }, { "decay", 60.0 }, { "low_decay", 100.0 },
                                     { "high_decay", 100.0 } })
        REQUIRE (e.setParameter (id, value));
    return e;
}

std::vector<float> run (Engine& e, std::vector<float> in)
{
    std::vector<float> left (in.size()), right (in.size());
    constexpr std::size_t kBlock = 512;
    for (std::size_t pos = 0; pos < in.size(); pos += kBlock)
    {
        const float* ip[2] = { in.data() + pos, in.data() + pos };
        float* op[2] = { left.data() + pos, right.data() + pos };
        e.process (ip, 2, op, 2, static_cast<int> (std::min (kBlock, in.size() - pos)));
    }
    return left;
}

std::vector<float> impulse (std::size_t n)
{
    std::vector<float> x (n, 0.0f);
    x[0] = 1.0f;
    return x;
}

// Where each run of audible samples starts.
std::vector<std::size_t> onsets (const std::vector<float>& x, std::size_t count)
{
    std::vector<std::size_t> result;
    for (std::size_t n = 0; n < x.size() && result.size() < count; ++n)
        if (std::abs (x[n]) > 0.01f && (result.empty() || n > result.back() + 8))
            result.push_back (n);
    return result;
}

bool near (std::size_t a, std::size_t b) { return a + 1 >= b && b + 1 >= a; }
} // namespace

TEST_CASE ("every note value lasts its beats at the tempo, halved until it fits in 2 s", "[tempo]")
{
    for (const double bpm : { 40.0, 60.0, 90.0, 120.0, 173.3, 300.0 })
        for (int note = 1; note <= 14; ++note)
        {
            CAPTURE (bpm, note);
            const double written = kBeats[static_cast<std::size_t> (note - 1)] * 60000.0 / bpm;
            const auto d = tempo::noteDuration (note, bpm, 0.0, 2000.0);
            REQUIRE (d.halvings >= 0);
            CHECK (d.ms == Approx (written / std::pow (2.0, d.halvings)).epsilon (1.0e-12));
            CHECK (d.ms <= 2000.0);
            if (d.halvings > 0)
                CHECK (2.0 * d.ms > 2000.0); // not halved more than needed
        }
    CHECK (tempo::noteDuration (13, 60.0, 0.0, 2000.0).ms == 2000.0);
    CHECK (tempo::noteDuration (13, 60.0, 0.0, 2000.0).halvings == 1);
    CHECK (tempo::noteDuration (14, 120.0, 0.0, 2000.0).ms == 1500.0);
    CHECK (tempo::noteDuration (13, 120.0, 0.0, 2000.0).ms == 2000.0);
    CHECK (tempo::noteDuration (13, 120.0, 0.0, 2000.0).halvings == 0);
    // A host that says 119.99999 for 120 does not get a note half as long.
    CHECK (tempo::noteDuration (13, 119.99999, 0.0, 2000.0).halvings == 0);
}

TEST_CASE ("a Size note shorter than 10 ms is doubled until it fits", "[tempo]")
{
    Engine e;
    e.setParameter ("size_sync", 1.0);
    e.setParameter ("pre_delay_sync", 1.0);
    e.setTempo (500.0); // 1/64 lasts 7.5 ms
    CHECK (e.sizeDuration().ms == Approx (15.0));
    CHECK (e.sizeDuration().halvings == -1);
    CHECK (e.preDelayDuration().ms == Approx (7.5)); // Pre-delay has no minimum
    CHECK (e.preDelayDuration().halvings == 0);
}

TEST_CASE ("the engine gives the real Pre-delay and Size", "[tempo]")
{
    Engine e;
    e.setTempo (60.0);
    CHECK (e.sizeDuration().ms == 320.0); // sync Off: the knob
    CHECK (e.preDelayDuration().ms == 40.0);
    CHECK (e.sizeDuration().halvings == 0);

    e.setParameter ("size_sync", 13.0); // 1/1 at 60 BPM: 4 s
    e.setParameter ("pre_delay_sync", 9.0);
    CHECK (e.sizeDuration().ms == 2000.0);
    CHECK (e.sizeDuration().halvings == 1);
    CHECK (e.preDelayDuration().ms == 1000.0);

    CHECK (Engine::preDelayDuration (40.0, 9.0, 90.0).ms == Approx (60000.0 / 90.0));
    CHECK (Engine::preDelayDuration (40.0, 0.0, 90.0).ms == 40.0);
}

TEST_CASE ("without a usable tempo, 120 BPM applies", "[tempo]")
{
    Engine e;
    e.setParameter ("size_sync", 9.0); // 1/4
    CHECK (e.sizeDuration().ms == 500.0); // never told
    for (const double bad : { 0.0, -90.0, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity() })
    {
        CAPTURE (bad);
        e.setTempo (90.0);
        e.setTempo (bad);
        CHECK (e.sizeDuration().ms == 500.0);
    }
    for (const double wild : { 1.0e-12, 1.0e12 })
    {
        e.setTempo (wild);
        CHECK (e.sizeDuration().ms >= 10.0);
        CHECK (e.sizeDuration().ms <= 2000.0);
    }
}

TEST_CASE ("a synced Size puts the echoes on the note", "[tempo]")
{
    for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        CAPTURE (rate);
        Engine e = echoes();
        e.setParameter ("size_sync", 10.0); // dotted 1/4 at 120: 750 ms
        e.setTempo (120.0);
        e.prepare (rate, 512);
        const auto found = onsets (run (e, impulse (samplesFor (2500.0, rate))), 3);
        REQUIRE (found.size() == 3);
        for (std::size_t k = 0; k < 3; ++k)
            CHECK (near (found[k], samplesFor (750.0 * static_cast<double> (k + 1), rate)));
    }
}

TEST_CASE ("the effect starts after the synced Pre-delay plus the shortest line", "[tempo]")
{
    for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        CAPTURE (rate);
        Engine e = echoes();
        e.setParameter ("size", 100.0);
        e.setParameter ("pre_delay_sync", 7.0); // 1/8 at 133 BPM
        e.setTempo (133.0);
        e.prepare (rate, 512);
        const auto out = run (e, impulse (samplesFor (500.0, rate)));
        std::size_t first = 0;
        while (first < out.size() && std::abs (out[first]) < kPresent)
            ++first;
        CHECK (near (first, samplesFor (30000.0 / 133.0 + 100.0, rate)));
    }
}

TEST_CASE ("Pre-delay and Size follow a tempo change while playing", "[tempo][slow]")
{
    constexpr double kRate = 48000.0;
    Engine e = echoes();
    e.setParameter ("decay", 0.2);
    e.setParameter ("size_sync", 9.0);      // 1/4
    e.setParameter ("pre_delay_sync", 7.0); // 1/8
    e.setTempo (120.0);
    e.prepare (kRate, 512);
    CHECK (near (onsets (run (e, impulse (96000)), 1).at (0), 12000 + 24000));
    for (const auto& [bpm, at] : { std::pair { 90.0, 48000 }, std::pair { 150.0, 28800 } })
    {
        CAPTURE (bpm);
        e.setTempo (bpm);
        run (e, std::vector<float> (192000, 0.0f)); // the fade ends and the old tail dies
        CHECK (near (onsets (run (e, impulse (96000)), 1).at (0), static_cast<std::size_t> (at)));
        run (e, std::vector<float> (192000, 0.0f));
    }
}

TEST_CASE ("with sync Off the tempo changes nothing", "[tempo]")
{
    Engine a, b;
    a.prepare (48000.0, 512);
    b.setTempo (73.0);
    b.prepare (48000.0, 512);
    const auto x = run (a, impulse (48000)), y = run (b, impulse (48000));
    CHECK (std::memcmp (x.data(), y.data(), x.size() * sizeof (float)) == 0);
}
