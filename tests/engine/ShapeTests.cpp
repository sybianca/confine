// SPDX-License-Identifier: AGPL-3.0-only
// CONF-20: Shape swells the effect before it dies out (SPEC.md rule 5, ADR 0011).
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <random>
#include <vector>

#include "Analysis.h"
#include "Engine.h"

using Catch::Approx;
using confine::Engine;

namespace
{
constexpr std::size_t kBlock = 64;
constexpr double kMaxSwellSeconds = 4.0;

struct Stereo
{
    std::vector<float> l, r;
};

std::size_t samples (double seconds, double rate) { return static_cast<std::size_t> (std::lround (seconds * rate)); }

double swellSeconds (double decay) { return std::min (decay, kMaxSwellSeconds); }

Engine wetOnly (double shape, double decay, double rate)
{
    Engine e;
    e.setParameter ("mix", 100.0);
    e.setParameter ("pre_delay", 0.0);
    e.setParameter ("decay", decay);
    e.setParameter ("shape", shape);
    e.prepare (rate, static_cast<int> (kBlock));
    return e;
}

Stereo run (Engine& e, const std::vector<float>& in, const std::function<void (std::size_t)>& onBlock = {})
{
    Stereo out { std::vector<float> (in.size()), std::vector<float> (in.size()) };
    for (std::size_t pos = 0; pos < in.size(); pos += kBlock)
    {
        if (onBlock)
            onBlock (pos);
        const float* ip[2] = { in.data() + pos, in.data() + pos };
        float* op[2] = { out.l.data() + pos, out.r.data() + pos };
        e.process (ip, 2, op, 2, static_cast<int> (std::min (kBlock, in.size() - pos)));
    }
    return out;
}

std::vector<float> impulse (double seconds, double rate)
{
    std::vector<float> in (samples (seconds, rate), 0.0f);
    in[0] = 1.0f;
    return in;
}

double energy (const Stereo& x, std::size_t from, std::size_t to)
{
    double sum = 0.0;
    for (std::size_t i = from; i < std::min (to, x.l.size()); ++i)
        sum += static_cast<double> (x.l[i]) * x.l[i] + static_cast<double> (x.r[i]) * x.r[i];
    return sum;
}

double db (double power) { return 10.0 * std::log10 (power + 1.0e-30); }

// Start, in seconds, of the loudest window.
double loudestAt (const Stereo& x, double rate, double window)
{
    const std::size_t w = samples (window, rate);
    double best = 0.0;
    std::size_t at = 0;
    for (std::size_t i = 0; i + w <= x.l.size(); i += w)
        if (const double e = energy (x, i, i + w); e > best)
        {
            best = e;
            at = i;
        }
    return static_cast<double> (at) / rate;
}
} // namespace

TEST_CASE ("at Shape -100 the level rises over min(Decay, 4 s), then drops 40 dB within 600 ms", "[shape]")
{
    for (const double rate : { 44100.0, 48000.0, 192000.0 })
        for (const double decay : { 0.5, 2.0, 8.0, 30.0 })
        {
            if (rate != 48000.0 && decay != 2.0)
                continue; // the other rates only check that the swell is timed in seconds
            CAPTURE (rate, decay);
            const double length = swellSeconds (decay);
            Engine e = wetOnly (-100.0, decay, rate);
            const Stereo out = run (e, impulse (length + 1.0, rate));

            double previous = 0.0;
            for (int slice = 0; slice < 8; ++slice)
            {
                const double now = energy (out, samples (length * slice / 8.0, rate), samples (length * (slice + 1) / 8.0, rate));
                CAPTURE (slice);
                CHECK (now > previous);
                previous = now;
            }

            const std::size_t w = samples (0.05, rate);
            double peak = 0.0;
            for (std::size_t i = 0; i + w <= out.l.size(); i += w)
                peak = std::max (peak, energy (out, i, i + w));
            const std::size_t late = samples (length + 0.55, rate);
            CHECK (db (energy (out, late, late + w)) < db (peak) - 40.0);
        }
}

TEST_CASE ("at Shape +60 the peak comes after the swell, then the tail follows Decay", "[shape]")
{
    constexpr double kRate = 48000.0;
    for (const double decay : { 2.0, 8.0 })
    {
        CAPTURE (decay);
        const double length = swellSeconds (decay);
        Engine e = wetOnly (60.0, decay, kRate);
        e.setParameter ("low_decay", 100.0);
        e.setParameter ("high_decay", 100.0);
        e.prepare (kRate, static_cast<int> (kBlock));
        const Stereo out = run (e, impulse (length + 1.3 * decay, kRate));

        const double top = loudestAt (out, kRate, 0.1);
        CHECK (top >= 0.9 * length);
        CHECK (top <= length + 0.3);

        const auto from = static_cast<std::ptrdiff_t> (samples (length + 0.2, kRate));
        confine::render::Audio tail;
        tail.sampleRate = kRate;
        tail.channels = { { out.l.begin() + from, out.l.end() }, { out.r.begin() + from, out.r.end() } };
        const auto measured = confine::render::analyse (tail).decay60Seconds;
        REQUIRE (measured.has_value());
        CHECK (*measured == Approx (decay).epsilon (0.05));
    }
}

