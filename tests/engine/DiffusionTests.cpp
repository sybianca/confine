// SPDX-License-Identifier: AGPL-3.0-only
// CONF-13: input diffusion driven by Density.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>
#include <vector>

#include "Diffuser.h"
#include "Engine.h"

using Catch::Approx;
using confine::Diffuser;
using confine::Engine;

namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr float kPresent = 1.0e-6f; // below this a sample counts as silence (-120 dBFS)

std::vector<float> noise (std::size_t n, unsigned seed)
{
    std::mt19937 gen (seed);
    std::uniform_real_distribution<float> dist (-1.0f, 1.0f);
    std::vector<float> v (n);
    for (auto& x : v)
        x = dist (gen);
    return v;
}

Diffuser makeDiffuser (double sampleRate, double densityPercent, bool right = false)
{
    Diffuser d;
    d.prepare (sampleRate, right ? confine::kRightDiffusionMs : confine::kLeftDiffusionMs, densityPercent);
    return d;
}

std::vector<float> impulseResponse (Diffuser& d, std::size_t n)
{
    std::vector<float> h (n);
    for (std::size_t i = 0; i < n; ++i)
        h[i] = d.process (i == 0 ? 1.0f : 0.0f);
    return h;
}

float maxStep (const std::vector<float>& x, std::size_t from, std::size_t to)
{
    float m = 0.0f;
    for (std::size_t i = from + 1; i < to; ++i)
        m = std::max (m, std::abs (x[i] - x[i - 1]));
    return m;
}
} // namespace

TEST_CASE ("Density 0: the diffuser returns its input bit for bit")
{
    for (const double rate : { 44100.0, 48000.0, 192000.0 })
    {
        auto d = makeDiffuser (rate, 0.0);
        const auto in = noise (20000, 1);
        for (const float x : in)
        {
            const float y = d.process (x);
            REQUIRE (std::memcmp (&x, &y, sizeof (float)) == 0);
        }
    }
}

TEST_CASE ("after Density went up and back to 0 the diffuser behaves as if it never ran")
{
    constexpr int kRamp = 960;
    auto used = makeDiffuser (48000.0, 0.0);
    for (const float x : noise (3000, 2))
        used.process (x);
    used.setDensity (60.0, kRamp);
    for (const float x : noise (8000, 3))
        used.process (x);
    used.setDensity (0.0, kRamp);
    for (const float x : noise (8000, 4))
        used.process (x);

    // Density is 0 again and has settled: the stage must have left nothing behind.
    auto fresh = makeDiffuser (48000.0, 0.0);
    for (const float x : noise (4000, 5))
    {
        const float a = used.process (x), b = fresh.process (x);
        REQUIRE (std::memcmp (&a, &b, sizeof (float)) == 0);
    }
    // And it can start again from silence: same result as a fresh one ramping up.
    used.setDensity (100.0, kRamp);
    fresh.setDensity (100.0, kRamp);
    for (const float x : noise (4000, 6))
        REQUIRE (used.process (x) == fresh.process (x));
}

TEST_CASE ("Density 100: the diffuser is an all-pass, it keeps the energy of an impulse within 0.01 dB")
{
    for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const bool right : { false, true })
        {
            CAPTURE (rate, right);
            auto d = makeDiffuser (rate, 100.0, right);
            const auto h = impulseResponse (d, static_cast<std::size_t> (rate * 3.0));
            double energy = 0.0;
            for (const float x : h)
                energy += static_cast<double>(x) * x;
            CHECK (10.0 * std::log10 (energy) == Approx (0.0).margin (0.01));
        }
}

TEST_CASE ("the dry share follows Density, the coefficient is kMaxDiffusionCoefficient times Density")
{
    // First sample of the impulse response: cos(a) + sin(a) * c^4, with a = Density * pi / 2.
    for (const double density : { 0.0, 25.0, 50.0, 100.0 })
    {
        CAPTURE (density);
        const double w = density / 100.0, c = static_cast<double> (confine::kMaxDiffusionCoefficient) * w;
        auto d = makeDiffuser (48000.0, density);
        const auto h = impulseResponse (d, 8);
        CHECK (static_cast<double> (h[0]) == Approx (std::cos (w * kPi / 2.0) + std::sin (w * kPi / 2.0) * c * c * c * c).margin (1.0e-6));
    }
}

TEST_CASE ("the first diffused echo comes after the shortest stage, whatever the sample rate")
{
    for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const bool right : { false, true })
        {
            CAPTURE (rate, right);
            const auto& ms = right ? confine::kRightDiffusionMs : confine::kLeftDiffusionMs;
            auto d = makeDiffuser (rate, 100.0, right);
            const auto h = impulseResponse (d, 4000);
            std::size_t first = 1;
            while (first < h.size() && std::abs (h[first]) < kPresent)
                ++first;
            CHECK (static_cast<long> (first) == std::lround (ms[0] * rate / 1000.0));
        }
}

