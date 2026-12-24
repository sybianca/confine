// SPDX-License-Identifier: AGPL-3.0-only
// CONF-46: a resonant filter that sweeps the effect, never the dry signal.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine.h"

using confine::Engine;

namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kRate = 48000.0;

using Settings = std::vector<std::pair<std::string_view, double>>;

std::vector<float> tone (double hz, double seconds)
{
    std::vector<float> x (static_cast<std::size_t> (kRate * seconds));
    for (std::size_t i = 0; i < x.size(); ++i)
        x[i] = 0.25f * static_cast<float> (std::sin (2.0 * kPi * hz * static_cast<double> (i) / kRate));
    return x;
}

std::vector<float> render (const std::vector<float>& in, const Settings& settings, std::size_t block = 512)
{
    Engine e;
    e.setParameter ("mix", 100.0);
    e.setParameter ("pre_delay", 0.0);
    e.setParameter ("size", 40.0);
    e.setParameter ("decay", 0.5);
    e.setParameter ("mod_depth", 0.0);
    for (const auto& [id, value] : settings)
        REQUIRE (e.setParameter (id, value));
    e.prepare (kRate, static_cast<int> (block));
    std::vector<float> l (in.size()), r (in.size());
    for (std::size_t pos = 0; pos < in.size(); pos += block)
    {
        const float* ip[2] = { in.data() + pos, in.data() + pos };
        float* op[2] = { l.data() + pos, r.data() + pos };
        e.process (ip, 2, op, 2, static_cast<int> (std::min (block, in.size() - pos)));
    }
    return l;
}

double levelDb (const std::vector<float>& x, double fromSeconds, double seconds)
{
    double sum = 0.0;
    const auto from = static_cast<std::size_t> (kRate * fromSeconds), n = static_cast<std::size_t> (kRate * seconds);
    for (std::size_t i = from; i < from + n; ++i)
        sum += static_cast<double> (x[i]) * x[i];
    return 10.0 * std::log10 (sum / static_cast<double> (n) + 1.0e-30);
}
} // namespace

TEST_CASE ("Sweep lifts what is at its frequency and lowers what is far", "[sweep]")
{
    const Settings slow { { "sweep", 100.0 }, { "sweep_rate", 0.01 } }; // about 700 Hz for the first second
    const auto at = [] (double hz, Settings s, double resonance)
    {
        const auto in = tone (hz, 1.0);
        const auto plain = render (in, {});
        s.push_back ({ "sweep_res", resonance });
        return levelDb (render (in, s), 0.3, 0.2) - levelDb (plain, 0.3, 0.2);
    };
    CHECK (at (720.0, slow, 0.0) == Catch::Approx (7.0).margin (2.0));
    CHECK (at (8000.0, slow, 70.0) < -10.0);
}

TEST_CASE ("the frequency of Sweep goes up and down at Sweep rate", "[sweep]")
{
    const auto in = tone (3447.0, 5.0); // the top of the travel
    const auto out = render (in, { { "sweep", 100.0 }, { "sweep_rate", 1.0 } });
    CHECK (levelDb (out, 4.225, 0.05) - levelDb (out, 4.725, 0.05) > 10.0);
}

TEST_CASE ("Sweep leaves the dry signal alone, and does nothing at 0", "[sweep]")
{
    const auto in = tone (700.0, 1.0);
    const auto dry = render (in, { { "mix", 0.0 }, { "sweep", 100.0 } });
    CHECK (std::memcmp (dry.data(), in.data(), in.size() * sizeof (float)) == 0);
    const auto a = render (in, {}), b = render (in, { { "sweep_rate", 10.0 }, { "sweep_res", 100.0 } });
    CHECK (std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) == 0);
}

TEST_CASE ("Sweep does not depend on the block size", "[sweep]")
{
    const auto in = tone (700.0, 1.0);
    const Settings s { { "sweep", 100.0 }, { "sweep_rate", 3.0 }, { "sweep_res", 90.0 } };
    const auto a = render (in, s, 512), b = render (in, s, 1), c = render (in, s, 4096);
    CHECK (std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) == 0);
    CHECK (std::memcmp (a.data(), c.data(), a.size() * sizeof (float)) == 0);
}
