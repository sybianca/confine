// SPDX-License-Identifier: AGPL-3.0-only
// CONF-21: Freeze holds the tail while the input is closed (SPEC.md rule 6, ADR 0012).
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <random>
#include <string_view>
#include <utility>
#include <vector>

#include "Analysis.h"
#include "Engine.h"

using Catch::Approx;
using confine::Engine;

namespace
{
constexpr std::size_t kBlock = 64;
constexpr double kGateSeconds = 0.05;

struct Stereo
{
    std::vector<float> l, r;
};

using Settings = std::vector<std::pair<std::string_view, double>>;

std::size_t samples (double seconds, double rate) { return static_cast<std::size_t> (std::lround (seconds * rate)); }

// Blocks start on multiples of kBlock: events are placed on one.
std::size_t onBlockBoundary (double seconds, double rate) { return samples (seconds, rate) / kBlock * kBlock; }

std::vector<float> noise (double total, double until, double rate, unsigned seed)
{
    std::vector<float> in (samples (total, rate), 0.0f);
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> value (-0.25f, 0.25f);
    for (std::size_t i = 0; i < std::min (in.size(), samples (until, rate)); ++i)
        in[i] = value (rng);
    return in;
}

struct Event
{
    double seconds;
    std::string_view id;
    double value;
};

Stereo render (const Settings& settings, double rate, const std::vector<float>& in, const std::vector<Event>& events)
{
    Engine e;
    e.setParameter ("mix", 100.0);
    for (const auto& [id, value] : settings)
        e.setParameter (id, value);
    e.prepare (rate, static_cast<int> (kBlock));
    Stereo out { std::vector<float> (in.size()), std::vector<float> (in.size()) };
    for (std::size_t pos = 0; pos < in.size(); pos += kBlock)
    {
        for (const auto& event : events)
            if (pos == onBlockBoundary (event.seconds, rate))
                e.setParameter (event.id, event.value);
        const float* ip[2] = { in.data() + pos, in.data() + pos };
        float* op[2] = { out.l.data() + pos, out.r.data() + pos };
        e.process (ip, 2, op, 2, static_cast<int> (std::min (kBlock, in.size() - pos)));
    }
    return out;
}

double energy (const Stereo& x, std::size_t from, std::size_t to)
{
    double sum = 0.0;
    for (std::size_t i = from; i < std::min (to, x.l.size()); ++i)
        sum += static_cast<double> (x.l[i]) * x.l[i] + static_cast<double> (x.r[i]) * x.r[i];
    return sum;
}

double db (double power) { return 10.0 * std::log10 (power + 1.0e-30); }

bool same (const Stereo& a, const Stereo& b, std::size_t from)
{
    for (std::size_t i = from; i < a.l.size(); ++i)
        if (a.l[i] != b.l[i] || a.r[i] != b.r[i])
            return false;
    return true;
}
} // namespace

TEST_CASE ("a frozen tail stays within 0.5 dB for 60 s", "[freeze][slow]")
{
    struct Case
    {
        const char* name;
        double rate, playing; // seconds of noise before Freeze
        double settling;      // seconds after Freeze before measuring
        Settings settings;
    };
    const Case cases[] = {
        { "default", 48000.0, 2.0, 1.0, {} },
        { "default 44.1 kHz", 44100.0, 2.0, 1.0, {} },
        { "default 192 kHz", 192000.0, 2.0, 1.0, {} },
        { "short lines", 48000.0, 2.0, 1.0, { { "size", 10.0 }, { "spread", 100.0 } } },
        { "long lines, no density", 48000.0, 2.0, 1.0, { { "size", 2000.0 }, { "spread", 1.0 }, { "density", 0.0 } } },
        { "reverse", 48000.0, 6.0, 4.5, { { "shape", -100.0 } } },
        { "bloom", 48000.0, 6.0, 1.0, { { "shape", 60.0 } } },
    };
    for (const auto& c : cases)
    {
        INFO (c.name);
        const auto in = noise (c.playing + c.settling + 60.0, c.playing, c.rate, 3);
        const Stereo out = render (c.settings, c.rate, in, { { c.playing, "freeze", 1.0 } });
        const std::size_t window = samples (1.0, c.rate);
        double lowest = 1000.0, highest = -1000.0;
        for (std::size_t i = samples (c.playing + c.settling, c.rate); i + window <= in.size(); i += window)
        {
            const double level = db (energy (out, i, i + window));
            lowest = std::min (lowest, level);
            highest = std::max (highest, level);
        }
        CHECK (lowest > -200.0); // something is held
        CHECK (highest - lowest < 0.5);
    }
}

TEST_CASE ("once frozen, the input no longer changes the effect", "[freeze]")
{
    constexpr double kRate = 48000.0, kAt = 2.0;
    for (const double shape : { 0.0, 60.0, -60.0 })
    {
        CAPTURE (shape);
        const auto quiet = noise (5.0, kAt, kRate, 3);
        auto playing = quiet;
        const auto after = noise (5.0, 5.0, kRate, 9);
        for (std::size_t i = onBlockBoundary (kAt, kRate) + samples (kGateSeconds, kRate) + 1; i < playing.size(); ++i)
            playing[i] = after[i];
        const Settings s { { "shape", shape }, { "pre_delay", 500.0 } };
        const std::vector<Event> freeze { { kAt, "freeze", 1.0 } };
        CHECK (same (render (s, kRate, quiet, freeze), render (s, kRate, playing, freeze), 0));
    }
}

