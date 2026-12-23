// SPDX-License-Identifier: AGPL-3.0-only
// CONF-22: Decay at its end never dies out (SPEC.md rule 7, ADR 0013).
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <random>
#include <vector>

#include "Engine.h"

using confine::Engine;

namespace
{
constexpr double kRate = 48000.0;
constexpr std::size_t kBlock = 64;
constexpr double kInfinite = 60.0; // the end of the Decay range
constexpr double kForever = std::numeric_limits<double>::infinity();

std::size_t samples (double seconds) { return static_cast<std::size_t> (std::lround (seconds * kRate)); }

// Streams noise of the given level until `playing` seconds, silence after, block by block: minutes of
// audio do not need minutes of memory. `onBlock` sees the start time and the two output blocks.
void stream (Engine& e, double total, double playing, float level,
             const std::function<void (double, const float*, const float*, std::size_t)>& onBlock,
             const std::function<void (double)>& before = {})
{
    std::mt19937 rng (3);
    std::uniform_real_distribution<float> noise (-level, level);
    std::vector<float> l (kBlock), r (kBlock), outL (kBlock), outR (kBlock);
    for (std::size_t pos = 0; pos < samples (total); pos += kBlock)
    {
        const double t = static_cast<double> (pos) / kRate;
        for (std::size_t i = 0; i < kBlock; ++i)
        {
            l[i] = t < playing ? noise (rng) : 0.0f;
            r[i] = t < playing ? noise (rng) : 0.0f;
        }
        if (before)
            before (t);
        const float* ip[2] = { l.data(), r.data() };
        float* op[2] = { outL.data(), outR.data() };
        e.process (ip, 2, op, 2, static_cast<int> (kBlock));
        onBlock (t, outL.data(), outR.data(), kBlock);
    }
}

Engine infinite()
{
    Engine e;
    e.setParameter ("mix", 100.0);
    e.setParameter ("decay", kInfinite);
    e.prepare (kRate, static_cast<int> (kBlock));
    return e;
}
} // namespace

TEST_CASE ("ten minutes of full-scale noise into an endless tail stay valid", "[infinite]")
{
    Engine e = infinite();
    bool finite = true;
    stream (e, 600.0, 600.0, 1.0f, [&] (double, const float* l, const float* r, std::size_t n)
    {
        for (std::size_t i = 0; i < n; ++i)
            finite = finite && std::isfinite (l[i]) && std::isfinite (r[i]);
    });
    CHECK (finite);
}

TEST_CASE ("layers stay: an endless tail loses less than 1 dB in 50 s", "[infinite]")
{
    Engine e = infinite();
    double early = 0.0, late = 0.0;
    stream (e, 70.0, 2.0, 0.25f, [&] (double t, const float* l, const float* r, std::size_t n)
    {
        double sum = 0.0;
        for (std::size_t i = 0; i < n; ++i)
            sum += static_cast<double> (l[i]) * l[i] + static_cast<double> (r[i]) * r[i];
        if (t >= 10.0 && t < 20.0)
            early += sum;
        else if (t >= 60.0)
            late += sum;
    });
    REQUIRE (early > 0.0);
    CHECK (std::abs (10.0 * std::log10 (late / early)) < 1.0);
}

TEST_CASE ("Low decay and High decay do nothing to an endless tail", "[infinite]")
{
    std::vector<float> out[2];
    for (int k = 0; k < 2; ++k)
    {
        Engine e = infinite();
        e.setParameter ("low_decay", k == 0 ? 10.0 : 100.0);
        e.setParameter ("high_decay", k == 0 ? 10.0 : 100.0);
        e.prepare (kRate, static_cast<int> (kBlock));
        stream (e, 4.0, 1.0, 0.25f, [&] (double, const float* l, const float*, std::size_t n)
        { out[k].insert (out[k].end(), l, l + n); });
    }
    CHECK (out[0] == out[1]);
}

TEST_CASE ("Bypass stops feeding an endless tail", "[infinite]")
{
    std::vector<float> out[2];
    for (int k = 0; k < 2; ++k)
    {
        Engine e = infinite();
        stream (e, 7.0, k == 0 ? 4.5 : 2.06, 0.25f, // the second one stops playing just after Bypass
                [&] (double t, const float* l, const float*, std::size_t n)
                {
                    if (t >= 5.2)
                        out[k].insert (out[k].end(), l, l + n);
                },
                [&] (double t) { e.setParameter ("bypass", t >= 2.0 && t < 5.0 ? 1.0 : 0.0); });
    }
    CHECK (out[0] == out[1]);
}

TEST_CASE ("an endless tail is announced as such, unless only the swell is heard", "[infinite]")
{
    CHECK (Engine::tailSeconds (kInfinite, 0.0, 0.0) == kForever);
    CHECK (Engine::tailSeconds (59.5, 500.0, 0.0) == kForever);
    CHECK (Engine::tailSeconds (59.4, 0.0, 0.0) < 60.0);
    CHECK (Engine::tailSeconds (kInfinite, 0.0, 60.0) == kForever);
    CHECK (Engine::tailSeconds (kInfinite, 0.0, -60.0) == kForever);
    CHECK (Engine::tailSeconds (kInfinite, 0.0, -100.0) < 5.0);
}
