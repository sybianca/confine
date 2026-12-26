// SPDX-License-Identifier: AGPL-3.0-only
// CONF-60: the effect steps back while the input, or the side-chain, plays. The dry signal never moves.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <string_view>
#include <tuple>
#include <tuple>
#include <utility>
#include <vector>

#include "Engine.h"

using confine::Engine;

namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kRate = 48000.0;
constexpr std::size_t kBlock = 64;

using Settings = std::vector<std::pair<std::string_view, double>>;
using Signal = std::function<float (double)>;               // seconds -> sample
using Change = std::function<void (Engine&, double)>;       // called before each block

struct Out
{
    std::vector<float> l, r;
};


Signal tone (double hz, float level, double from = 0.0, double to = 1.0e9)
{
    return [=] (double t) { return t >= from && t < to ? level * static_cast<float> (std::sin (2.0 * kPi * hz * t)) : 0.0f; };
}

// A frozen-free, endless tail fed by a short burst, then heard alone: its level only moves with the ducking.
Out render (const Settings& settings, double seconds, const Signal& in, const Signal* side = nullptr, const Change& change = {})
{
    Engine e;
    for (const auto& [id, value] : Settings { { "mix", 100.0 }, { "pre_delay", 0.0 }, { "size", 60.0 }, { "decay", 30.0 },
                                              { "mod_depth", 0.0 }, { "low_decay", 100.0 }, { "high_decay", 100.0 } })
        REQUIRE (e.setParameter (id, value));
    for (const auto& [id, value] : settings)
        REQUIRE (e.setParameter (id, value));
    e.prepare (kRate, static_cast<int> (kBlock));
    const auto total = static_cast<std::size_t> (kRate * seconds);
    Out out { std::vector<float> (total), std::vector<float> (total) };
    std::vector<float> x (kBlock), k (kBlock);
    for (std::size_t pos = 0; pos < total; pos += kBlock)
    {
        const auto n = std::min (kBlock, total - pos);
        for (std::size_t i = 0; i < n; ++i)
        {
            const double t = static_cast<double> (pos + i) / kRate;
            x[i] = in (t);
            k[i] = side != nullptr ? (*side) (t) : 0.0f;
        }
        if (change)
            change (e, static_cast<double> (pos) / kRate);
        const float* ip[2] = { x.data(), x.data() };
        const float* sp[1] = { k.data() };
        float* op[2] = { out.l.data() + pos, out.r.data() + pos };
        e.process (ip, 2, op, 2, static_cast<int> (n), side != nullptr ? sp : nullptr, side != nullptr ? 1 : 0);
    }
    return out;
}

// The gain ducking applies, sample by sample, against the same render without it.
double gainDb (const Out& ducked, const Out& plain, double at, double seconds = 0.02)
{
    double a = 0.0, b = 0.0;
    const auto from = static_cast<std::size_t> (kRate * at), n = static_cast<std::size_t> (kRate * seconds);
    for (std::size_t i = from; i < from + n; ++i)
    {
        a += static_cast<double> (ducked.l[i]) * ducked.l[i];
        b += static_cast<double> (plain.l[i]) * plain.l[i];
    }
    REQUIRE (b > 1.0e-12);
    return 10.0 * std::log10 (a / b + 1.0e-30);
}

const Signal kBurst = tone (500.0, 0.5f, 0.0, 0.2);
constexpr float kLoud = 0.5f; // -6 dBFS, well above the default threshold of -30 dBFS
} // namespace

TEST_CASE ("at Duck 0 the render is bit-identical whatever the other ducking settings", "[duck]")
{
    const Signal key = tone (100.0, 1.0f);
    const auto plain = render ({ { "mix", 40.0 } }, 1.0, kBurst);
    const auto other = render ({ { "mix", 40.0 }, { "duck_source", 1.0 }, { "duck_threshold", -60.0 }, { "duck_release", 1000.0 } },
                               1.0, kBurst, &key);
    CHECK (plain.l == other.l);
    CHECK (plain.r == other.r);
}

