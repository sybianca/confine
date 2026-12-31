// SPDX-License-Identifier: AGPL-3.0-only
// CONF-15: Low cut, High cut and Width shape the effect only; Mix balances it; Output is the last gain.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstring>
#include <functional>
#include <random>
#include <utility>
#include <vector>

#include "Cut.h"
#include "Engine.h"

using Catch::Approx;
using confine::Cut;
using confine::Engine;

namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr std::size_t kBlock = 64;
using Settings = std::vector<std::pair<const char*, double>>;

struct Stereo
{
    std::vector<float> l, r;
    explicit Stereo (std::size_t n) : l (n, 0.0f), r (n, 0.0f) {}
    std::size_t size() const { return l.size(); }
};

Stereo noise (std::size_t n, unsigned seed = 1)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> d (-0.5f, 0.5f);
    Stereo x (n);
    for (std::size_t i = 0; i < n; ++i)
    {
        x.l[i] = d (rng);
        x.r[i] = d (rng);
    }
    return x;
}

// Two different tones, so that the effect has both a mid and a side signal.
Stereo tones (std::size_t n, double rate)
{
    Stereo x (n);
    for (std::size_t i = 0; i < n; ++i)
    {
        x.l[i] = 0.25f * static_cast<float> (std::sin (2.0 * kPi * 220.0 * static_cast<double> (i) / rate));
        x.r[i] = 0.25f * static_cast<float> (std::sin (2.0 * kPi * 331.0 * static_cast<double> (i) / rate));
    }
    return x;
}

// `automate` runs before each block with the position of that block.
Stereo render (const Settings& s, const Stereo& in, double rate = 48000.0,
               const std::function<void (Engine&, std::size_t)>& automate = {})
{
    Engine e;
    for (const auto& [id, v] : s)
        REQUIRE (e.setParameter (id, v));
    e.prepare (rate, static_cast<int> (kBlock));
    Stereo out (in.size());
    for (std::size_t pos = 0; pos < in.size(); pos += kBlock)
    {
        if (automate)
            automate (e, pos);
        const float* i[2] = { in.l.data() + pos, in.r.data() + pos };
        float* o[2] = { out.l.data() + pos, out.r.data() + pos };
        e.process (i, 2, o, 2, static_cast<int> (std::min (kBlock, in.size() - pos)));
    }
    return out;
}

bool identical (const std::vector<float>& a, const std::vector<float>& b, std::size_t from = 0)
{
    return a.size() == b.size() && std::memcmp (a.data() + from, b.data() + from, (a.size() - from) * sizeof (float)) == 0;
}

bool identical (const Stereo& a, const Stereo& b, std::size_t from = 0)
{
    return identical (a.l, b.l, from) && identical (a.r, b.r, from);
}

double energy (const std::vector<float>& x)
{
    double sum = 0.0;
    for (const float v : x)
        sum += static_cast<double> (v) * static_cast<double> (v);
    return sum;
}

double magnitudeAt (const std::vector<float>& x, double hz, double rate)
{
    const std::complex<double> step = std::polar (1.0, -2.0 * kPi * hz / rate);
    std::complex<double> phase = 1.0, sum = 0.0;
    for (const float v : x)
    {
        sum += static_cast<double> (v) * phase;
        phase *= step;
    }
    return std::abs (sum);
}

float maxStep (const std::vector<float>& x, std::size_t from)
{
    float m = 0.0f;
    for (std::size_t i = from + 1; i < x.size(); ++i)
        m = std::max (m, std::abs (x[i] - x[i - 1]));
    return m;
}

const Settings kWet { { "mix", 100 }, { "pre_delay", 0 }, { "size", 40 }, { "decay", 0.2 } };

Settings with (Settings base, const Settings& extra)
{
    base.insert (base.end(), extra.begin(), extra.end());
    return base;
}
} // namespace

// --- Mix -----------------------------------------------------------------------------------------

TEST_CASE ("Mix 0 returns the input bit for bit, whatever the tone and width settings")
{
    const auto in = noise (24000);
    CHECK (identical (render ({ { "mix", 0 }, { "low_cut", 1000 }, { "high_cut", 1000 }, { "width", 200 } }, in), in));
}

TEST_CASE ("Mix 100 carries no dry signal")
{
    const auto in = noise (48000);
    const auto out = render ({ { "mix", 100 }, { "pre_delay", 500 } }, in);
    for (std::size_t i = 0; i < 24000; ++i)
    {
        REQUIRE (out.l[i] == 0.0f);
        REQUIRE (out.r[i] == 0.0f);
    }
    CHECK (energy (out.l) > 0.0);
}

// --- Low cut and High cut ------------------------------------------------------------------------