TEST_CASE ("within 2 of the centre, Shape leaves the sound untouched", "[shape]")
{
    constexpr double kRate = 48000.0;
    std::vector<float> in (samples (1.0, kRate));
    std::mt19937 rng (3);
    std::uniform_real_distribution<float> noise (-0.5f, 0.5f);
    for (auto& x : in)
        x = noise (rng);
    Engine centre = wetOnly (0.0, 2.0, kRate);
    const Stereo reference = run (centre, in);
    for (const double shape : { -1.9, 1.9 })
    {
        CAPTURE (shape);
        Engine e = wetOnly (shape, 2.0, kRate);
        const Stereo out = run (e, in);
        CHECK (std::memcmp (out.l.data(), reference.l.data(), in.size() * sizeof (float)) == 0);
        CHECK (std::memcmp (out.r.data(), reference.r.data(), in.size() * sizeof (float)) == 0);
    }
}

TEST_CASE ("sweeping Shape from -100 to +100 in 2 s keeps the level on steady noise", "[shape]")
{
    constexpr double kRate = 48000.0, kWarm = 7.0, kMeasure = 3.0;
    std::vector<float> in (samples (kWarm + kMeasure, kRate));
    std::mt19937 rng (5);
    std::uniform_real_distribution<float> noise (-0.25f, 0.25f);
    for (auto& x : in)
        x = noise (rng);

    double lowest = 1000.0, highest = -1000.0;
    for (const double shape : { -100.0, -50.0, 0.0, 50.0, 100.0 })
    {
        CAPTURE (shape);
        Engine e = wetOnly (shape, 8.0, kRate);
        const Stereo out = run (e, in);
        const double level = db (energy (out, samples (kWarm, kRate), in.size()) / (kMeasure * kRate));
        lowest = std::min (lowest, level);
        highest = std::max (highest, level);
    }
    CHECK (highest - lowest < 3.0);

    Engine e = wetOnly (-100.0, 8.0, kRate);
    const Stereo out = run (e, in, [&] (std::size_t pos)
    {
        const double t = static_cast<double> (pos) / kRate - kWarm;
        if (t >= 0.0)
            e.setParameter ("shape", std::min (100.0, -100.0 + 100.0 * t));
    });
    const std::size_t w = samples (0.1, kRate);
    double previous = 0.0;
    for (std::size_t i = samples (kWarm - 0.1, kRate); i + w <= in.size(); i += w)
    {
        const double level = db (energy (out, i, i + w) / static_cast<double> (w));
        CAPTURE (static_cast<double> (i) / kRate);
        CHECK (level > lowest - 1.5);
        CHECK (level < highest + 1.5);
        if (previous != 0.0)
            CHECK (std::abs (level - previous) < 3.0);
        previous = level;
    }
}

TEST_CASE ("the announced tail lasts until a long first pass has died out", "[shape]")
{
    constexpr double kRate = 48000.0, kDecay = 2.5, kSizeMs = 2000.0;
    constexpr double kRemainingDb = -60.0; // what Decay means
    constexpr double kWindow = 0.1;
    Engine e = wetOnly (0.0, kDecay, kRate);
    e.setParameter ("size", kSizeMs);
    e.setParameter ("spread", 100.0);
    e.prepare (kRate, static_cast<int> (kBlock));
    const Stereo out = run (e, impulse (12.0, kRate));
    const std::size_t w = samples (kWindow, kRate);
    const std::size_t loudest = samples (loudestAt (out, kRate, kWindow), kRate);
    const std::size_t end = samples (Engine::tailSeconds (kDecay, 0.0, 0.0, false, kSizeMs), kRate);
    REQUIRE (end + w < out.l.size());
    CHECK (db (energy (out, end, end + w) / energy (out, loudest, loudest + w)) <= kRemainingDb);
}

