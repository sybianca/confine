// SPDX-License-Identifier: AGPL-3.0-only
// CONF-42: in silence the effect sleeps, and wakes as if it never had.
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <random>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine.h"

using confine::Engine;

namespace
{
constexpr double kRate = 48000.0;
constexpr int kBlock = 256;
constexpr float kSameAs = 3.1622777e-5f; // -90 dBFS

using Settings = std::vector<std::pair<std::string_view, double>>;

// An engine with its input and output, fed block by block.
struct Rig
{
    Engine engine;
    std::vector<float> inL, inR, l, r;
    std::mt19937 rng { 5 };

    explicit Rig (const Settings& settings, bool sleeps = true)
    {
        engine.setParameter ("mix", 100.0);
        for (const auto& [id, value] : settings)
            REQUIRE (engine.setParameter (id, value));
        engine.setSleepEnabled (sleeps);
        engine.prepare (kRate, 4096);
    }

    // `seconds` of noise (or of silence at level 0); returns the peak of the output.
    float run (double seconds, float level, int block = kBlock)
    {
        std::uniform_real_distribution<float> noise (-level, level);
        float peak = 0.0f;
        for (int left = static_cast<int> (seconds * kRate); left > 0; left -= block)
        {
            const auto n = static_cast<std::size_t> (std::min (block, left));
            inL.assign (n, 0.0f);
            if (level > 0.0f)
                for (auto& v : inL)
                    v = noise (rng);
            peak = std::max (peak, process());
        }
        return peak;
    }

    float process()
    {
        inR = inL;
        l.assign (inL.size(), 0.0f);
        r = l;
        const float* ip[2] = { inL.data(), inR.data() };
        float* op[2] = { l.data(), r.data() };
        engine.process (ip, 2, op, 2, static_cast<int> (inL.size()));
        float peak = 0.0f;
        for (std::size_t i = 0; i < l.size(); ++i)
            peak = std::max ({ peak, std::abs (l[i]), std::abs (r[i]) });
        return peak;
    }
};

// Largest difference between a sleeping engine and one kept awake: play, fall asleep, play again,
// starting `offset` samples into a block.
float wakeError (const Settings& settings, double silence, int block = kBlock, std::size_t offset = 0)
{
    Rig sleeping (settings), awake (settings, false);
    float worst = 0.0f;
    const auto both = [&] (double seconds, float level)
    {
        std::uniform_real_distribution<float> noise (-level, level);
        std::mt19937 rng (static_cast<unsigned> (seconds * 1000.0));
        bool first = level > 0.0f;
        for (int left = static_cast<int> (seconds * kRate); left > 0; left -= block)
        {
            const auto n = static_cast<std::size_t> (std::min (block, left));
            sleeping.inL.assign (n, 0.0f);
            if (level > 0.0f)
                for (std::size_t i = first ? std::min (offset, n) : 0; i < n; ++i)
                    sleeping.inL[i] = noise (rng);
            first = false;
            awake.inL = sleeping.inL;
            sleeping.process();
            awake.process();
            for (std::size_t i = 0; i < n; ++i)
                worst = std::max ({ worst, std::abs (sleeping.l[i] - awake.l[i]), std::abs (sleeping.r[i] - awake.r[i]) });
        }
    };
    both (0.5, 0.25f);
    both (silence, 0.0f);
    REQUIRE (sleeping.engine.asleep());
    both (3.0, 0.25f);
    return worst;
}
} // namespace

TEST_CASE ("The effect falls asleep once its tail is gone, and not before", "[sleep]")
{
    Rig rig ({ { "decay", 2.0 } });
    rig.run (1.0, 0.25f);
    rig.run (3.0, 0.0f);
    CHECK_FALSE (rig.engine.asleep());
    rig.run (20.0, 0.0f);
    CHECK (rig.engine.asleep());
    CHECK (rig.run (1.0, 0.0f) == 0.0f);
}

TEST_CASE ("An endless or frozen tail never lets the effect sleep", "[sleep][slow]")
{
    for (const Settings& settings : { Settings { { "decay", 60.0 } }, Settings { { "heat", 100.0 }, { "decay", 8.0 } } })
    {
        Rig rig (settings);
        rig.run (1.0, 0.25f);
        rig.run (40.0, 0.0f);
        CHECK_FALSE (rig.engine.asleep());
    }
    Rig frozen ({ { "decay", 1.0 } });
    frozen.run (1.0, 0.25f);
    frozen.engine.setParameter ("freeze", 1.0);
    frozen.run (30.0, 0.0f);
    CHECK_FALSE (frozen.engine.asleep());
}

TEST_CASE ("Waking sounds as if the effect had never slept", "[sleep][slow]")
{
    for (const Settings& settings : { Settings { { "decay", 1.0 } },
                                      Settings { { "decay", 1.0 }, { "mod_depth", 50.0 }, { "mod_rate", 0.37 }, { "swirl", 100.0 } },
                                      Settings { { "decay", 1.0 }, { "sweep", 100.0 }, { "sweep_rate", 0.31 } },
                                      Settings { { "decay", 1.0 }, { "shimmer", 100.0 } },
                                      Settings { { "decay", 1.0 }, { "size_sync", 9.0 }, { "pre_delay_sync", 6.0 } },
                                      Settings { { "decay", 1.0 }, { "shape", -100.0 } } })
        CHECK (wakeError (settings, 25.0) < kSameAs);
}

TEST_CASE ("Waking does not depend on the block size or on where the sound starts", "[sleep][slow]")
{
    for (const int block : { 1, 64, 4096 })
        CHECK (wakeError ({ { "decay", 1.0 } }, 25.0, block) < kSameAs);
    CHECK (wakeError ({ { "decay", 1.0 } }, 25.0, kBlock, 101) < kSameAs);
}

TEST_CASE ("A setting moved in a sleeping effect brings no old tail back", "[sleep][slow]")
{
    for (const auto& [id, value] : { std::pair<std::string_view, double> { "shape", 100.0 }, { "size", 1800.0 },
                                     { "freeze", 1.0 }, { "decay", 60.0 } })
    {
        Rig rig ({ { "decay", 1.0 }, { "shape", -100.0 } });
        rig.run (1.0, 0.25f);
        rig.run (25.0, 0.0f);
        REQUIRE (rig.engine.asleep());
        REQUIRE (rig.engine.setParameter (id, value));
        CHECK (rig.run (6.0, 0.0f) < 1.0e-6f);
    }
}

TEST_CASE ("The dry signal goes on while the effect sleeps", "[sleep]")
{
    Rig rig ({ { "decay", 1.0 }, { "mix", 0.0 } });
    rig.run (20.0, 0.0f);
    REQUIRE (rig.engine.asleep());
    rig.run (0.1, 1.0e-8f); // below the threshold: the effect stays asleep
    CHECK (rig.engine.asleep());
    CHECK (rig.l == rig.inL);
}
