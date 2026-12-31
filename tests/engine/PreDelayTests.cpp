// SPDX-License-Identifier: AGPL-3.0-only
// CONF-14: Pre-delay holds the effect back, never the dry signal.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>
#include <utility>
#include <vector>

#include "Engine.h"
#include "PreDelay.h"

using Catch::Approx;
using confine::Engine;
using confine::PreDelay;

namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr float kPresent = 1.0e-6f; // -120 dBFS
constexpr std::size_t kBlock = 512;
using Settings = std::vector<std::pair<const char*, double>>;

struct Stereo
{
    std::vector<float> l, r;
    explicit Stereo (std::size_t n) : l (n, 0.0f), r (n, 0.0f) {}
};

void run (Engine& e, const Stereo& in, Stereo& out, std::size_t from, std::size_t to)
{
    for (std::size_t pos = from; pos < to; pos += kBlock)
    {
        const float* i[2] = { in.l.data() + pos, in.r.data() + pos };
        float* o[2] = { out.l.data() + pos, out.r.data() + pos };
        e.process (i, 2, o, 2, static_cast<int> (std::min (kBlock, to - pos)));
    }
}

void setup (Engine& e, const Settings& s, double sampleRate)
{
    for (const auto& [id, v] : s)
        REQUIRE (e.setParameter (id, v));
    e.prepare (sampleRate, static_cast<int> (kBlock));
}

std::size_t firstSound (const Stereo& x, std::size_t from = 0)
{
    std::size_t n = from;
    while (n < x.l.size() && std::abs (x.l[n]) < kPresent && std::abs (x.r[n]) < kPresent)
        ++n;
    return n;
}

long samplesFor (double ms, double sampleRate) { return std::lround (ms * sampleRate / 1000.0); }

float maxStep (const std::vector<float>& x, std::size_t from, std::size_t to)
{
    float m = 0.0f;
    for (std::size_t i = from + 1; i < to; ++i)
        m = std::max (m, std::abs (x[i] - x[i - 1]));
    return m;
}
} // namespace

TEST_CASE ("the first sound of the effect arrives at Pre-delay plus the shortest line, within one sample", "[slow]")
{
    constexpr double kSizeMs = 120.0;
    for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const double preMs : { 0.0, 1.0, 40.0, 500.0, 2000.0 })
            for (const double spread : { 0.0, 62.0, 100.0 })
                for (const double density : { 0.0, 80.0, 100.0 })
                {
                    CAPTURE (rate, preMs, spread, density);
                    Engine e;
                    setup (e, { { "mix", 100 }, { "size", kSizeMs }, { "spread", spread }, { "density", density }, { "pre_delay", preMs }, { "mod_depth", 0 } }, rate);
                    Stereo in (static_cast<std::size_t> (samplesFor (preMs + 2.0 * kSizeMs, rate))), out (in.l.size());
                    in.l[0] = in.r[0] = 1.0f;
                    run (e, in, out, 0, in.l.size());
                    const double shortestMs = kSizeMs * std::pow (12.0, -spread / 100.0); // SPEC.md rule 1
                    const long expected = samplesFor (preMs, rate) + samplesFor (shortestMs, rate);
                    CHECK (std::abs (static_cast<long> (firstSound (out)) - expected) <= 1);
                }
}

TEST_CASE ("Pre-delay never touches the dry signal")
{
    std::mt19937 gen (14);
    std::uniform_real_distribution<float> dist (-1.0f, 1.0f);
    Stereo in (20000), out (20000);
    for (std::size_t i = 0; i < in.l.size(); ++i)
    {
        in.l[i] = dist (gen);
        in.r[i] = dist (gen);
    }
    Engine e;
    setup (e, { { "mix", 0 }, { "pre_delay", 500 } }, 48000.0);
    run (e, in, out, 0, in.l.size());
    CHECK (std::memcmp (in.l.data(), out.l.data(), in.l.size() * sizeof (float)) == 0);
    CHECK (std::memcmp (in.r.data(), out.r.data(), in.r.size() * sizeof (float)) == 0);
}