TEST_CASE ("the side-chain lowers the effect by Duck x 24 dB, 6 dB above the threshold", "[duck]")
{
    const Signal key = tone (100.0, kLoud, 1.0, 2.0);
    const auto plain = render ({}, 2.0, kBurst);
    for (const double duck : { 100.0, 50.0 })
    {
        CAPTURE (duck);
        const auto out = render ({ { "duck", duck }, { "duck_source", 1.0 } }, 2.0, kBurst, &key);
        CHECK (gainDb (out, plain, 0.9) == 0.0);
        CHECK (gainDb (out, plain, 1.5, 0.2) == Catch::Approx (-24.0 * duck / 100.0).margin (0.5));
    }
}

TEST_CASE ("below the threshold the effect does not move", "[duck]")
{
    const Signal key = tone (100.0, 0.03f); // -30.5 dBFS
    const auto plain = render ({}, 1.0, kBurst);
    const auto out = render ({ { "duck", 100.0 }, { "duck_source", 1.0 } }, 1.0, kBurst, &key);
    CHECK (out.l == plain.l);
}

TEST_CASE ("the reduction is full within 15 ms and gone after Release", "[duck]")
{
    const Signal key = tone (1000.0, kLoud, 1.0, 1.5);
    const auto plain = render ({}, 4.5, kBurst);
    for (const double release : { 10.0, 150.0, 1000.0 })
    {
        CAPTURE (release);
        const auto out = render ({ { "duck", 100.0 }, { "duck_source", 1.0 }, { "duck_release", release } }, 4.5, kBurst, &key);
        CHECK (gainDb (out, plain, 1.015, 0.005) == Catch::Approx (-24.0).margin (0.5));
        const double seconds = release / 1000.0;
        if (release > 10.0) // shorter than the hold of the detector
            CHECK (gainDb (out, plain, 1.5 + 0.5 * seconds, 0.002) < -8.0);
        CHECK (gainDb (out, plain, 1.5 + 1.1 * seconds + 0.02, 0.01) == Catch::Approx (0.0).margin (0.01));
    }
}

// The shortest Release must not turn the period of a low note into a tremolo.
TEST_CASE ("a 50 Hz side-chain ducks steadily at the shortest Release", "[duck]")
{
    const Signal key = tone (50.0, kLoud, 0.5, 2.0);
    const auto plain = render ({}, 2.0, kBurst);
    const auto out = render ({ { "duck", 100.0 }, { "duck_source", 1.0 }, { "duck_release", 10.0 } }, 2.0, kBurst, &key);
    for (double at = 1.0; at < 1.5; at += 0.0025)
        CHECK (gainDb (out, plain, at, 0.0025) == Catch::Approx (-24.0).margin (0.5));
}

TEST_CASE ("with Input the track ducks its own effect, and the dry signal is untouched", "[duck]")
{
    const Signal in = [] (double t) { return t < 0.2 || (t >= 1.0 && t < 1.5) ? tone (500.0, kLoud) (t) : 0.0f; };
    const auto plain = render ({}, 2.0, in);
    const auto out = render ({ { "duck", 100.0 } }, 2.0, in);
    CHECK (gainDb (out, plain, 1.2, 0.2) == Catch::Approx (-24.0).margin (0.5));

    const auto dryPlain = render ({ { "mix", 0.0 } }, 2.0, in);
    const auto dryDucked = render ({ { "mix", 0.0 }, { "duck", 100.0 } }, 2.0, in);
    CHECK (dryPlain.l == dryDucked.l);
}