TEST_CASE ("Density 100 spreads the first echo of the network, Density 0 leaves a single sample")
{
    const auto firstEchoSamples = [] (double density)
    {
        Engine e;
        for (const auto& [id, v] : std::vector<std::pair<const char*, double>> { { "mix", 100 }, { "spread", 0 }, { "density", density },
                                                                                { "size", 200 }, { "decay", 8 }, { "low_decay", 100 }, { "high_decay", 100 }, { "mod_depth", 0 } })
            REQUIRE (e.setParameter (id, v));
        e.prepare (48000.0, 512);
        std::vector<float> in (24000, 0.0f), out (24000, 0.0f);
        in[0] = 1.0f;
        const float* i[2] = { in.data(), in.data() };
        float* o[2] = { out.data(), out.data() };
        // Left and right alias on purpose: only the left output is read.
        std::vector<float> outR (24000, 0.0f);
        o[1] = outR.data();
        for (std::size_t pos = 0; pos < in.size(); pos += 512)
        {
            const int len = static_cast<int> (std::min<std::size_t> (512, in.size() - pos));
            const float* ip[2] = { i[0] + pos, i[1] + pos };
            float* op[2] = { o[0] + pos, o[1] + pos };
            e.process (ip, 2, op, 2, len);
        }
        std::size_t first = 0;
        while (first < out.size() && std::abs (out[first]) < kPresent)
            ++first;
        int count = 0;
        for (std::size_t n = first; n < std::min (out.size(), first + 2400); ++n)
            count += std::abs (out[n]) >= kPresent ? 1 : 0;
        return count;
    };
    CHECK (firstEchoSamples (0.0) == 1);
    CHECK (firstEchoSamples (100.0) >= 20);
}

TEST_CASE ("Spread 0, Density 0: nothing but the echoes, one sample each")
{
    constexpr int kSizeMs = 100, kRate = 48000, kSeconds = 2;
    Engine e;
    for (const auto& [id, v] : std::vector<std::pair<const char*, double>> { { "mix", 100 }, { "spread", 0 }, { "density", 0 },
                                                                            { "size", kSizeMs }, { "decay", 8 }, { "low_decay", 100 }, { "high_decay", 100 },
                                                                            { "mod_depth", 0 } })
        REQUIRE (e.setParameter (id, v));
    e.prepare (kRate, 512);
    std::vector<float> in (kRate * kSeconds, 0.0f), left (in.size(), 0.0f), right (in.size(), 0.0f);
    in[0] = 1.0f;
    for (std::size_t pos = 0; pos < in.size(); pos += 512)
    {
        const int len = static_cast<int> (std::min<std::size_t> (512, in.size() - pos));
        const float* ip[2] = { in.data() + pos, in.data() + pos };
        float* op[2] = { left.data() + pos, right.data() + pos };
        e.process (ip, 2, op, 2, len);
    }
    int present = 0;
    for (const float x : left)
        present += std::abs (x) >= kPresent ? 1 : 0;
    CHECK (present == kSeconds * 1000 / kSizeMs - 1); // echoes at 100, 200 ... 1900 ms; the one at 2000 ms is out
}

TEST_CASE ("sweeping Density 0 to 100 and back in one second does not click")
{
    constexpr double kRate = 48000.0;
    constexpr std::size_t kBlock = 64, kSettle = 96000, kSweep = 48000, kTail = 96000;
    std::vector<float> in (kSettle + 2 * kSweep + kTail);
    for (std::size_t i = 0; i < in.size(); ++i)
        in[i] = 0.25f * static_cast<float> (std::sin (2.0 * kPi * 220.0 * static_cast<double> (i) / kRate));

    const auto renderSweep = [&] (double from, double to)
    {
        Engine e;
        for (const auto& [id, v] : std::vector<std::pair<const char*, double>> { { "mix", 50 }, { "size", 120 }, { "decay", 0.6 }, { "density", from } })
            REQUIRE (e.setParameter (id, v));
        e.prepare (kRate, static_cast<int> (kBlock));
        std::vector<float> l (in.size()), r (in.size());
        for (std::size_t pos = 0; pos < in.size(); pos += kBlock)
        {
            if (to != from && pos >= kSettle && pos < kSettle + 2 * kSweep)
            {
                const double t = static_cast<double> (pos - kSettle) / static_cast<double> (kSweep); // 0..2
                e.setParameter ("density", from + (to - from) * (t < 1.0 ? t : 2.0 - t));
            }
            const float* ip[2] = { in.data() + pos, in.data() + pos };
            float* op[2] = { l.data() + pos, r.data() + pos };
            e.process (ip, 2, op, 2, static_cast<int> (std::min (kBlock, in.size() - pos)));
        }
        return l;
    };

    const auto steadyLow = renderSweep (0.0, 0.0), steadyHigh = renderSweep (100.0, 100.0);
    const auto swept = renderSweep (0.0, 100.0);
    const float steady = std::max (maxStep (steadyLow, kSettle, in.size()), maxStep (steadyHigh, kSettle, in.size()));
    CHECK (maxStep (swept, kSettle, in.size()) <= 1.5f * steady + 0.002f);
}
