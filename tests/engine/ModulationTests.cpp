// SPDX-License-Identifier: AGPL-3.0-only
// CONF-17: the tail moves, and never by more pitch than Depth asks for.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstring>
#include <random>
#include <vector>

#include "Engine.h"
#include "Modulation.h"

using Catch::Approx;
using confine::Engine;
using confine::Modulation;

namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr int kLines = 16;
constexpr double kMaxExcursionSeconds = 0.020; // SPEC.md rule 9
constexpr double kSlack = 1.001;               // discrete time: a step is not quite a derivative

// Cents heard when the delay moves by `step` samples per sample; the downward side is the larger one.
double centsFor (double step) { return -1200.0 * std::log2 (1.0 - step); }

struct Motion
{
    double worstCents = 0.0, worstExcursion = 0.0;
};

// Follows the offsets of every line for `samples` samples.
Motion follow (Modulation& m, int length, std::size_t samples, std::array<double, kLines>& previous)
{
    Motion out;
    for (std::size_t n = 0; n < samples; ++n)
    {
        m.advance();
        for (int i = 0; i < kLines; ++i)
        {
            const double now = m.offset (i, length);
            auto& before = previous[static_cast<std::size_t> (i)];
            out.worstCents = std::max (out.worstCents, centsFor (std::abs (now - before)));
            out.worstExcursion = std::max (out.worstExcursion, std::abs (now));
            before = now;
        }
    }
    return out;
}

std::array<double, kLines> offsetsNow (const Modulation& m, int length)
{
    std::array<double, kLines> x {};
    for (int i = 0; i < kLines; ++i)
        x[static_cast<std::size_t> (i)] = m.offset (i, length);
    return x;
}
} // namespace

TEST_CASE ("the pitch moves as far as Depth and no further, within 20 ms and a quarter of the line", "[modulation][slow]")
{
    for (const double rate : { 44100.0, 192000.0 })
        for (const double cents : { 1.0, 8.0, 50.0 })
            for (const double hz : { 0.01, 0.3, 10.0 })
                for (const double lineMs : { 1.0, 27.0, 2000.0 })
                {
                    CAPTURE (rate, cents, hz, lineMs);
                    const int length = static_cast<int> (std::lround (lineMs * rate / 1000.0));
                    Modulation m;
                    m.prepare (rate, cents, hz);
                    auto previous = offsetsNow (m, length);
                    // One period, between 2 and 25 s. Not written as std::max (2.0, std::min (25.0, 1.0 / hz)):
                    // MSVC 19.52 /O2 compiles that into a read through a wild pointer.
                    const auto samples = static_cast<std::size_t> (rate * std::clamp (1.0 / hz, 2.0, 25.0));
                    const Motion got = follow (m, length, samples, previous);

                    const double limit = std::min (kMaxExcursionSeconds * rate, 0.25 * length);
                    CHECK (got.worstCents > 0.0);
                    CHECK (got.worstCents <= cents * kSlack);
                    CHECK (got.worstExcursion <= limit * kSlack);
                    // The value announced for the longest line is the one really obtained.
                    CHECK (got.worstCents == Approx (Modulation::achievedCents (cents, hz, lineMs)).epsilon (0.01));
                }
}

TEST_CASE ("turning Depth and Rate never moves the pitch beyond the deepest setting in play", "[modulation]")
{
    constexpr double kRate = 48000.0;
    const int length = 4800;
    std::mt19937 rng (3);
    std::uniform_real_distribution<double> depth (0.0, 50.0), logHz (std::log (0.01), std::log (10.0));
    Modulation m;
    m.prepare (kRate, 8.0, 0.3);
    auto previous = offsetsNow (m, length);
    double deepest = 8.0, worstOverDeepest = 0.0;
    for (int change = 0; change < 400; ++change)
    {
        const double cents = change % 5 == 4 ? 0.0 : depth (rng);
        deepest = std::max (deepest, cents);
        m.setTargets (cents, std::exp (logHz (rng)));
        const Motion got = follow (m, length, 64 + rng() % 9600, previous);
        worstOverDeepest = std::max (worstOverDeepest, got.worstCents / deepest);
    }
    CHECK (worstOverDeepest <= kSlack);

    // Once a setting is left alone, it is reached: the excursion does not stay stuck.
    m.setTargets (8.0, 0.3);
    follow (m, length, static_cast<std::size_t> (kRate * 8.0), previous);
    CHECK (follow (m, length, static_cast<std::size_t> (kRate * 4.0), previous).worstCents == Approx (8.0).epsilon (0.01));
}

