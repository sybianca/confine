// SPDX-License-Identifier: AGPL-3.0-only
// Load of the engine, block by block, as processBlock drives it: every parameter handed over, the tempo,
// then the block (ADR 0014). macOS only. Times are CPU time of the thread, so that preemption does not
// count; run it on mains power on a quiet machine.
//
//   confine-bench [--rate 48000] [--block 128] [--seconds 60] [--instances 1] [--only text]
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <memory>
#include <numeric>
#include <pthread.h>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#if defined(__x86_64__)
 #include <xmmintrin.h>
#endif

#include "Engine.h"

namespace
{
constexpr double kDefaultRate = 48000.0;
constexpr int kDefaultBlock = 128;
constexpr double kDefaultSeconds = 60.0;
constexpr double kWarmUpSeconds = 3.0; // fills the delay lines before timing
constexpr double kDieOutSeconds = 80.0; // silence before a silent scenario is timed: tail and memories
constexpr double kTwoPi = 6.28318530717958647692;

struct Options
{
    double rate = kDefaultRate;
    int block = kDefaultBlock;
    double seconds = kDefaultSeconds;
    int instances = 1;
    std::string only;
};

// Flushes denormals to zero, as ScopedNoDenormals does in processBlock.
void flushDenormals()
{
#if defined(__aarch64__)
    std::uint64_t fpcr = 0;
    asm volatile ("mrs %0, fpcr" : "=r"(fpcr));
    fpcr |= std::uint64_t { 1 } << 24;
    asm volatile ("msr fpcr, %0" : : "r"(fpcr));
#elif defined(__x86_64__)
    _mm_setcsr (_mm_getcsr() | 0x8040);
#endif
}

// What the host's parameters hold, in the order of params::kAll.
using Values = std::array<double, confine::params::kAll.size()>;

Values defaultValues()
{
    Values v {};
    for (std::size_t i = 0; i < v.size(); ++i)
        v[i] = confine::params::kAll[i].def;
    return v;
}

void set (Values& v, std::string_view id, double value)
{
    for (std::size_t i = 0; i < v.size(); ++i)
        if (confine::params::kAll[i].id == id)
        {
            v[i] = value;
            return;
        }
    std::fprintf (stderr, "unknown parameter %.*s\n", static_cast<int> (id.size()), id.data());
    std::exit (1);
}

// The part of processBlock the engine pays for.
void hand (confine::Engine& e, const Values& v, double bpm)
{
    for (std::size_t i = 0; i < v.size(); ++i)
        e.setParameter (i, v[i]);
    e.setTempo (bpm);
}

// 0 to 1 and back, `period` seconds, so that nothing settles.
double sweep (double t, double period, double phase = 0.0)
{
    return 0.5 - 0.5 * std::cos (kTwoPi * (t / period + phase));
}

double between (double from, double to, double x) { return from + (to - from) * x; }

// Everything on: diffusion, both cuts, width, deep modulation, a long reverse or bloom Shape.
void everythingOn (Values& e)
{
    for (const auto& [id, value] : { std::pair<const char*, double> { "shape", -75.0 }, { "size", 1500.0 },
                                     { "density", 100.0 }, { "mod_depth", 50.0 }, { "mod_rate", 5.0 },
                                     { "low_cut", 200.0 }, { "high_cut", 6000.0 }, { "width", 150.0 },
                                     { "mix", 60.0 }, { "output", -3.0 }, { "decay", 20.0 },
                                     { "swirl", 100.0 }, { "sweep", 100.0 }, { "heat", 100.0 }, { "shimmer", 100.0 } })
        set (e, id, value);
}

// Every continuous setting, at once.
void move (Values& e, double t)
{
    set (e, "pre_delay", between (0.0, 500.0, sweep (t, 3.1)));
    set (e, "shape", between (-100.0, 100.0, sweep (t, 4.0)));
    set (e, "size", between (10.0, 2000.0, sweep (t, 5.3)));
    set (e, "spread", between (0.0, 100.0, sweep (t, 2.3)));
    set (e, "density", between (0.0, 100.0, sweep (t, 1.9)));
    set (e, "decay", between (0.2, 30.0, sweep (t, 3.7)));
    set (e, "low_decay", between (10.0, 100.0, sweep (t, 2.9)));
    set (e, "high_decay", between (10.0, 100.0, sweep (t, 3.3)));
    set (e, "mod_rate", between (0.1, 10.0, sweep (t, 4.3)));
    set (e, "mod_depth", between (10.0, 50.0, sweep (t, 2.7)));
    set (e, "low_cut", between (30.0, 1000.0, sweep (t, 2.1)));
    set (e, "high_cut", between (1000.0, 19000.0, sweep (t, 1.7)));
    set (e, "width", between (0.0, 200.0, sweep (t, 3.9)));
    set (e, "mix", between (0.0, 100.0, sweep (t, 4.7)));
    set (e, "output", between (-24.0, 12.0, sweep (t, 5.9)));
    set (e, "swirl", between (10.0, 100.0, sweep (t, 3.5)));
    set (e, "sweep", between (10.0, 100.0, sweep (t, 2.5)));
    set (e, "sweep_rate", between (0.1, 10.0, sweep (t, 4.1)));
    set (e, "sweep_res", between (0.0, 100.0, sweep (t, 3.2)));
    set (e, "heat", between (10.0, 100.0, sweep (t, 4.9)));
    set (e, "shimmer", between (10.0, 100.0, sweep (t, 5.1)));
}

// Pre-delay and Size on notes, and a tempo that never stands still.
double syncedTempo (Values& e, double t)
{
    set (e, "pre_delay_sync", 6.0);
    set (e, "size_sync", 9.0);
    return between (60.0, 200.0, sweep (t, 6.0));
}

struct Scenario
{
    const char* name;
    void (*setUp) (Values&);
    double (*perBlock) (Values&, double seconds); // returns the tempo
    bool thenSilent = false;                      // input stops after the warm-up
};

const Scenario kScenarios[] = {
    { "Heat 75", [] (Values& e) { set (e, "heat", 75.0); }, [] (Values&, double) { return 120.0; } },
    { "defaults", [] (Values&) {}, [] (Values&, double) { return 120.0; } },
    { "everything on, still", everythingOn, [] (Values&, double) { return 120.0; } },
    { "everything moving", everythingOn,
      [] (Values& e, double t) { move (e, t); return 120.0; } },
    { "moving + infinite Decay (ceiling)", everythingOn,
      [] (Values& e, double t) { move (e, t); set (e, "decay", 60.0); return 120.0; } },
    { "moving + tempo sync", everythingOn,
      [] (Values& e, double t) { move (e, t); return syncedTempo (e, t); } },
    { "moving + infinite + sync (worst)", everythingOn,
      [] (Values& e, double t) { move (e, t); set (e, "decay", 60.0); return syncedTempo (e, t); } },
    { "moving + Freeze toggled", everythingOn,
      [] (Values& e, double t)
      {
          move (e, t);
          set (e, "freeze", std::fmod (t, 1.0) < 0.5 ? 0.0 : 1.0);
          return 120.0;
      } },
    { "infinite, still, loud input", everythingOn,
      [] (Values& e, double) { set (e, "decay", 60.0); set (e, "shape", 75.0); return 120.0; } },
    { "Freeze held", everythingOn,
      [] (Values& e, double t) { set (e, "freeze", t > 0.0 ? 1.0 : 0.0); return 120.0; } },
    { "Shape still at 75", everythingOn,
      [] (Values& e, double) { set (e, "shape", 75.0); return 120.0; } },
    { "Shape moving 55 to 100", everythingOn,
      [] (Values& e, double t) { set (e, "shape", between (55.0, 100.0, sweep (t, 2.0))); return 120.0; } },
    { "silent, defaults", [] (Values&) {}, [] (Values&, double) { return 120.0; }, true },
    // Heat would sustain the tail, which never sleeps.
    { "silent, everything on but Heat", [] (Values& e) { everythingOn (e); set (e, "heat", 0.0); },
      [] (Values&, double) { return 120.0; }, true },
};

double cpuSeconds()
{
    return static_cast<double> (clock_gettime_nsec_np (CLOCK_THREAD_CPUTIME_ID)) * 1.0e-9;
}

void run (const Scenario& scenario, const Options& o)
{
    std::mt19937 rng (25);
    std::uniform_real_distribution<float> sample (-1.0f, 1.0f); // full scale: the ceiling has work
    std::vector<float> noise (static_cast<std::size_t> (o.rate));
    for (auto& x : noise)
        x = sample (rng);

    std::vector<std::unique_ptr<confine::Engine>> engines;
    Values values = defaultValues();
    scenario.setUp (values);
    double bpm = scenario.perBlock (values, 0.0);
    for (int i = 0; i < o.instances; ++i)
    {
        engines.push_back (std::make_unique<confine::Engine>());
        hand (*engines.back(), values, bpm);
        engines.back()->prepare (o.rate, o.block);
    }

    std::vector<float> left (static_cast<std::size_t> (o.block)), right (left);
    float* channels[] = { left.data(), right.data() };
    const double blockSeconds = o.block / o.rate;
    const auto warmUp = static_cast<long> (kWarmUpSeconds / blockSeconds);
    const auto playing = warmUp; // blocks with input, for a silent scenario
    const auto untimed = warmUp + (scenario.thenSilent ? static_cast<long> (kDieOutSeconds / blockSeconds) : 0L);
    const auto blocks = std::max (1L, static_cast<long> (o.seconds / blockSeconds));
    std::vector<double> load; // per block and per instance, % of the block's duration
    load.reserve (static_cast<std::size_t> (blocks));
    std::size_t read = 0;
    float peak = 0.0f;

    for (long b = 0; b < untimed + blocks; ++b)
    {
        const double t = static_cast<double> (b) * blockSeconds;
        double spent = 0.0;
        bpm = scenario.perBlock (values, t);
        for (auto& engine : engines)
        {
            std::size_t at = read;
            for (std::size_t n = 0; n < left.size(); ++n)
            {
                const bool quiet = scenario.thenSilent && b >= playing;
                left[n] = quiet ? 0.0f : noise[at];
                right[n] = quiet ? 0.0f : noise[(at + noise.size() / 2) % noise.size()];
                at = (at + 1) % noise.size();
            }
            const double start = cpuSeconds();
            hand (*engine, values, bpm);
            engine->process (channels, 2, channels, 2, o.block);
            spent += cpuSeconds() - start;
            peak = std::max (peak, std::abs (left[0]));
        }
        read = (read + left.size()) % noise.size();
        if (b >= untimed)
            load.push_back (100.0 * spent / (blockSeconds * o.instances));
    }

    const double mean = std::accumulate (load.begin(), load.end(), 0.0) / static_cast<double> (load.size());
    std::sort (load.begin(), load.end());
    const auto at = [&load] (double q) { return load[static_cast<std::size_t> (q * static_cast<double> (load.size() - 1))]; };
    std::printf ("%-36s mean %6.2f %%  median %6.2f %%  p99.9 %6.2f %%  max %6.2f %%  (peak %.2f)\n",
                 scenario.name, mean, at (0.5), at (0.999), load.back(), static_cast<double> (peak));
    std::fflush (stdout);
}
} // namespace

