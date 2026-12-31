// SPDX-License-Identifier: AGPL-3.0-only
// CONF-10: the echo network (Size, Spread, Density).
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <random>
#include <utility>
#include <vector>

#include "Engine.h"
#include "FdnMatrix.h"

using confine::Engine;
using confine::kNumLines;

namespace
{
constexpr double kPi = 3.14159265358979323846;

struct Stereo
{
    std::vector<float> l, r;
    explicit Stereo (std::size_t n = 0) : l (n, 0.0f), r (n, 0.0f) {}
    std::size_t size() const { return l.size(); }
};

using Settings = std::vector<std::pair<const char*, double>>;

void apply (Engine& e, const Settings& s)
{
    for (const auto& [id, v] : s)
        REQUIRE (e.setParameter (id, v));
}

// Processes [from, from + n) of `in` into the same range of `out`.
void run (Engine& e, const Stereo& in, Stereo& out, std::size_t from, std::size_t n, int block = 512, int numIn = 2)
{
    for (std::size_t pos = from; pos < from + n; pos += static_cast<std::size_t> (block))
    {
        const int len = static_cast<int> (std::min (static_cast<std::size_t> (block), from + n - pos));
        const float* i[2] = { in.l.data() + pos, in.r.data() + pos };
        float* o[2] = { out.l.data() + pos, out.r.data() + pos };
        e.process (i, numIn, o, 2, len);
    }
}

Stereo render (const Settings& s, const Stereo& in, double sr = 48000.0, int block = 512, int numIn = 2)
{
    Engine e;
    apply (e, s);
    e.prepare (sr, block);
    Stereo out (in.size());
    run (e, in, out, 0, in.size(), block, numIn);
    return out;
}

Stereo impulse (std::size_t n, float left = 1.0f, float right = 1.0f)
{
    Stereo s (n);
    s.l[0] = left;
    s.r[0] = right;
    return s;
}

Stereo noise (std::size_t n, unsigned seed, float amp = 1.0f)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> u (-amp, amp);
    Stereo s (n);
    for (std::size_t i = 0; i < n; ++i) { s.l[i] = u (rng); s.r[i] = u (rng); }
    return s;
}

bool identical (const std::vector<float>& a, const std::vector<float>& b)
{
    return a.size() == b.size() && std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) == 0;
}

float maxStep (const std::vector<float>& x, std::size_t from, std::size_t to)
{
    float m = 0.0f;
    for (std::size_t i = from + 1; i < to; ++i)
        m = std::max (m, std::abs (x[i] - x[i - 1]));
    return m;
}

const Settings kWet { { "mix", 100.0 } };
} // namespace

TEST_CASE ("Spread 0, Density 0: one echo every Size, within one sample", "[slow]")
{
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (double sizeMs : { 10.0, 100.0, 320.0, 777.7, 2000.0 })
        {
            CAPTURE (sr, sizeMs);
            const double period = sizeMs * sr / 1000.0;
            const int echoes = 3;
            const auto n = static_cast<std::size_t> (period * (echoes + 0.5));
            const auto out = render ({ { "mix", 100 }, { "pre_delay", 0 }, { "spread", 0 }, { "density", 0 }, { "size", sizeMs }, { "decay", 8 },
                                       { "low_decay", 100 }, { "high_decay", 100 }, { "mod_depth", 0 } },
                                     impulse (n), sr);
            std::vector<std::size_t> hits;
            for (std::size_t i = 0; i < n; ++i)
                if (std::max (std::abs (out.l[i]), std::abs (out.r[i])) > 1e-6f)
                    hits.push_back (i);
            REQUIRE (hits.size() == static_cast<std::size_t> (echoes));
            double previous = 0.0;
            const double gain = std::pow (10.0, -3.0 * std::round (period) / sr / 8.0);
            for (int k = 0; k < echoes; ++k)
            {
                const auto at = hits[static_cast<std::size_t> (k)];
                CHECK (std::abs (static_cast<double> (at) - previous - period) <= 1.0);
                previous = static_cast<double> (at);
                CHECK (out.l[at] == Catch::Approx (std::pow (gain, k)).epsilon (1e-3));
                CHECK (out.r[at] == Catch::Approx (std::pow (gain, k)).epsilon (1e-3));
            }
        }
}

TEST_CASE ("Spread 100 %: the shortest line is one twelfth of Size")
{
    const auto out = render ({ { "mix", 100 }, { "pre_delay", 0 }, { "spread", 100 }, { "density", 0 }, { "size", 1200 }, { "mod_depth", 0 } }, impulse (10000));
    std::size_t first = 0;
    while (first < out.size() && std::abs (out.l[first]) + std::abs (out.r[first]) <= 1e-6f)
        ++first;
    CHECK (std::abs (static_cast<double> (first) - 4800.0) <= 1.0);
}