TEST_CASE ("the 16 lines move with 16 different phases", "[modulation]")
{
    Modulation m;
    m.prepare (48000.0, 8.0, 1.0);
    for (int n = 0; n < 1234; ++n)
        m.advance();
    std::array<std::vector<double>, kLines> paths;
    for (int n = 0; n < 48000; ++n) // one whole period
    {
        m.advance();
        for (int i = 0; i < kLines; ++i)
            paths[static_cast<std::size_t> (i)].push_back (m.offset (i, 48000));
    }
    for (std::size_t a = 0; a < kLines; ++a)
        for (std::size_t b = a + 1; b < kLines; ++b)
        {
            double difference = 0.0;
            for (std::size_t n = 0; n < paths[a].size(); ++n)
                difference = std::max (difference, std::abs (paths[a][n] - paths[b][n]));
            CAPTURE (a, b);
            CHECK (difference > 1.0); // samples
        }
}

TEST_CASE ("Depth 0 stops the modulation entirely, also after it has been on", "[modulation]")
{
    Modulation m;
    m.prepare (48000.0, 0.0, 0.3);
    CHECK_FALSE (m.active());
    m.setTargets (50.0, 0.3);
    m.advance();
    CHECK (m.active());
    for (int n = 0; n < 48000; ++n)
        m.advance();
    m.setTargets (0.0, 0.3);
    for (int n = 0; n < 2 * 48000; ++n)
        m.advance();
    CHECK_FALSE (m.active());
    CHECK (m.offset (3, 4800) == 0.0);
}

// --- In the engine -------------------------------------------------------------------------------

namespace
{
constexpr std::size_t kBlock = 512;

std::vector<float> render (const std::vector<float>& in, double rate, double depth, double hz, double swirl = 0.0)
{
    Engine e;
    e.setParameter ("swirl", swirl);
    e.setParameter ("mix", 100.0);
    e.setParameter ("pre_delay", 0.0);
    e.setParameter ("size", 60.0);
    e.setParameter ("decay", 3.0);
    e.setParameter ("high_decay", 100.0);
    e.setParameter ("mod_depth", depth);
    e.setParameter ("mod_rate", hz);
    e.prepare (rate, static_cast<int> (kBlock));
    std::vector<float> l (in.size()), r (in.size());
    for (std::size_t pos = 0; pos < in.size(); pos += kBlock)
    {
        const float* ip[2] = { in.data() + pos, in.data() + pos };
        float* op[2] = { l.data() + pos, r.data() + pos };
        e.process (ip, 2, op, 2, static_cast<int> (std::min (kBlock, in.size() - pos)));
    }
    return l;
}

void fft (std::vector<std::complex<double>>& a)
{
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i)
    {
        std::size_t bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1)
            j ^= bit;
        j |= bit;
        if (i < j)
            std::swap (a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1)
    {
        const auto step = std::polar (1.0, -2.0 * kPi / static_cast<double> (len));
        for (std::size_t i = 0; i < n; i += len)
        {
            std::complex<double> w = 1.0;
            for (std::size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= step;
            }
        }
    }
}

// Share of the energy of x[from, from + 2^15) farther than `halfWidth` Hz from `centre`.
double shareOutside (const std::vector<float>& x, std::size_t from, double rate, double centre, double halfWidth)
{
    constexpr std::size_t kSize = 1u << 15;
    std::vector<std::complex<double>> a (kSize);
    for (std::size_t i = 0; i < kSize; ++i)
        a[i] = static_cast<double> (x[from + i]) * (0.5 - 0.5 * std::cos (2.0 * kPi * static_cast<double> (i) / kSize));
    fft (a);
    double total = 0.0, outside = 0.0;
    for (std::size_t k = 1; k < kSize / 2; ++k)
    {
        const double energy = std::norm (a[k]);
        total += energy;
        if (std::abs (static_cast<double> (k) * rate / kSize - centre) > halfWidth)
            outside += energy;
    }
    return outside / total;
}
} // namespace