TEST_CASE ("the dry signal still passes while frozen", "[freeze]")
{
    constexpr double kRate = 48000.0, kAt = 1.0;
    constexpr float kMix = 0.35f;
    const auto in = noise (3.0, 3.0, kRate, 3);
    const std::vector<Event> freeze { { kAt, "freeze", 1.0 } };
    const Stereo wet = render ({}, kRate, in, freeze);
    const Stereo mixed = render ({ { "mix", 35.0 } }, kRate, in, freeze);
    float worst = 0.0f;
    for (std::size_t i = 0; i < in.size(); ++i)
        worst = std::max (worst, std::abs (mixed.l[i] - (in[i] + kMix * (wet.l[i] - in[i]))));
    CHECK (worst < 1.0e-6f);
    CHECK (energy (wet, samples (2.0, kRate), in.size()) > 0.0);
}

TEST_CASE ("releasing Freeze lets the tail die out with Decay again", "[freeze]")
{
    constexpr double kRate = 48000.0;
    for (const double decay : { 2.0, 8.0 })
    {
        CAPTURE (decay);
        const Settings s { { "decay", decay }, { "low_decay", 100.0 }, { "high_decay", 100.0 } };
        const auto in = noise (3.0 + 1.3 * decay, 1.0, kRate, 3);
        const Stereo out = render (s, kRate, in, { { 1.0, "freeze", 1.0 }, { 3.0, "freeze", 0.0 } });
        const auto from = static_cast<std::ptrdiff_t> (samples (3.1, kRate));
        confine::render::Audio tail;
        tail.sampleRate = kRate;
        tail.channels = { { out.l.begin() + from, out.l.end() }, { out.r.begin() + from, out.r.end() } };
        const auto measured = confine::render::analyse (tail).decay60Seconds;
        REQUIRE (measured.has_value());
        CHECK (*measured == Approx (decay).epsilon (0.05));
    }
}

TEST_CASE ("Freeze clears the modulation within 50 ms", "[freeze]")
{
    constexpr double kRate = 48000.0;
    const auto in = noise (4.0, 2.0, kRate, 3);
    const std::vector<Event> freeze { { 2.0, "freeze", 1.0 } };
    const Stereo still = render ({ { "mod_depth", 0.0 } }, kRate, in, freeze);
    const Stereo moving = render ({ { "mod_depth", 50.0 } }, kRate, in, freeze);
    CHECK_FALSE (same (still, moving, 0));
    CHECK (same (still, moving, onBlockBoundary (2.0, kRate) + samples (kGateSeconds, kRate) + 1));
}

TEST_CASE ("a frozen swirled tail holds its level for a minute", "[freeze][swirl]")
{
    constexpr double kRate = 48000.0;
    const Settings s { { "swirl", 100.0 }, { "mod_depth", 50.0 }, { "mod_rate", 2.0 } };
    const auto in = noise (63.0, 2.0, kRate, 3);
    const Stereo out = render (s, kRate, in, { { 2.0, "freeze", 1.0 } });
    const std::size_t window = samples (2.0, kRate);
    const double early = db (energy (out, samples (3.0, kRate), samples (3.0, kRate) + window));
    const double late = db (energy (out, in.size() - window, in.size()));
    CHECK (std::abs (late - early) < 0.5);
}

TEST_CASE ("Size and Spread wait for the release of Freeze", "[freeze]")
{
    constexpr double kRate = 48000.0;
    const auto in = noise (6.0, 1.0, kRate, 3);
    const std::vector<Event> held { { 1.0, "freeze", 1.0 }, { 4.0, "freeze", 0.0 } };
    for (const auto& [id, value] : { std::pair<std::string_view, double> { "size", 100.0 }, { "spread", 100.0 } })
    {
        INFO (id);
        auto changed = held;
        changed.push_back ({ 2.0, id, value });
        const Stereo reference = render ({}, kRate, in, held), out = render ({}, kRate, in, changed);
        std::size_t first = 0;
        while (first < in.size() && out.l[first] == reference.l[first] && out.r[first] == reference.r[first])
            ++first;
        CHECK (first >= onBlockBoundary (4.0, kRate));
        CHECK (first < in.size()); // and then it applies
    }
}

TEST_CASE ("Size and Spread leave pending reverse taps unchanged during Freeze", "[freeze][shape]")
{
    constexpr double rate = 48000.0;
    const Settings settings { { "shape", -100.0 }, { "decay", 4.0 } };
    const auto in = noise (4.0, 1.0, rate, 3);
    const std::vector<Event> held { { 1.0, "freeze", 1.0 } };
    const auto reference = render (settings, rate, in, held);
    REQUIRE (energy (reference, samples (2.0, rate), in.size()) > 0.0);
    for (const Event event : { Event { 2.0, "size", 2000.0 }, Event { 2.0, "spread", 0.0 } })
    {
        CAPTURE (event.id);
        auto changed = held;
        changed.push_back (event);
        CHECK (same (reference, render (settings, rate, in, changed), 0));
    }
}