TEST_CASE ("feedback matrix conserves energy within 0.0001 at every Density")
{
    std::mt19937 rng (11);
    std::uniform_real_distribution<float> u (-1.f, 1.f);
    for (int step = 0; step <= 1000; ++step)
    {
        const double angle = step / 1000.0 * kPi / 4.0;
        const auto c = static_cast<float> (std::cos (angle)), s = static_cast<float> (std::sin (angle));
        for (int trial = 0; trial < kNumLines + 8; ++trial)
        {
            float v[kNumLines] = {};
            if (trial < kNumLines) v[trial] = 1.0f;
            else for (auto& x : v) x = u (rng);
            double before = 0.0, after = 0.0;
            for (float x : v) before += static_cast<double> (x) * x;
            confine::applyFeedbackMatrix (v, c, s);
            for (float x : v) after += static_cast<double> (x) * x;
            REQUIRE (std::abs (after / before - 1.0) <= 1e-4);
        }
    }
}

TEST_CASE ("feedback matrix is identity at 0 % and fully mixing at 100 %")
{
    const auto half = static_cast<float> (std::sqrt (0.5));
    for (int line = 0; line < kNumLines; ++line)
    {
        float a[kNumLines] = {}, b[kNumLines] = {};
        a[line] = b[line] = 1.0f;
        confine::applyFeedbackMatrix (a, 1.0f, 0.0f);
        confine::applyFeedbackMatrix (b, half, half);
        for (int i = 0; i < kNumLines; ++i)
        {
            CHECK (a[i] == (i == line ? 1.0f : 0.0f));
            CHECK (std::abs (b[i]) == Catch::Approx (0.25f).margin (1e-6));
        }
    }
}

TEST_CASE ("left and right inputs give different responses, not merely mirrored")
{
    for (double density : { 0.0, 80.0, 100.0 })
    {
        CAPTURE (density);
        const Settings s { { "mix", 100 }, { "density", density }, { "size", 100 } };
        const auto fromL = render (s, impulse (48000, 1.0f, 0.0f));
        const auto fromR = render (s, impulse (48000, 0.0f, 1.0f));
        CHECK_FALSE ((identical (fromL.l, fromR.l) && identical (fromL.r, fromR.r)));
        CHECK_FALSE ((identical (fromL.l, fromR.r) && identical (fromL.r, fromR.l)));
    }
}

TEST_CASE ("a mono input feeds both network inputs")
{
    auto in = noise (20000, 3);
    auto dual = in;
    dual.r = dual.l;
    const auto mono = render (kWet, in, 48000.0, 512, 1);
    const auto stereo = render (kWet, dual);
    CHECK (identical (mono.l, stereo.l));
    CHECK (identical (mono.r, stereo.r));
}

TEST_CASE ("output does not depend on the block size")
{
    const auto in = noise (30000, 5);
    const Settings s { { "mix", 60 }, { "size", 57 } };
    const auto ref = render (s, in, 48000.0, 512);
    for (int block : { 1, 7, 4096 })
    {
        const auto other = render (s, in, 48000.0, block);
        CHECK (identical (ref.l, other.l));
        CHECK (identical (ref.r, other.r));
    }
}

TEST_CASE ("Mix 0 and Bypass give the input bit for bit; Mix is a linear crossfade")
{
    auto in = noise (4096, 7);
    in.l[0] = -0.0f;
    in.l[1] = std::numeric_limits<float>::denorm_min();
    in.l[2] = std::numeric_limits<float>::max();
    for (const Settings& s : { Settings { { "mix", 0 } }, Settings { { "mix", 100 }, { "bypass", 1 } } })
    {
        const auto out = render (s, in);
        CHECK (identical (out.l, in.l));
        CHECK (identical (out.r, in.r));
    }
    // Before the first echo only the dry signal is there.
    const auto out = render ({ { "mix", 35 }, { "spread", 0 }, { "size", 100 } }, impulse (4000));
    CHECK (out.l[0] == Catch::Approx (0.65f));
}

TEST_CASE ("moving Mix and Bypass together never lets the effect through")
{
    const auto in = noise (8192, 13);
    Engine e;
    apply (e, { { "mix", 0 }, { "size", 10 } });
    e.prepare (48000.0, 512);
    Stereo out (in.size());
    run (e, in, out, 0, 4096);
    apply (e, { { "mix", 100 }, { "bypass", 1 } });
    run (e, in, out, 4096, 4096);
    CHECK (identical (out.l, in.l));
    CHECK (identical (out.r, in.r));
}