TEST_CASE ("the tail told to the host covers the swell", "[shape]")
{
    constexpr double kFirstPass = 0.12; // Size 0: diffusion and modulation alone
    CHECK (Engine::tailSeconds (8.0, 500.0, 0.0) == Approx (8.5 + kFirstPass));
    CHECK (Engine::tailSeconds (8.0, 500.0, 1.9) == Approx (8.5 + kFirstPass));
    CHECK (Engine::tailSeconds (8.0, 500.0, 60.0) == Approx (12.5 + kFirstPass));
    CHECK (Engine::tailSeconds (2.0, 0.0, 100.0) == Approx (4.0 + kFirstPass));
    CHECK (Engine::tailSeconds (8.0, 0.0, -60.0) == Approx (12.0 + kFirstPass)); // the network is still heard
    const double reverse = Engine::tailSeconds (8.0, 500.0, -100.0); // the swell alone, and the diffusion
    CHECK (reverse >= 4.5);
    CHECK (reverse <= 4.7);
}

// Below -50 the network is still fed partly by the direct input: none of it may reach the output
// around the network.
TEST_CASE ("at negative Shape only the swell joins the output, never the direct input", "[shape]")
{
    constexpr double kRate = 48000.0;
    for (const double shape : { -5.0, -20.0, -30.0, -45.0 })
    {
        CAPTURE (shape);
        Engine e = wetOnly (shape, 4.0, kRate);
        e.setParameter ("density", 0.0); // nothing to smear a leak with
        e.prepare (kRate, static_cast<int> (kBlock));
        const Stereo out = run (e, impulse (0.1, kRate));
        CHECK (out.l[0] == 0.0f);
        CHECK (out.r[0] == 0.0f);
    }
}

TEST_CASE ("the envelope of the swell steepens between Shape 50 and 100", "[shape]")
{
    constexpr double kRate = 48000.0, kDecay = 4.0;
    // Level of the first half of the swell, relative to the second.
    const auto early = [] (double shape)
    {
        Engine e = wetOnly (shape, kDecay, kRate);
        const Stereo out = run (e, impulse (kDecay, kRate));
        const std::size_t half = samples (kDecay / 2.0, kRate);
        return db (energy (out, 0, half)) - db (energy (out, half, 2 * half));
    };
    CHECK (early (100.0) < early (50.0) - 6.0);

    Engine e = wetOnly (-100.0, kDecay, kRate);
    const Stereo out = run (e, impulse (kDecay, kRate));
    const std::size_t eighth = samples (kDecay / 8.0, kRate);
    CHECK (db (energy (out, 0, eighth)) < db (energy (out, 7 * eighth, 8 * eighth)) - 36.0); // 48 dB envelope
}

TEST_CASE ("the swell heard directly stays near the level of the network at any Decay", "[shape]")
{
    constexpr double kRate = 48000.0, kMeasure = 3.0;
    for (const double decay : { 2.0, 30.0 })
    {
        CAPTURE (decay);
        const double warm = decay < 8.0 ? 6.0 : 30.0;
        std::vector<float> in (samples (warm + kMeasure, kRate));
        std::mt19937 rng (5);
        std::uniform_real_distribution<float> noise (-0.25f, 0.25f);
        for (auto& x : in)
            x = noise (rng);
        const auto level = [&] (double shape)
        {
            Engine e = wetOnly (shape, decay, kRate);
            const Stereo out = run (e, in);
            return db (energy (out, samples (warm, kRate), in.size()));
        };
        CHECK (std::abs (level (-100.0) - level (0.0)) < 3.0);
    }
}

TEST_CASE ("a Decay changed while playing moves the end of the swell", "[shape]")
{
    constexpr double kRate = 48000.0;
    Engine e = wetOnly (-100.0, 8.0, kRate);
    std::vector<float> in (samples (6.0, kRate), 0.0f);
    const std::size_t hit = samples (1.0, kRate);
    in[hit] = 1.0f;
    const Stereo out = run (e, in, [&] (std::size_t pos)
    {
        if (pos == samples (0.5, kRate) / kBlock * kBlock)
            e.setParameter ("decay", 2.0);
    });
    CHECK (energy (out, hit + samples (1.5, kRate), hit + samples (2.0, kRate)) > 0.0);
    CHECK (db (energy (out, hit + samples (2.2, kRate), out.l.size())) < db (energy (out, hit, hit + samples (2.0, kRate))) - 40.0);
}

TEST_CASE ("the right input reaches its own swell", "[shape]")
{
    constexpr double kRate = 48000.0;
    Engine e = wetOnly (-100.0, 1.0, kRate);
    const std::vector<float> silent (samples (1.0, kRate), 0.0f), click = impulse (1.0, kRate);
    Stereo out { std::vector<float> (click.size()), std::vector<float> (click.size()) };
    const float* ip[2] = { silent.data(), click.data() };
    float* op[2] = { out.l.data(), out.r.data() };
    e.process (ip, 2, op, 2, static_cast<int> (click.size()));
    float right = 0.0f;
    for (const float x : out.r)
        right = std::max (right, std::abs (x));
    CHECK (right > 0.0f);
}