int main (int argc, char* argv[])
{
    Options o;
    for (int i = 1; i + 1 < argc; i += 2)
    {
        const std::string_view key = argv[i];
        const char* value = argv[i + 1];
        if (key == "--rate")
            o.rate = std::atof (value);
        else if (key == "--block")
            o.block = std::atoi (value);
        else if (key == "--seconds")
            o.seconds = std::atof (value);
        else if (key == "--instances")
            o.instances = std::atoi (value);
        else if (key == "--only")
            o.only = value;
    }
    if (o.rate < 8000.0 || o.block < 1 || o.seconds <= 0.0 || o.instances < 1)
    {
        std::fprintf (stderr, "usage: confine-bench [--rate hz] [--block n] [--seconds s] [--instances n] [--only text]\n");
        return 1;
    }

    pthread_set_qos_class_self_np (QOS_CLASS_USER_INTERACTIVE, 0); // asks for a performance core
    flushDenormals();
    std::printf ("%.0f Hz, block %d, %.0f s, %d instance(s), %% of one core per instance\n",
                 o.rate, o.block, o.seconds, o.instances);
    for (const auto& scenario : kScenarios)
        if (o.only.empty() || std::string_view (scenario.name).find (o.only) != std::string_view::npos)
            run (scenario, o);
    return 0;
}