TEST_CASE ("Duck dry lowers the dry signal by its own amount, at any Mix", "[duck]")
{
    const Signal key = tone (100.0, kLoud, 0.5, 2.0), in = tone (500.0, 0.25f);
    for (const double mix : { 0.0, 35.0, 100.0 })
    {
        CAPTURE (mix);
        const Settings base { { "mix", mix }, { "duck_source", 1.0 } };
        auto both = base;
        both.insert (both.end(), { { "duck", 100.0 }, { "duck_dry", 100.0 } });
        const auto plain = render (base, 2.0, in, &key), out = render (both, 2.0, in, &key);
        CHECK (gainDb (out, plain, 1.5, 0.2) == Catch::Approx (-24.0).margin (0.5));
    }
    // Alone, and half way: the effect does not move.
    const auto dry = render ({ { "mix", 0.0 } }, 2.0, in, &key);
    const auto half = render ({ { "mix", 0.0 }, { "duck_source", 1.0 }, { "duck_dry", 50.0 } }, 2.0, in, &key);
    CHECK (gainDb (half, dry, 1.5, 0.2) == Catch::Approx (-12.0).margin (0.5));
    const auto wet = render ({}, 2.0, in, &key);
    CHECK (render ({ { "duck_source", 1.0 }, { "duck_dry", 100.0 } }, 2.0, in, &key).l == wet.l); // Mix 100
}

TEST_CASE ("Bypass hands the sound back untouched whatever Duck dry says", "[duck]")
{
    const Signal key = tone (100.0, kLoud), in = tone (500.0, 0.25f);
    const auto dry = render ({ { "mix", 0.0 } }, 1.0, in, &key);
    const auto out = render ({ { "bypass", 1.0 }, { "duck_source", 1.0 }, { "duck", 100.0 }, { "duck_dry", 100.0 } }, 1.0, in, &key);
    CHECK (out.l == dry.l);
}

TEST_CASE ("Sidechain with nothing connected lowers nothing", "[duck]")
{
    const Signal in = tone (500.0, kLoud, 0.0, 0.5);
    const auto plain = render ({}, 1.0, in);
    const auto out = render ({ { "duck", 100.0 }, { "duck_source", 1.0 } }, 1.0, in);
    CHECK (out.l == plain.l);
}

TEST_CASE ("an invalid side-chain sample does not poison the output", "[duck]")
{
    const Signal key = [] (double t) { return t < 0.5 ? std::numeric_limits<float>::quiet_NaN() : 0.0f; };
    const auto out = render ({ { "duck", 100.0 }, { "duck_source", 1.0 } }, 1.0, kBurst, &key);
    CHECK (std::all_of (out.l.begin(), out.l.end(), [] (float v) { return std::isfinite (v); }));
}

TEST_CASE ("automating Duck source and Threshold while ducking does not click", "[duck][automation]")
{
    // Second difference of a low tone: a step in the gain stands out, the tone itself does not.
    const auto worst = [] (const std::vector<float>& x)
    {
        double w = 0.0;
        for (auto i = static_cast<std::size_t> (kRate); i < x.size(); ++i)
            w = std::max (w, std::abs (static_cast<double> (x[i]) - 2.0 * x[i - 1] + x[i - 2]));
        return w;
    };
    const Signal in = tone (220.25, 0.25f), key = tone (100.0, kLoud);
    const Settings on { { "duck", 100.0 }, { "duck_source", 1.0 }, { "decay", 0.6 } };
    const double steady = std::max (worst (render ({ { "decay", 0.6 } }, 3.0, in, &key).l), worst (render (on, 3.0, in, &key).l));
    for (const auto& [id, low, high] : { std::tuple { "duck_source", 0.0, 1.0 }, std::tuple { "duck_threshold", -60.0, 0.0 },
                                         std::tuple { "duck", 0.0, 100.0 }, std::tuple { "duck_dry", 0.0, 100.0 } })
    {
        CAPTURE (id);
        const Change jumps = [name = id, from = low, to = high] (Engine& e, double t)
        { e.setParameter (name, static_cast<int> (t * 8.0) % 2 == 0 ? from : to); };
        // Duck dry only shows where the dry signal does.
        auto heard = on;
        if (std::string_view (id) == "duck_dry")
            heard.push_back ({ "mix", 50.0 });
        CHECK (worst (render (heard, 3.0, in, &key, jumps).l) < 1.5 * steady + 1.0e-4);
    }
}
