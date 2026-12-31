// SPDX-License-Identifier: AGPL-3.0-only
// CONF-48 and CONF-70: an octave above what enters the network.
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <random>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine.h"

using confine::Engine;

namespace
{
constexpr double kRate = 48000.0;
constexpr std::size_t kBlock = 256;
constexpr float kCeiling = 1.9952623f; // +6 dBFS (SPEC.md)

using Settings = std::vector<std::pair<std::string_view, double>>;
struct Out
{
    std::vector<float> l;
    float peak = 0.0f;
    bool finite = true;
};

// Noise of `level` for `playing` seconds, then silence; `at` may move a setting on the way.
Out run (const Settings& settings, double total, double playing, float level,
         const std::function<void (Engine&, double)>& at = {})
{
    Engine e;
    e.setParameter ("mix", 100.0);
    for (const auto& [id, value] : settings)
        REQUIRE (e.setParameter (id, value));
    e.prepare (kRate, static_cast<int> (kBlock));
    std::mt19937 rng (3);
    std::uniform_real_distribution<float> noise (-level, level);
    std::vector<float> in (kBlock), l (kBlock), r (kBlock);
    Out out;
    for (std::size_t pos = 0; pos < static_cast<std::size_t> (total * kRate); pos += kBlock)
    {
        const double t = static_cast<double> (pos) / kRate;
        for (auto& v : in)
            v = t < playing ? noise (rng) : 0.0f;
        if (at)
            at (e, t);
        const float* ip[2] = { in.data(), in.data() };
        float* op[2] = { l.data(), r.data() };
        e.process (ip, 2, op, 2, static_cast<int> (kBlock));
        for (std::size_t i = 0; i < kBlock; ++i)
        {
            out.finite = out.finite && std::isfinite (l[i]) && std::isfinite (r[i]);
            out.peak = std::max ({ out.peak, std::abs (l[i]), std::abs (r[i]) });
        }
        out.l.insert (out.l.end(), l.begin(), l.end());
    }
    return out;
}

double levelDb (const std::vector<float>& x, double from, double seconds)
{
    double sum = 0.0;
    const auto a = static_cast<std::size_t> (from * kRate), n = static_cast<std::size_t> (seconds * kRate);
    for (std::size_t i = a; i < a + n; ++i)
        sum += static_cast<double> (x[i]) * x[i];
    return 10.0 * std::log10 (sum / static_cast<double> (n) + 1.0e-30);
}
} // namespace

namespace
{
// Level of one frequency over a second of the tail of a 500 Hz burst.
double toneDb (double shimmer, double hz)
{
    Engine e;
    e.setParameter ("mix", 100.0);
    e.setParameter ("mod_depth", 0.0);
    e.setParameter ("shimmer", shimmer);
    e.prepare (kRate, static_cast<int> (kBlock));
    std::vector<float> in (kBlock), l (kBlock), r (kBlock);
    double re = 0.0, im = 0.0;
    for (std::size_t pos = 0; pos < static_cast<std::size_t> (2.0 * kRate); pos += kBlock)
    {
        for (std::size_t i = 0; i < kBlock; ++i)
        {
            const double t = static_cast<double> (pos + i) / kRate;
            in[i] = t < 0.5 ? static_cast<float> (0.25 * std::sin (6.283185307179586 * 500.0 * t)) : 0.0f;
        }
        const float* ip[2] = { in.data(), in.data() };
        float* op[2] = { l.data(), r.data() };
        e.process (ip, 2, op, 2, static_cast<int> (kBlock));
        for (std::size_t i = 0; i < kBlock; ++i)
        {
            const double t = static_cast<double> (pos + i) / kRate;
            if (t >= 1.0)
            {
                re += l[i] * std::cos (6.283185307179586 * hz * t);
                im += l[i] * std::sin (6.283185307179586 * hz * t);
            }
        }
    }
    return 10.0 * std::log10 (re * re + im * im + 1.0e-30);
}

// Loudest of the frequencies around `hz`: the shifter spreads a tone by the rate of its heads.
double aroundDb (double shimmer, double hz)
{
    double best = -300.0;
    for (double d = -40.0; d <= 40.0; d += 1.0)
        best = std::max (best, toneDb (shimmer, hz + d));
    return best;
}
} // namespace

TEST_CASE ("Shimmer puts the octave above into the tail", "[shimmer][slow]")
{
    CHECK (aroundDb (100.0, 1000.0) > aroundDb (0.0, 1000.0) + 20.0);
}

TEST_CASE ("Shimmer climbs one octave only", "[shimmer][slow]")
{
    // A second trip up would put energy two octaves above the 500 Hz burst.
    CHECK (aroundDb (100.0, 2000.0) < aroundDb (100.0, 1000.0) - 30.0);
}