TEST_CASE ("the dry signal is never filtered")
{
    const auto in = noise (24000);
    const Settings cuts { { "low_cut", 500 }, { "high_cut", 2000 } };
    const auto wet = render (with (kWet, cuts), in);
    const auto half = render (with (with (kWet, cuts), { { "mix", 50 } }), in);
    float worst = 0.0f;
    for (std::size_t i = 0; i < in.size(); ++i)
    {
        worst = std::max (worst, std::abs (half.l[i] - (0.5f * in.l[i] + 0.5f * wet.l[i])));
        worst = std::max (worst, std::abs (half.r[i] - (0.5f * in.r[i] + 0.5f * wet.r[i])));
    }
    CHECK (worst < 1.0e-6f);
    CHECK_FALSE (identical (wet, render (kWet, in))); // the cuts do something
}

TEST_CASE ("cuts are 3 dB down at their frequency, 12 dB per octave beyond, flat three octaves away", "[slow]")
{
    struct Case { const char* id; double corner, octaveBeyond, passband; };
    const Case cases[] = {
        { "low_cut", 100, 50, 800 },      { "low_cut", 200, 100, 1600 },   { "low_cut", 1000, 500, 8000 },
        { "high_cut", 1000, 2000, 125 },  { "high_cut", 2000, 4000, 250 },
    };
    for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        Stereo in (static_cast<std::size_t> (2.0 * rate));
        in.l[0] = in.r[0] = 1.0f;
        const auto reference = render (kWet, in, rate);
        for (const auto& c : cases)
        {
            CAPTURE (rate, c.id, c.corner);
            const auto cut = render (with (kWet, { { c.id, c.corner } }), in, rate);
            const auto gainDb = [&] (double hz)
            {
                return 20.0 * std::log10 (magnitudeAt (cut.l, hz, rate) / magnitudeAt (reference.l, hz, rate));
            };
            CHECK (gainDb (c.corner) == Approx (-3.0).margin (0.5));
            CHECK (gainDb (c.octaveBeyond) == Approx (-12.3).margin (1.0));
            CHECK (std::abs (gainDb (c.passband)) < 0.1);
        }
    }
}

TEST_CASE ("an Off cut leaves the effect bit for bit, also after it has been on")
{
    const auto in = noise (48000);
    const auto reference = render (kWet, in);
    CHECK (identical (render (with (kWet, { { "low_cut", 20.9 }, { "high_cut", 19600 } }), in), reference));

    const auto toggled = render (with (kWet, { { "low_cut", 500 }, { "high_cut", 3000 } }), in, 48000.0,
                                 [] (Engine& e, std::size_t pos)
                                 {
                                     if (pos == 12800)
                                     {
                                         e.setParameter ("low_cut", 20.0);
                                         e.setParameter ("high_cut", 20000.0);
                                     }
                                 });
    CHECK_FALSE (identical (toggled, reference));
    CHECK (identical (toggled, reference, 24000));
}

TEST_CASE ("an Off cut is taken out of the computation")
{
    Cut cut;
    cut.prepare (Cut::Type::lowCut, 48000.0, 20.0, true);
    CHECK_FALSE (cut.active());

    const auto run = [&cut] (int samples)
    {
        for (int i = 0; i < samples; ++i)
        {
            float l = 0.5f, r = -0.5f;
            cut.process (l, r);
        }
    };
    cut.setTarget (500.0, false);
    run (1);
    CHECK (cut.active());
    run (4800);
    cut.setTarget (20.0, true);
    run (1);
    CHECK (cut.active()); // still fading out
    run (4800);
    CHECK_FALSE (cut.active());
}

// --- Width ---------------------------------------------------------------------------------------

TEST_CASE ("Width 0 gives two identical effect channels")
{
    const auto out = render (with (kWet, { { "width", 0 }, { "low_cut", 200 }, { "high_cut", 5000 } }), noise (24000));
    CHECK (identical (out.l, out.r));
    CHECK (energy (out.l) > 0.0);
}

TEST_CASE ("Width scales the difference between channels and keeps their sum")
{
    const auto in = noise (24000);
    const auto normal = render (kWet, in);
    for (const double width : { 50.0, 200.0 })
    {
        CAPTURE (width);
        const auto out = render (with (kWet, { { "width", width } }), in);
        const float k = static_cast<float> (width / 100.0);
        float worstSum = 0.0f, worstSide = 0.0f;
        for (std::size_t i = 0; i < in.size(); ++i)
        {
            worstSum = std::max (worstSum, std::abs ((out.l[i] + out.r[i]) - (normal.l[i] + normal.r[i])));
            worstSide = std::max (worstSide, std::abs ((out.l[i] - out.r[i]) - k * (normal.l[i] - normal.r[i])));
        }
        CHECK (worstSum < 1.0e-6f);
        CHECK (worstSide < 1.0e-6f);
    }
    CHECK_FALSE (identical (normal.l, normal.r));
}

// --- Output and Bypass ---------------------------------------------------------------------------