TEST_CASE ("Pre-delay 0 adds no sample, and a steady Pre-delay is an exact delay")
{
    for (const double ms : { 0.0, 10.0, 2000.0 })
    {
        CAPTURE (ms);
        PreDelay d;
        d.prepare (48000.0, 2000.0, ms);
        const long delay = samplesFor (ms, 48000.0);
        for (long n = 0; n < delay + 1000; ++n)
        {
            float l = static_cast<float> (n + 1), r = -l;
            d.process (l, r);
            const float expected = n < delay ? 0.0f : static_cast<float> (n - delay + 1);
            REQUIRE (l == expected);
            REQUIRE (r == -expected);
        }
    }
}

TEST_CASE ("a new Pre-delay crossfades between two read heads over 50 ms, without gliding")
{
    constexpr long kOld = 480, kNew = 960, kFade = 2400, kStart = 4000;
    PreDelay d;
    d.prepare (48000.0, 2000.0, 10.0);
    for (long n = 0; n < kStart + kFade + 1000; ++n)
    {
        if (n == kStart)
            d.setDelayMs (20.0);
        float l = static_cast<float> (n), r = l;
        d.process (l, r);
        if (n < kNew)
            continue;
        const double mix = std::clamp (static_cast<double> (n - kStart + 1) / kFade, 0.0, 1.0);
        const double expected = static_cast<double> (n - kOld) - mix * static_cast<double> (kNew - kOld);
        REQUIRE (static_cast<double> (l) == Approx (expected).margin (0.01));
    }
}

TEST_CASE ("changes during a fade end on the latest Pre-delay")
{
    PreDelay d;
    d.prepare (48000.0, 2000.0, 10.0);
    float l = 0.0f, r = 0.0f;
    d.setDelayMs (300.0);
    d.process (l, r);
    d.setDelayMs (900.0);
    d.process (l, r);
    d.setDelayMs (100.0);
    for (int n = 0; n < 48000; ++n) // lets both fades finish and the lines drain
    {
        l = r = 0.0f;
        d.process (l, r);
    }
    long arrived = -1;
    for (long n = 0; n < 48000 && arrived < 0; ++n)
    {
        l = r = n == 0 ? 1.0f : 0.0f;
        d.process (l, r);
        if (l != 0.0f)
            arrived = n;
    }
    CHECK (arrived == 4800);
}

TEST_CASE ("changing Pre-delay mid-signal does not click")
{
    constexpr std::size_t kSettle = 48000 * 4, kAfter = 48000 * 4;
    Stereo in (kSettle + kAfter);
    for (std::size_t i = 0; i < in.l.size(); ++i)
        in.l[i] = in.r[i] = 0.25f * static_cast<float> (std::sin (2.0 * kPi * 220.0 * static_cast<double> (i) / 48000.0));

    for (const auto& [from, to] : std::vector<std::pair<double, double>> { { 40, 200 }, { 200, 0 }, { 0, 2000 }, { 2000, 41 } })
    {
        CAPTURE (from, to);
        Engine e;
        setup (e, { { "mix", 50 }, { "size", 120 }, { "decay", 0.6 }, { "pre_delay", from } }, 48000.0);
        Stereo out (in.l.size());
        run (e, in, out, 0, kSettle);
        REQUIRE (e.setParameter ("pre_delay", to));
        run (e, in, out, kSettle, in.l.size());
        const float steady = std::max (maxStep (out.l, kSettle - 24000, kSettle), maxStep (out.l, in.l.size() - 12000, in.l.size()));
        CHECK (maxStep (out.l, kSettle - 1, in.l.size() - 12000) <= 1.5f * steady + 0.002f);
    }
}

TEST_CASE ("the tail announced to the host is Pre-delay, the first pass and Decay")
{
    constexpr double kFirstPass = 0.12; // Size 0: diffusion and modulation alone
    CHECK (Engine::tailSeconds (8.0, 2000.0, 0.0) == Approx (10.0 + kFirstPass));
    CHECK (Engine::tailSeconds (8.0, 0.0, 0.0) == Approx (8.0 + kFirstPass));
    CHECK (Engine::tailSeconds (8.0, 0.0, 0.0, false, 1000.0) == Approx (9.0 + kFirstPass));
}
