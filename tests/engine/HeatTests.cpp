// SPDX-License-Identifier: AGPL-3.0-only
// CONF-47 and CONF-71: saturation in the loop; only at the very top does the tail sustain itself.
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <random>
#include <string_view>
#include <utility>
#include <vector>

#include "Ceiling.h"
#include "Engine.h"

using confine::Engine;

namespace
{
constexpr double kRate = 48000.0;
constexpr std::size_t kBlock = 256;
constexpr float kCeiling = 1.9952623f; // +6 dBFS (SPEC.md)
constexpr double kForever = std::numeric_limits<double>::infinity();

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

TEST_CASE ("with enough Heat the tail sustains itself", "[heat]")
{
    const auto cold = run ({}, 30.0, 0.5, 0.25f), hot = run ({ { "heat", 100.0 } }, 30.0, 0.5, 0.25f);
    CHECK (levelDb (cold.l, 28.0, 2.0) < levelDb (cold.l, 0.5, 0.5) - 60.0);
    CHECK (levelDb (hot.l, 28.0, 2.0) > levelDb (hot.l, 0.5, 0.5) - 30.0);
    CHECK (std::abs (levelDb (hot.l, 28.0, 2.0) - levelDb (hot.l, 18.0, 2.0)) < 3.0); // it settles
}

TEST_CASE ("most of the Heat range still dies away", "[heat][slow]")
{
    const auto cold = run ({}, 30.0, 0.5, 0.25f);
    for (const double amount : { 25.0, 50.0, 75.0 })
    {
        INFO (amount << " %");
        const auto warm = run ({ { "heat", amount } }, 30.0, 0.5, 0.25f);
        CHECK (levelDb (warm.l, 28.0, 2.0) < levelDb (warm.l, 0.5, 0.5) - 60.0);
        CHECK (levelDb (warm.l, 9.0, 1.0) > levelDb (cold.l, 9.0, 1.0)); // and lasts longer on the way
        CHECK (std::isfinite (Engine::tailSeconds (8.0, 0.0, 0.0, false, 320.0, amount, 62.0)));
    }
}

TEST_CASE ("Heat sustains from the same point at any Size", "[heat]")
{
    for (const double size : { 40.0, 320.0, 1500.0 })
    {
        INFO (size << " ms");
        CHECK (std::isfinite (Engine::tailSeconds (20.0, 0.0, 0.0, false, size, 90.0, 62.0)));
        CHECK (Engine::tailSeconds (20.0, 0.0, 0.0, false, size, 100.0, 62.0) == kForever);
    }
}

TEST_CASE ("an endless tail does not fade under Heat", "[heat][slow]")
{
    // With nothing taken by Decay there is no share to give back: the saturator alone would wear the tail down.
    for (const double amount : { 30.0, 70.0, 100.0 })
    {
        INFO (amount << " %");
        const auto out = run ({ { "decay", 60.0 }, { "heat", amount } }, 70.0, 2.0, 0.25f);
        CHECK (levelDb (out.l, 60.0, 10.0) > levelDb (out.l, 10.0, 10.0) - 1.5);
    }
}

TEST_CASE ("a sustained tail carries no constant offset", "[heat]")
{
    const auto hot = run ({ { "heat", 100.0 }, { "density", 0.0 }, { "spread", 0.0 } }, 30.0, 0.5, 0.25f);
    double mean = 0.0;
    for (std::size_t i = static_cast<std::size_t> (20.0 * kRate); i < hot.l.size(); ++i)
        mean += hot.l[i];
    CHECK (std::abs (mean / (10.0 * kRate)) < 1.0e-3);
}

TEST_CASE ("Heat stays valid and under +6 dBFS at the loudest settings", "[heat][ceiling]")
{
    const std::pair<const char*, Settings> cases[] = {
        { "full", { { "heat", 100.0 }, { "width", 200.0 } } },
        { "gentle, endless", { { "heat", 2.0 }, { "decay", 60.0 }, { "width", 200.0 } } },
        { "everything", { { "heat", 100.0 }, { "decay", 60.0 }, { "swirl", 100.0 }, { "mod_depth", 50.0 },
                          { "sweep", 100.0 }, { "sweep_res", 100.0 }, { "width", 200.0 }, { "density", 0.0 } } },
    };
    for (const auto& [name, settings] : cases)
    {
        INFO (name);
        const auto out = run (settings, 30.0, 30.0, 1.0f);
        CHECK (out.finite);
        CHECK (out.peak <= kCeiling);
    }
}

TEST_CASE ("a frozen hot tail holds its level", "[heat][freeze]")
{
    const auto out = run ({ { "heat", 100.0 } }, 63.0, 2.0, 0.25f,
                          [] (Engine& e, double t) { e.setParameter ("freeze", t >= 5.0 ? 1.0 : 0.0); });
    CHECK (std::abs (levelDb (out.l, 61.0, 2.0) - levelDb (out.l, 6.0, 2.0)) < 0.5);
}

TEST_CASE ("a tail that Heat sustains is announced as endless", "[heat]")
{
    CHECK (Engine::tailSeconds (8.0, 0.0, 0.0, false, 320.0, 100.0, 62.0) == kForever);
    const double cold = Engine::tailSeconds (0.5, 0.0, 0.0, false, 320.0);
    const double warm = Engine::tailSeconds (0.5, 0.0, 0.0, false, 320.0, 100.0, 0.0);
    CHECK (std::isfinite (warm));
    CHECK (warm > cold);
    CHECK (Engine::tailSeconds (8.0, 0.0, -100.0, false, 320.0, 100.0, 62.0) < 10.0); // the network is not heard
    // What is announced as finite does die.
    const auto out = run ({ { "heat", 100.0 }, { "decay", 0.5 }, { "spread", 0.0 } }, warm + 1.0, 0.5, 0.25f);
    CHECK (levelDb (out.l, 0.5 + warm, 0.4) < levelDb (out.l, 0.25, 0.25) - 60.0); // the noise stops at 0.5 s
}

TEST_CASE ("the saturator's tanh stays close to the real one", "[heat]")
{
    double worst = 0.0;
    float last = -1.0f;
    bool bounded = true, rising = true;
    for (int i = -200000; i <= 200000; ++i)
    {
        const float x = static_cast<float> (i) * 1.0e-4f;
        const float y = confine::fastTanh (x);
        worst = std::max (worst, std::abs (static_cast<double> (y) - std::tanh (static_cast<double> (x))));
        bounded = bounded && std::abs (y) <= 1.0f;
        rising = rising && y >= last - 1.0e-6f;
        last = y;
    }
    CHECK (worst < 1.0e-4);
    CHECK (bounded);
    CHECK (rising);
}

TEST_CASE ("Heat still decays on the shortest lines below the sustain threshold", "[heat][regression]")
{
    // At 48 kHz the shortest line loops 1200 times a second. A small impulse
    // keeps the saturator in its linear region, exposing any excess loop gain.
    for (double heat : { 75.0, 90.0 })
    {
        INFO (heat);
        confine::Network network;
        network.prepare (kRate, 10.0, { 10.0, 100.0, 0.0, 20.0, 100.0, 100.0,
                                        0.0, 1.0, 0.0, false, false, 0.0, heat, 0.0 });
        const auto energy = [&] (int second)
        {
            double sum = 0.0;
            for (int n = 0; n < static_cast<int> (kRate); ++n)
            {
                float l, r;
                network.process (second == 0 && n == 0 ? 0.001f : 0.0f, 0.0f, l, r);
                sum += l * l + r * r;
            }
            return sum;
        };
        const double first = energy (0);
        for (int second = 1; second < 5; ++second)
            energy (second);
        const double last = energy (5);
        REQUIRE (first > 0.0);
        CHECK (last < 0.63 * first); // at least 2 dB down in 5 s (nominally 5 or 3 dB)
    }
}

namespace
{
// Coherent tones over one second after settling. The third harmonic above
// Nyquist is measured at its folded frequency by the same projection.
double toneDb (int rate, double hz, double peak, int harmonic)
{
    confine::Transformer transformer;
    transformer.prepare (rate);
    constexpr double kTwoPi = 6.283185307179586;
    const double step = kTwoPi * hz / rate;
    double sine = 0.0, cosine = 0.0;
    for (int n = -rate; n < rate; ++n)
    {
        const double phase = step * n;
        const double y = transformer.process (static_cast<float> (peak * std::sin (phase)));
        if (n >= 0)
        {
            sine += y * std::sin (phase * harmonic);
            cosine += y * std::cos (phase * harmonic);
        }
    }
    return 20.0 * std::log10 (2.0 * std::hypot (sine, cosine) / (rate * peak));
}
}

TEST_CASE ("Transformer compresses bass while preserving quiet signals and treble", "[heat][regression]")
{
    for (const int rate : { 44100, 48000, 96000, 192000 })
    {
        INFO (rate);
        CHECK (std::abs (toneDb (rate, 80, 0.001, 1)) < 0.1);
        CHECK (std::abs (toneDb (rate, 3000, 0.001, 1)) < 0.01);
        const double bass = toneDb (rate, 80, 0.1, 1);
        const double treble = toneDb (rate, 3000, 0.1, 1);
        CHECK (std::abs (bass + 11.0) < 0.5);
        CHECK (std::abs (treble + 1.2) < 0.25);
        const double hz = std::floor (rate * 0.1875);
        CHECK (toneDb (rate, hz, 0.1, 3) - toneDb (rate, hz, 0.1, 1) < -26.0);
    }
}

TEST_CASE ("Transformer reset clears the crossover and DC filter", "[heat][regression]")
{
    confine::Transformer stage;
    stage.prepare (48000);
    for (int i = 0; i < 512; ++i)
        stage.process (0.25f);
    stage.reset();
    CHECK (stage.process (0.0f) == 0.0f);
    confine::Transformer fresh;
    fresh.prepare (48000);
    CHECK (stage.process (0.1f) == fresh.process (0.1f));
}

TEST_CASE ("Heat progressively extends a quiet decay before self-sustain", "[heat][regression]")
{
    double previous = -300.0;
    for (double amount : { 0.0, 10.0, 25.0, 50.0, 75.0, 90.0, 100.0 })
    {
        INFO (amount);
        const auto out = run ({ { "heat", amount }, { "size", 40.0 }, { "decay", 2.0 },
                                { "low_decay", 100.0 }, { "high_decay", 100.0 },
                                { "mod_depth", 0.0 } }, 3.0, 0.1, 0.0001f);
        const double change = levelDb (out.l, 2.5, 0.4) - levelDb (out.l, 0.5, 0.4);
        CHECK (out.finite);
        CHECK (change > previous);
        if (amount <= 90.0)
            CHECK (change < -5.0);
        else
            CHECK (change > 0.0);
        previous = change;
    }
}
