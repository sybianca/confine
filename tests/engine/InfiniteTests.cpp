// SPDX-License-Identifier: AGPL-3.0-only
// CONF-22: Decay at its end never dies out (SPEC.md rule 7, ADR 0013).
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string_view>
#include <utility>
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
constexpr float kCeiling = 1.9952623f; // +6 dBFS (SPEC.md)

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

TEST_CASE ("ten minutes of full-scale noise into an endless tail stay valid and under +6 dBFS", "[infinite][slow]")
{
    Engine e = infinite();
    bool finite = true;
    float peak = 0.0f;
    double lastSecondEnergy = 0.0;
    stream (e, 600.0, 600.0, 1.0f, [&] (double t, const float* l, const float* r, std::size_t n)
    {
        for (std::size_t i = 0; i < n; ++i)
        {
            if (t >= 599.0)
                lastSecondEnergy += l[i] * l[i] + r[i] * r[i];
            finite = finite && std::isfinite (l[i]) && std::isfinite (r[i]);
            peak = std::max ({ peak, std::abs (l[i]), std::abs (r[i]) });
        }
    });
    CHECK (finite);
    CHECK (lastSecondEnergy > 0.0);
    CHECK (peak <= kCeiling);
}

TEST_CASE ("ten minutes of full-scale noise into a hot tail stay valid and under +6 dBFS", "[infinite][heat][slow]")
{
    Engine e = infinite();
    e.setParameter ("heat", 100.0);
    bool finite = true;
    float peak = 0.0f;
    stream (e, 600.0, 600.0, 1.0f, [&] (double, const float* l, const float* r, std::size_t n)
    {
        for (std::size_t i = 0; i < n; ++i)
        {
            finite = finite && std::isfinite (l[i]) && std::isfinite (r[i]);
            peak = std::max ({ peak, std::abs (l[i]), std::abs (r[i]) });
        }
    });
    CHECK (finite);
    CHECK (peak <= kCeiling);
}

TEST_CASE ("ten minutes of full-scale noise into a shimmering tail stay valid and under +6 dBFS", "[infinite][shimmer][slow]")
{
    Engine e = infinite();
    e.setParameter ("shimmer", 100.0);
    bool finite = true;
    float peak = 0.0f;
    stream (e, 600.0, 600.0, 1.0f, [&] (double, const float* l, const float* r, std::size_t n)
    {
        for (std::size_t i = 0; i < n; ++i)
        {
            finite = finite && std::isfinite (l[i]) && std::isfinite (r[i]);
            peak = std::max ({ peak, std::abs (l[i]), std::abs (r[i]) });
        }
    });
    CHECK (finite);
    CHECK (peak <= kCeiling);
}

TEST_CASE ("layers stay: an endless tail loses less than 1 dB in 50 s", "[infinite][slow]")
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
    // A long Pre-delay or a swell holds what was played for seconds before it reaches the lines.
    using Settings = std::vector<std::pair<std::string_view, double>>;
    const std::pair<const char*, Settings> cases[] = {
        { "default", {} },
        { "bloom, long pre-delay", { { "shape", 60.0 }, { "pre_delay", 2000.0 } } },
        { "reverse, long pre-delay", { { "shape", -60.0 }, { "pre_delay", 2000.0 } } },
    };
    for (const auto& [name, settings] : cases)
    {
        INFO (name);
        std::vector<float> out[2];
        for (int k = 0; k < 2; ++k)
        {
            Engine e = infinite();
            for (const auto& [id, value] : settings)
                e.setParameter (id, value);
            e.prepare (kRate, static_cast<int> (kBlock));
            stream (e, 11.0, k == 0 ? 4.5 : 2.06, 0.25f, // the second one stops playing just after Bypass
                    [&] (double t, const float* l, const float*, std::size_t n)
                    {
                        if (t >= 5.2)
                            out[k].insert (out[k].end(), l, l + n);
                    },
                    [&] (double t) { e.setParameter ("bypass", t >= 2.0 && t < 5.0 ? 1.0 : 0.0); });
        }
        CHECK (out[0] == out[1]);
    }
}