TEST_CASE ("Output sets the final level, dry signal included, from -24 to +12 dB")
{
    const auto in = noise (24000);
    for (const double mix : { 0.0, 35.0, 100.0 })
    {
        const auto unity = render ({ { "mix", mix } }, in);
        for (const double db : { -24.0, -6.0, 6.0, 12.0 })
        {
            CAPTURE (mix, db);
            const auto out = render ({ { "mix", mix }, { "output", db } }, in);
            CHECK (10.0 * std::log10 (energy (out.l) / energy (unity.l)) == Approx (db).margin (0.01));
            CHECK (10.0 * std::log10 (energy (out.r) / energy (unity.r)) == Approx (db).margin (0.01));
        }
    }
}

TEST_CASE ("regression a host's 0 dB, off by a float round trip, is exactly unity")
{
    const auto in = noise (24000);
    // -24 + 36 * float (2 / 3): what the plug-in hands over for the default Output.
    CHECK (identical (render ({ { "mix", 0 }, { "output", 7.152557373046875e-07 } }, in), in));
    CHECK (identical (render ({ { "mix", 0 }, { "output", -7.152557373046875e-07 } }, in), in));
}

TEST_CASE ("Bypass is bit exact even with Output at +12 dB, from the start or switched on while playing")
{
    const auto in = noise (48000);
    const Settings loud { { "mix", 50 }, { "output", 12 }, { "width", 200 }, { "low_cut", 500 } };
    CHECK (identical (render (with (loud, { { "bypass", 1 } }), in), in));

    const auto switched = render (loud, in, 48000.0, [] (Engine& e, std::size_t pos)
                                  {
                                      if (pos == 12800)
                                          e.setParameter ("bypass", 1.0);
                                  });
    CHECK (identical (switched, in, 12800 + 960)); // 20 ms ramp
    CHECK_FALSE (identical (switched, in));
}

// --- No clicks -----------------------------------------------------------------------------------

namespace
{
constexpr double kRate = 48000.0;
constexpr std::size_t kSettle = 96000, kSweep = 48000, kAfter = 48000;

const Settings kClickBase { { "mix", 50 }, { "size", 120 }, { "decay", 0.6 } };

// The largest step while `id` moves must stay near the largest step of the two ends held still.
void checkNoClick (const char* id, double from, double to, const std::function<double (double)>& valueAt)
{
    const auto in = tones (kSettle + 2 * kSweep + kAfter, kRate);
    const auto lowEnd = render (with (kClickBase, { { id, from } }), in, kRate);
    const auto highEnd = render (with (kClickBase, { { id, to } }), in, kRate);
    const auto swept = render (with (kClickBase, { { id, from } }), in, kRate, [&] (Engine& e, std::size_t pos)
                               {
                                   if (pos >= kSettle && pos < kSettle + 2 * kSweep + kBlock)
                                       e.setParameter (id, valueAt (std::min (2.0, static_cast<double> (pos - kSettle) / static_cast<double> (kSweep))));
                               });
    const float steady = std::max ({ maxStep (lowEnd.l, kSettle), maxStep (lowEnd.r, kSettle),
                                     maxStep (highEnd.l, kSettle), maxStep (highEnd.r, kSettle) });
    CHECK (std::max (maxStep (swept.l, kSettle), maxStep (swept.r, kSettle)) <= 1.5f * steady + 0.002f);
    CHECK_FALSE (identical (swept, lowEnd)); // the setting did move
}

// There and back in one second each way.
std::function<double (double)> sweep (double from, double to)
{
    return [=] (double t) { return from + (to - from) * (t < 1.0 ? t : 2.0 - t); };
}

std::function<double (double)> logSweep (double from, double to)
{
    return [=] (double t) { return from * std::pow (to / from, t < 1.0 ? t : 2.0 - t); };
}

// Hard jumps between the two values, eight times a second.
std::function<double (double)> jumps (double from, double to)
{
    return [=] (double t) { return static_cast<int> (t * 8.0) % 2 == 1 ? to : from; };
}
} // namespace

TEST_CASE ("sweeping Mix, Width, Low cut, High cut or Output in one second does not click")
{
    SECTION ("mix") { checkNoClick ("mix", 0, 100, sweep (0, 100)); }
    SECTION ("width") { checkNoClick ("width", 0, 200, sweep (0, 200)); }
    SECTION ("output") { checkNoClick ("output", -24, 12, sweep (-24, 12)); }
    SECTION ("low cut") { checkNoClick ("low_cut", 20, 1000, logSweep (20, 1000)); }
    SECTION ("high cut") { checkNoClick ("high_cut", 20000, 1000, logSweep (20000, 1000)); }
}

TEST_CASE ("hard jumps of Mix, Width, Low cut, High cut or Output do not click")
{
    SECTION ("mix") { checkNoClick ("mix", 0, 100, jumps (0, 100)); }
    SECTION ("width") { checkNoClick ("width", 0, 200, jumps (0, 200)); }
    SECTION ("output") { checkNoClick ("output", -24, 12, jumps (-24, 12)); }
    SECTION ("low cut Off and on") { checkNoClick ("low_cut", 20, 1000, jumps (20, 1000)); }
    SECTION ("high cut Off and on") { checkNoClick ("high_cut", 20000, 1000, jumps (20000, 1000)); }
}