TEST_CASE ("a reverse Shape lets the frozen network be heard, then returns over Decay", "[freeze][shape]")
{
    constexpr double kRate = 48000.0;
    const Settings s { { "shape", -100.0 }, { "decay", 2.0 } };
    const auto in = noise (14.0, 3.0, kRate, 3);
    const Stereo out = render (s, kRate, in, { { 3.0, "freeze", 1.0 }, { 8.0, "freeze", 0.0 } });
    const std::size_t window = samples (0.5, kRate);
    CHECK (db (energy (out, samples (7.0, kRate), samples (7.0, kRate) + window)) > -30.0);
    CHECK (db (energy (out, samples (8.5, kRate), samples (8.5, kRate) + window)) > -30.0);
    CHECK (energy (out, samples (11.0, kRate), in.size()) < 1.0e-12);
}

TEST_CASE ("a frozen tail is announced as endless", "[freeze]")
{
    CHECK (Engine::tailSeconds (8.0, 0.0, 0.0, true) == std::numeric_limits<double>::infinity());
    CHECK (Engine::tailSeconds (8.0, 500.0, -100.0, true) == std::numeric_limits<double>::infinity());
}

// CONF-24 meets CONF-21: a synced Size follows the tempo, but frozen lines must not move.
TEST_CASE ("a tempo change does not move the frozen tail", "[freeze]")
{
    constexpr double kRate = 48000.0;
    const auto in = noise (4.0, 1.0, kRate, 11);
    const auto run = [&] (bool newTempo)
    {
        Engine e;
        e.setParameter ("mix", 100.0);
        e.setParameter ("size_sync", 9.0); // 1/4
        e.setTempo (120.0);
        e.prepare (kRate, static_cast<int> (kBlock));
        Stereo out { std::vector<float> (in.size()), std::vector<float> (in.size()) };
        for (std::size_t pos = 0; pos < in.size(); pos += kBlock)
        {
            if (pos == onBlockBoundary (1.5, kRate))
                e.setParameter ("freeze", 1.0);
            if (pos == onBlockBoundary (3.0, kRate))
                e.setParameter ("freeze", 0.0);
            if (newTempo && pos == onBlockBoundary (2.0, kRate))
                e.setTempo (90.0);
            const float* ip[2] = { in.data() + pos, in.data() + pos };
            float* op[2] = { out.l.data() + pos, out.r.data() + pos };
            e.process (ip, 2, op, 2, static_cast<int> (std::min (kBlock, in.size() - pos)));
        }
        return out;
    };
    const auto changed = run (true), steady = run (false);
    const auto release = onBlockBoundary (3.0, kRate);
    for (std::size_t i = 0; i < release; ++i)
        if (changed.l[i] != steady.l[i] || changed.r[i] != steady.r[i])
            FAIL ("tempo changed the frozen output at sample " << i);
    CHECK_FALSE (same (changed, steady, release));
}

TEST_CASE ("moving Shape after a release leaves the returning network alone", "[freeze][shape]")
{
    constexpr double kRate = 48000.0;
    const Settings s { { "shape", -100.0 }, { "decay", 8.0 } };
    const auto in = noise (12.0, 3.0, kRate, 3);
    const std::vector<Event> held { { 3.0, "freeze", 1.0 }, { 8.0, "freeze", 0.0 } };
    auto moved = held;
    moved.push_back ({ 8.5, "shape", -99.0 });
    const Stereo reference = render (s, kRate, in, held), out = render (s, kRate, in, moved);
    const std::size_t from = samples (9.0, kRate), to = samples (10.0, kRate);
    CHECK (std::abs (db (energy (out, from, to)) - db (energy (reference, from, to))) < 1.0);
}

// Equal lines and no density: a frozen loop repeats itself with the length it froze at.
TEST_CASE ("Freeze during a Size crossfade holds the new Size", "[freeze]")
{
    constexpr double kRate = 48000.0;
    const Settings s { { "spread", 0.0 }, { "density", 0.0 }, { "mod_depth", 0.0 }, { "size", 320.0 } };
    const auto in = noise (4.0, 3.0, kRate, 3);
    const Stereo out = render (s, kRate, in, { { 2.0, "size", 100.0 }, { 2.025, "freeze", 1.0 } });
    const std::size_t period = samples (0.1, kRate);
    float worst = 0.0f, loudest = 0.0f;
    for (std::size_t i = samples (2.5, kRate); i + period < in.size(); ++i)
    {
        worst = std::max (worst, std::abs (out.l[i + period] - out.l[i]));
        loudest = std::max (loudest, std::abs (out.l[i]));
    }
    CHECK (loudest > 0.01f);
    CHECK (worst < 1.0e-5f);
}