TEST_CASE ("extreme settings stay finite and the tail dies out", "[slow]")
{
    for (double size : { 10.0, 2000.0 })
        for (double spread : { 0.0, 100.0 })
            for (double density : { 0.0, 100.0 })
            {
                CAPTURE (size, spread, density);
                // One second of noise, then windows of one period (at least 1 s), so that each holds an echo.
                const auto window = static_cast<std::size_t> (48.0 * std::max (1000.0, size));
                auto in = noise (48000 + window * 5, 9);
                for (std::size_t i = 48000; i < in.size(); ++i) in.l[i] = in.r[i] = 0.0f;
                const auto out = render ({ { "mix", 100 }, { "size", size }, { "spread", spread },
                                           { "density", density }, { "decay", 0.5 } }, in);
                double early = 0.0, late = 0.0;
                for (std::size_t i = 0; i < out.size(); ++i)
                {
                    REQUIRE (std::isfinite (out.l[i]));
                    REQUIRE (std::isfinite (out.r[i]));
                    const double e = static_cast<double> (out.l[i]) * out.l[i] + static_cast<double> (out.r[i]) * out.r[i];
                    if (i >= 48000 && i < 48000 + window) early += e;
                    if (i >= out.size() - window) late += e;
                }
                if (size < 100.0)
                    CHECK (late < early * 1e-6);
                else
                    CHECK (late < early);
            }
}

TEST_CASE ("invalid input samples do not poison the network")
{
    Stereo in (48000);
    in.l[0] = std::numeric_limits<float>::quiet_NaN();
    in.r[1] = std::numeric_limits<float>::infinity();
    in.l[2] = std::numeric_limits<float>::max();
    in.r[2] = -std::numeric_limits<float>::max();
    const auto out = render ({ { "mix", 100 }, { "size", 50 } }, in);
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        REQUIRE (std::isfinite (out.l[i]));
        REQUIRE (std::isfinite (out.r[i]));
    }
}

TEST_CASE ("changing Size, Spread, Density, Decay, Mix or Bypass mid-signal does not click")
{
    constexpr std::size_t kSettle = 48000 * 2, kAfter = 48000;
    Stereo in (kSettle + kAfter);
    for (std::size_t i = 0; i < in.size(); ++i)
        in.l[i] = in.r[i] = 0.25f * static_cast<float> (std::sin (2.0 * kPi * 220.0 * static_cast<double> (i) / 48000.0));

    const std::pair<const char*, double> changes[] = {
        { "size", 90 }, { "size", 700 }, { "spread", 0 }, { "density", 0 }, { "decay", 0.3 }, { "mix", 0 }, { "mix", 100 }, { "bypass", 1 },
    };
    for (const auto& [id, value] : changes)
    {
        CAPTURE (id, value);
        const Settings base { { "mix", 50 }, { "size", 120 }, { "decay", 0.6 } };
        Engine e;
        apply (e, base);
        e.prepare (48000.0, 512);
        Stereo out (in.size());
        run (e, in, out, 0, kSettle);
        REQUIRE (e.setParameter (id, value));
        run (e, in, out, kSettle, kAfter);

        // Reference steps: before the change, and once the new setting has settled.
        const float steady = std::max (maxStep (out.l, kSettle - 24000, kSettle), maxStep (out.l, in.size() - 12000, in.size()));
        CHECK (maxStep (out.l, kSettle - 1, in.size() - 12000) <= 1.5f * steady + 0.002f);
    }
}

TEST_CASE ("a parameter change that is not finite is ignored")
{
    Engine e;
    REQUIRE (e.setParameter ("size", 100));
    e.setParameter ("size", std::numeric_limits<double>::quiet_NaN());
    CHECK (e.getParameter ("size") == 100.0);
}

// The response curve runs a second engine at a few hundred or thousand samples per second (CONF-32).
TEST_CASE ("the engine stays finite and dies out far below audio rates", "[network]")
{
    for (const double rate : { 900.0, 1500.0, 4000.0, 5000.0, 7000.0, 8000.0 })
    {
        CAPTURE (rate);
        confine::Engine e;
        e.setParameter ("mix", 100.0);
        e.setParameter ("decay", 1.0);
        e.setParameter ("high_decay", 50.0);
        e.setParameter ("mod_depth", 0.0);
        e.prepare (rate, 64);
        std::vector<float> in (static_cast<std::size_t> (4.0 * rate), 0.0f), l (in.size()), r (in.size());
        in[0] = 1.0f;
        for (std::size_t pos = 0; pos < in.size(); pos += 64)
        {
            const float* ip[2] = { in.data() + pos, in.data() + pos };
            float* op[2] = { l.data() + pos, r.data() + pos };
            e.process (ip, 2, op, 2, static_cast<int> (std::min<std::size_t> (64, in.size() - pos)));
        }
        float early = 0.0f, late = 0.0f;
        bool finite = true;
        for (std::size_t i = 0; i < in.size(); ++i)
        {
            finite = finite && std::isfinite (l[i]) && std::isfinite (r[i]);
            (i < in.size() / 2 ? early : late) = std::max (i < in.size() / 2 ? early : late, std::abs (l[i]));
        }
        CHECK (finite);
        CHECK (early > 0.0f);
        CHECK (late < 0.01f * early);
    }
}