TEST_CASE ("a sine through the effect stays within Depth of its pitch", "[modulation]")
{
    constexpr double kTone = 10000.0, kWindowMarginHz = 6.0;
    for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const auto& [depth, hz] : { std::pair { 8.0, 0.3 }, std::pair { 25.0, 1.0 }, std::pair { 50.0, 10.0 } })
        {
            CAPTURE (rate, depth, hz);
            std::vector<float> in (static_cast<std::size_t> (rate * 6.0));
            for (std::size_t i = 0; i < in.size(); ++i)
                in[i] = 0.25f * static_cast<float> (std::sin (2.0 * kPi * kTone * static_cast<double> (i) / rate));
            const auto out = render (in, rate, depth, hz);
            const auto from = static_cast<std::size_t> (rate * 4.0);
            const double reach = kTone * (std::exp2 (depth / 1200.0) - 1.0);
            // Frequency modulation spreads past its peak deviation: Carson's band (deviation + rate) holds
            // 98 % of the energy, one more rate on each side holds more than 99 %.
            CHECK (shareOutside (out, from, rate, kTone, reach + 2.0 * hz + kWindowMarginHz) < 0.01);
            CHECK (shareOutside (out, from, rate, kTone, kWindowMarginHz) > 0.2); // it does move
        }
}

TEST_CASE ("with Depth 0 the Rate is not heard at all", "[modulation]")
{
    std::vector<float> in (48000);
    std::mt19937 rng (5);
    std::uniform_real_distribution<float> d (-0.5f, 0.5f);
    for (auto& v : in)
        v = d (rng);
    const auto a = render (in, 48000.0, 0.0, 0.01), b = render (in, 48000.0, 0.0, 10.0);
    CHECK (std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) == 0);
    const auto c = render (in, 48000.0, 8.0, 0.3);
    CHECK (std::memcmp (a.data(), c.data(), a.size() * sizeof (float)) != 0);
}

TEST_CASE ("the Depth really obtained is that of the median line")
{
    using confine::Engine;
    // Spread 0: every line lasts Size.
    CHECK (Engine::achievedDepthCents (50.0, 0.01, 2000.0, 0.0)
           == Catch::Approx (confine::Modulation::achievedCents (50.0, 0.01, 2000.0)));
    CHECK (Engine::achievedDepthCents (50.0, 0.01, 320.0, 50.0) < 10.0); // a slow Rate leaves no room
    CHECK (Engine::achievedDepthCents (8.0, 0.5, 320.0, 50.0) == Catch::Approx (8.0).margin (0.01));
}

// CONF-45: Swirl lets the movement into the loop, where it piles up from one pass to the next.
TEST_CASE ("Swirl makes the movement pile up in the loop", "[modulation][swirl]")
{
    constexpr double kRate = 48000.0, kTone = 5000.0, kDepth = 8.0, kHz = 0.3, kWindowMarginHz = 6.0;
    std::vector<float> in (static_cast<std::size_t> (kRate * 3.0));
    for (std::size_t i = 0; i < static_cast<std::size_t> (kRate * 0.5); ++i)
        in[i] = 0.25f * static_cast<float> (std::sin (2.0 * kPi * kTone * static_cast<double> (i) / kRate));
    const double reach = kTone * (std::exp2 (kDepth / 1200.0) - 1.0) + 2.0 * kHz + kWindowMarginHz;
    const auto late = static_cast<std::size_t> (kRate * 1.5);
    const double still = shareOutside (render (in, kRate, kDepth, kHz), late, kRate, kTone, reach);
    const double swirled = shareOutside (render (in, kRate, kDepth, kHz, 100.0), late, kRate, kTone, reach);
    CAPTURE (still, swirled);
    CHECK (still < 0.05);
    CHECK (swirled > 0.3);
}

TEST_CASE ("with Depth 0 Swirl changes nothing at all", "[modulation][swirl]")
{
    std::vector<float> in (48000);
    std::mt19937 rng (5);
    std::uniform_real_distribution<float> d (-0.5f, 0.5f);
    for (auto& v : in)
        v = d (rng);
    const auto a = render (in, 48000.0, 0.0, 0.3), b = render (in, 48000.0, 0.0, 0.3, 100.0);
    CHECK (std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) == 0);
}