// Behind the guard, the clip in each line is what keeps the loop itself bounded: on leaving infinite
// the guard goes, and what is left in the lines is heard as it is.
TEST_CASE ("the lines themselves stay bounded in an endless tail", "[infinite][ceiling]")
{
    constexpr float kLinesAtMost = 8.0f * 0.35355339f; // eight lines per channel, each at most 1
    Engine e = infinite();
    e.setParameter ("mod_depth", 0.0);
    e.prepare (kRate, static_cast<int> (kBlock));
    float peak = 0.0f;
    stream (e, 31.0, 30.0, 1.0f,
            [&] (double t, const float* l, const float* r, std::size_t n)
            {
                if (t >= 30.1)
                    for (std::size_t i = 0; i < n; ++i)
                        peak = std::max ({ peak, std::abs (l[i]), std::abs (r[i]) });
            },
            [&] (double t) { e.setParameter ("decay", t < 30.0 ? kInfinite : 30.0); });
    CHECK (peak > 0.1f);
    CHECK (peak <= kLinesAtMost);
}

// Freeze is just as lossless with a finite Decay set.
TEST_CASE ("Freeze brings the guard in whatever Decay is set", "[freeze][ceiling]")
{
    Engine e;
    e.setParameter ("mix", 100.0);
    e.setParameter ("decay", 59.0);
    e.setParameter ("size", 10.0);
    e.setParameter ("width", 200.0);
    e.prepare (kRate, static_cast<int> (kBlock));
    float before = 0.0f, held = 0.0f;
    stream (e, 20.0, 20.0, 1.0f,
            [&] (double t, const float* l, const float* r, std::size_t n)
            {
                float& peak = t < 10.0 ? before : held;
                if (t < 10.0 || t >= 10.1)
                    for (std::size_t i = 0; i < n; ++i)
                        peak = std::max ({ peak, std::abs (l[i]), std::abs (r[i]) });
            },
            [&] (double t) { e.setParameter ("freeze", t >= 10.0 ? 1.0 : 0.0); });
    CHECK (before > kCeiling); // loud enough for the guard to have work
    CHECK (held <= kCeiling);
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

// The settings that push the effect hardest (ADR 0013), Freeze included.
TEST_CASE ("the effect stays under +6 dBFS at the loudest settings", "[infinite][ceiling][slow]")
{
    using Settings = std::vector<std::pair<std::string_view, double>>;
    const std::pair<const char*, Settings> cases[] = {
        { "width", { { "width", 200.0 } } },
        { "equal lines", { { "spread", 0.0 }, { "density", 0.0 }, { "width", 200.0 } } },
        { "short lines", { { "size", 10.0 }, { "width", 200.0 } } },
        { "low cut", { { "low_cut", 1000.0 }, { "width", 200.0 } } },
        { "depth", { { "mod_depth", 50.0 }, { "width", 200.0 } } },
        { "reverse", { { "shape", -100.0 }, { "width", 200.0 } } },
        { "sweep", { { "sweep", 100.0 }, { "sweep_res", 100.0 }, { "sweep_rate", 10.0 }, { "width", 200.0 } } },
        { "swirl", { { "swirl", 100.0 }, { "mod_depth", 50.0 }, { "mod_rate", 10.0 }, { "width", 200.0 } } },
    };
    for (const auto& [name, settings] : cases)
        for (const bool freeze : { false, true })
        {
            INFO (name << (freeze ? ", frozen" : ""));
            Engine e = infinite();
            for (const auto& [id, value] : settings)
                e.setParameter (id, value);
            e.prepare (kRate, static_cast<int> (kBlock));
            float peak = 0.0f;
            stream (e, 30.0, 30.0, 1.0f,
                    [&] (double, const float* l, const float* r, std::size_t n)
                    {
                        for (std::size_t i = 0; i < n; ++i)
                            peak = std::max ({ peak, std::abs (l[i]), std::abs (r[i]) });
                    },
                    [&] (double t) { e.setParameter ("freeze", freeze && t >= 10.0 ? 1.0 : 0.0); });
            CHECK (peak <= kCeiling);
        }
}

// Scaling by a power of two is exact in floating point: anything that bends the signal shows.
TEST_CASE ("outside the endless modes the effect stays linear, however loud", "[infinite][ceiling]")
{
    std::vector<float> out[2];
    for (int k = 0; k < 2; ++k)
    {
        Engine e;
        e.setParameter ("mix", 100.0);
        e.setParameter ("decay", 59.0);
        e.setParameter ("width", 200.0);
        e.prepare (kRate, static_cast<int> (kBlock));
        stream (e, 4.0, 3.0, k == 0 ? 0.5f : 4.0f, [&] (double, const float* l, const float*, std::size_t n)
        { out[k].insert (out[k].end(), l, l + n); });
    }
    bool linear = true;
    float peak = 0.0f;
    for (std::size_t i = 0; i < out[0].size(); ++i)
    {
        linear = linear && out[1][i] == 8.0f * out[0][i];
        peak = std::max (peak, std::abs (out[1][i]));
    }
    CHECK (peak > kCeiling); // loud enough for a ceiling to have shown
    CHECK (linear);
}

TEST_CASE ("a -12 dBFS tone is not coloured outside the endless modes", "[infinite][ceiling]")
{
    constexpr double kTone = 220.25, kPi = 3.14159265358979323846;
    Engine e;
    e.setParameter ("mix", 100.0);
    e.setParameter ("mod_depth", 0.0);
    e.prepare (kRate, static_cast<int> (kBlock));
    const std::size_t total = samples (20.0), from = samples (19.0);
    std::vector<float> in (total), l (total), r (total);
    for (std::size_t i = 0; i < total; ++i)
        in[i] = 0.25f * static_cast<float> (std::sin (2.0 * kPi * kTone * static_cast<double> (i) / kRate));
    for (std::size_t pos = 0; pos < total; pos += kBlock)
    {
        const float* ip[2] = { in.data() + pos, in.data() + pos };
        float* op[2] = { l.data() + pos, r.data() + pos };
        e.process (ip, 2, op, 2, static_cast<int> (std::min (kBlock, total - pos)));
    }
    // Least squares fit of the tone over the last second; what is left is distortion.
    double ss = 0.0, cc = 0.0, sc = 0.0, ys = 0.0, yc = 0.0;
    for (std::size_t i = from; i < total; ++i)
    {
        const double w = 2.0 * kPi * kTone * static_cast<double> (i) / kRate, s = std::sin (w), c = std::cos (w);
        ss += s * s; cc += c * c; sc += s * c; ys += l[i] * s; yc += l[i] * c;
    }
    const double det = ss * cc - sc * sc, a = (ys * cc - yc * sc) / det, b = (yc * ss - ys * sc) / det;
    double tone = 0.0, rest = 0.0;
    for (std::size_t i = from; i < total; ++i)
    {
        const double w = 2.0 * kPi * kTone * static_cast<double> (i) / kRate;
        const double fit = a * std::sin (w) + b * std::cos (w);
        tone += fit * fit;
        rest += (l[i] - fit) * (l[i] - fit);
    }
    REQUIRE (tone > 0.0);
    CHECK (std::sqrt (rest / tone) < 0.001);
}

TEST_CASE ("a constant input does not pile up in an endless tail", "[infinite][ceiling][slow]")
{
    for (const double density : { 80.0, 0.0 })
    {
        CAPTURE (density);
        Engine e = infinite();
        e.setParameter ("density", density);
        e.prepare (kRate, static_cast<int> (kBlock));
        std::vector<float> in (kBlock, 0.01f), l (kBlock), r (kBlock);
        double early = 0.0, late = 0.0, second = 0.0, loudest = 0.0;
        std::size_t counted = 0;
        for (std::size_t pos = 0; pos < samples (60.0); pos += kBlock)
        {
            const float* ip[2] = { in.data(), in.data() };
            float* op[2] = { l.data(), r.data() };
            e.process (ip, 2, op, 2, static_cast<int> (kBlock));
            if (pos < samples (10.0))
                continue;
            double sum = 0.0;
            for (std::size_t i = 0; i < kBlock; ++i)
                sum += static_cast<double> (l[i]) * l[i];
            if (pos < samples (20.0))
                early += sum;
            else if (pos >= samples (50.0))
                late += sum;
            second += sum;
            if ((counted += kBlock) >= samples (1.0))
            {
                loudest = std::max (loudest, second / static_cast<double> (counted));
                second = 0.0;
                counted = 0;
            }
        }
        CHECK (10.0 * std::log10 (loudest + 1.0e-30) < -40.0);
        // Ten-second windows: what stays in the loop beats too slowly for shorter ones.
        CHECK (std::abs (10.0 * std::log10 ((late + 1.0e-30) / (early + 1.0e-30))) < 1.0);
    }
}