TEST_CASE ("the tail keeps its length with Shimmer", "[shimmer]")
{
    // High decay at 100 %: the echoes climb, and would otherwise move into a band that dies sooner.
    const auto plain = run ({ { "decay", 6.0 }, { "high_decay", 100.0 } }, 5.0, 0.5, 0.25f);
    const auto high = run ({ { "decay", 6.0 }, { "high_decay", 100.0 }, { "shimmer", 100.0 } }, 5.0, 0.5, 0.25f);
    CHECK (std::abs (levelDb (high.l, 3.5, 1.0) - levelDb (plain.l, 3.5, 1.0)) < 6.0);
    CHECK (high.l != plain.l);
}

TEST_CASE ("a tail with Shimmer dies within the time announced", "[shimmer]")
{
    for (const double decay : { 2.0, 12.0 })
        for (const double amount : { 10.0, 50.0, 100.0 })
        {
            INFO (decay << " s, " << amount << " %");
            const double tail = Engine::tailSeconds (decay, 0.0, 0.0, false, 320.0);
            const auto out = run ({ { "decay", decay }, { "shimmer", amount } }, 0.5 + tail + 0.5, 0.5, 0.25f);
            CHECK (levelDb (out.l, 0.5 + tail, 0.4) < levelDb (out.l, 0.25, 0.25) - 60.0);
        }
}

TEST_CASE ("Shimmer stays valid and under +6 dBFS at the loudest settings", "[shimmer][ceiling]")
{
    const std::pair<const char*, Settings> cases[] = {
        { "full", { { "shimmer", 100.0 }, { "width", 200.0 } } },
        { "gentle, endless", { { "shimmer", 2.0 }, { "decay", 60.0 }, { "width", 200.0 } } },
        { "everything", { { "shimmer", 100.0 }, { "heat", 100.0 }, { "decay", 60.0 }, { "swirl", 100.0 },
                          { "mod_depth", 50.0 }, { "sweep", 100.0 }, { "sweep_res", 100.0 }, { "width", 200.0 },
                          { "density", 0.0 }, { "size", 10.0 } } },
    };
    for (const auto& [name, settings] : cases)
    {
        INFO (name);
        const auto out = run (settings, 30.0, 30.0, 1.0f);
        CHECK (out.finite);
        CHECK (out.peak <= kCeiling);
    }
}

TEST_CASE ("a frozen shimmering tail holds its level", "[shimmer][freeze]")
{
    const auto out = run ({ { "shimmer", 100.0 } }, 63.0, 2.0, 0.25f,
                          [] (Engine& e, double t) { e.setParameter ("freeze", t >= 5.0 ? 1.0 : 0.0); });
    CHECK (std::abs (levelDb (out.l, 61.0, 2.0) - levelDb (out.l, 6.0, 2.0)) < 0.5);
}

TEST_CASE ("Shimmer rejects frequencies that would fold back above the octave limit", "[shimmer][regression]")
{
    for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0 })
    {
        INFO (rate);
        const auto power = [rate] (double cyclesPerSample)
        {
            confine::Shimmer shimmer;
            shimmer.prepare (rate, 100.0);
            double sum = 0.0;
            constexpr int count = 16384;
            for (int n = 0; n < 2 * count; ++n)
            {
                shimmer.advance (1.0f);
                const auto x = static_cast<float> (std::sin (6.283185307179586 * cyclesPerSample * n));
                const float l = shimmer.process (0, x), r = shimmer.process (1, x);
                if (n >= count)
                    sum += l * l + r * r;
            }
            return sum / count;
        };
        CHECK (power (0.125) > 0.1);
        for (double frequency : { 0.251, 0.3125, 0.45 })
        {
            INFO (frequency);
            CHECK (power (frequency) < 1.0e-6); // at least 60 dB down, including sidebands
        }
    }
}

TEST_CASE ("Shimmer preserves transient energy across adjacent samples at 44.1 kHz", "[shimmer][regression]")
{
    // At 44.1 kHz the two heads are an even number of samples apart.
    // Without band limiting they can both miss the same impulse.
    const auto energy = [] (int position)
    {
        confine::Shimmer shimmer;
        shimmer.prepare (44100.0, 100.0);
        double sum = 0.0;
        for (int n = 0; n < 10000; ++n)
        {
            shimmer.advance (1.0f);
            const float y = shimmer.process (0, n == position ? 1.0f : 0.0f);
            sum += y * y;
        }
        return sum;
    };
    const double even = energy (5000), odd = energy (5001);
    REQUIRE (even > 0.0);
    CHECK (std::abs (10.0 * std::log10 (odd / even)) < 0.1);
}
