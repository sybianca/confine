// SPDX-License-Identifier: AGPL-3.0-only
// CONF-16: every setting can be automated while playing, without a click and, for Size and Spread,
// without a pitch glide.
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <random>
#include <string_view>
#include <vector>

#include "Engine.h"
#include "ParamTable.h"

using confine::Engine;
namespace params = confine::params;

namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr std::size_t kBlock = 64;
constexpr double kToneHz = 220.25;       // 2000 ms of Pre-delay is not a whole number of periods
constexpr float kToneLevel = 0.25f;
constexpr double kClickBandHz = 5000.0;   // the tone and its slow modulations leave next to nothing above
constexpr double kClickLimitDbfs = -70.0; // ADR 0009
constexpr double kSettleSeconds = 4.0, kSweepSeconds = 1.0, kAfterSeconds = 1.0;

struct Stereo
{
    std::vector<float> l, r;
    explicit Stereo (std::size_t n) : l (n, 0.0f), r (n, 0.0f) {}
    std::size_t size() const { return l.size(); }
};

std::size_t samples (double seconds, double rate) { return static_cast<std::size_t> (std::lround (seconds * rate)); }

// The value of parameter `p` at position x of its travel, 0 to 1.
double valueAt (std::size_t p, double x)
{
    const auto& info = params::kAll[p];
    return info.kind == params::Kind::Float ? params::fromNormalized (info, x) : std::round (info.min + x * (info.max - info.min));
}

// `travel` runs from 0 to 2 (two seconds) once the engine has settled.
Stereo render (std::size_t p, double rate, double start, const std::function<double (double)>& travel, double shape = 0.0,
               double sweep = 0.0)
{
    Engine e;
    if (sweep > 0.0)
        e.setParameter ("sweep", sweep);
    e.setParameter ("shape", shape);
    e.setParameter ("mix", 50.0);
    e.setParameter ("size", 120.0);
    e.setParameter ("decay", 0.6);
    e.setParameter (p, valueAt (p, start));
    e.prepare (rate, static_cast<int> (kBlock));

    const std::size_t settle = samples (kSettleSeconds, rate);
    const std::size_t total = settle + samples (2.0 * kSweepSeconds + kAfterSeconds, rate);
    std::vector<float> in (total);
    for (std::size_t i = 0; i < total; ++i)
        in[i] = kToneLevel * static_cast<float> (std::sin (2.0 * kPi * kToneHz * static_cast<double> (i) / rate));

    Stereo out (total);
    for (std::size_t pos = 0; pos < total; pos += kBlock)
    {
        if (travel && pos >= settle)
        {
            const double t = static_cast<double> (pos - settle) / static_cast<double> (samples (kSweepSeconds, rate));
            e.setParameter (p, valueAt (p, travel (std::min (t, 2.0))));
        }
        const float* ip[2] = { in.data() + pos, in.data() + pos };
        float* op[2] = { out.l.data() + pos, out.r.data() + pos };
        e.process (ip, 2, op, 2, static_cast<int> (std::min (kBlock, total - pos)));
    }
    return out;
}

// Highest sample left above kClickBandHz, from `from` on: an 8th-order high-pass (four biquads).
double clickDbfs (const std::vector<float>& x, double rate, std::size_t from)
{
    std::vector<double> y (x.begin(), x.end());
    const double w = 2.0 * kPi * kClickBandHz / rate, c = std::cos (w), alpha = std::sin (w) / std::sqrt (2.0);
    for (int stage = 0; stage < 4; ++stage)
    {
        double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
        for (auto& v : y)
        {
            const double out = ((1.0 + c) * 0.5 * (v + x2) - (1.0 + c) * x1 + 2.0 * c * y1 - (1.0 - alpha) * y2) / (1.0 + alpha);
            x2 = x1;
            x1 = v;
            y2 = y1;
            y1 = out;
            v = out;
        }
    }
    double peak = 0.0;
    for (std::size_t i = from; i < y.size(); ++i)
        peak = std::max (peak, std::abs (y[i]));
    return 20.0 * std::log10 (peak + 1.0e-12);
}

float maxStep (const Stereo& x, std::size_t from)
{
    float m = 0.0f;
    for (std::size_t i = from; i < x.size(); ++i)
        m = std::max ({ m, std::abs (x.l[i] - x.l[i - 1]), std::abs (x.r[i] - x.r[i - 1]) });
    return m;
}

bool identical (const Stereo& a, const Stereo& b)
{
    return std::memcmp (a.l.data(), b.l.data(), a.size() * sizeof (float)) == 0
        && std::memcmp (a.r.data(), b.r.data(), a.size() * sizeof (float)) == 0;
}

// There and back in one second each way, then eight hard jumps between the two ends.
double sweep (double t) { return t < 1.0 ? t : 2.0 - t; }
double jumps (double t) { return static_cast<int> (t * 8.0) % 2 == 1 ? 1.0 : 0.0; }
} // namespace

TEST_CASE ("automating any parameter over its whole range does not click", "[automation][slow]")
{
    for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (std::size_t p = 0; p < params::kAll.size(); ++p)
        {
            const auto id = params::kAll[p].id;
            INFO ("parameter " << id << " at " << rate << " Hz");
            const std::size_t from = samples (kSettleSeconds, rate);
            // Sweep rate and Resonance are silent at Sweep 0: automated with the filter fully in.
            const double filtered = id == "sweep_rate" || id == "sweep_res" ? 100.0 : 0.0;
            // Release does nothing on a steady tone, the others nothing while nothing is ducked: see DuckTests.cpp.
            if (id == "duck_dry" || id == "duck_source" || id == "duck_threshold" || id == "duck_release")
                continue;
            const Stereo low = render (p, rate, 0.0, {}, 0.0, filtered), high = render (p, rate, 1.0, {}, 0.0, filtered);
            const float steady = std::max (maxStep (low, from), maxStep (high, from));
            // Shimmer makes real content up there, octave on octave: its own automation is held to what the
            // setting does standing still (CONF-48).
            double clickLimit = kClickLimitDbfs;
            if (id == "shimmer")
                clickLimit = std::max ({ clickLimit, clickDbfs (high.l, rate, from) + 1.0, clickDbfs (high.r, rate, from) + 1.0 });
            const std::pair<const char*, double (*) (double)> moves[] = { { "sweep", sweep }, { "jumps", jumps } };
            for (const auto& [name, travel] : moves)
            {
                INFO (name);
                const Stereo out = render (p, rate, 0.0, travel, 0.0, filtered);
                CHECK_FALSE (identical (out, low)); // the setting did move
                CHECK (std::max (clickDbfs (out.l, rate, from), clickDbfs (out.r, rate, from)) < clickLimit);
                CHECK (maxStep (out, from) <= 1.5f * steady + 0.002f);
            }
        }
}

// CONF-24: a tempo that jumps or ramps while playing moves the synced Pre-delay and Size.
TEST_CASE ("a tempo change under synced Pre-delay and Size does not click", "[automation][tempo][slow]")
{
    for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        CAPTURE (rate);
        const std::size_t settle = samples (kSettleSeconds, rate);
        const std::size_t total = settle + samples (2.0 * kSweepSeconds + kAfterSeconds, rate);
        const auto play = [&] (const std::function<double (double)>& bpmAt)
        {
            Engine e;
            e.setParameter ("mix", 50.0);
            e.setParameter ("decay", 0.6);
            e.setParameter ("pre_delay_sync", 6.0); // dotted 1/16
            e.setParameter ("size_sync", 5.0);      // 1/16
            e.setTempo (120.0);
            e.prepare (rate, static_cast<int> (kBlock));
            std::vector<float> in (total);
            for (std::size_t i = 0; i < total; ++i)
                in[i] = kToneLevel * static_cast<float> (std::sin (2.0 * kPi * kToneHz * static_cast<double> (i) / rate));
            Stereo out (total);
            for (std::size_t pos = 0; pos < total; pos += kBlock)
            {
                if (pos >= settle)
                    e.setTempo (bpmAt (static_cast<double> (pos - settle) / rate));
                const float* ip[2] = { in.data() + pos, in.data() + pos };
                float* op[2] = { out.l.data() + pos, out.r.data() + pos };
                e.process (ip, 2, op, 2, static_cast<int> (std::min (kBlock, total - pos)));
            }
            return out;
        };
        const Stereo steadyOut = play ([] (double) { return 120.0; });
        const float steady = std::max (maxStep (steadyOut, settle), maxStep (play ([] (double) { return 90.0; }), settle));
        const std::pair<const char*, std::function<double (double)>> moves[] = {
            { "jump 120 to 90", [] (double) { return 90.0; } },
            { "ramp 100 to 140 in 2 s", [] (double t) { return 100.0 + 20.0 * std::min (t, 2.0); } },
        };
        for (const auto& [name, bpm] : moves)
        {
            INFO (name);
            const Stereo out = play (bpm);
            CHECK_FALSE (identical (out, steadyOut)); // the tempo was followed
            CHECK (std::max (clickDbfs (out.l, rate, settle), clickDbfs (out.r, rate, settle)) < kClickLimitDbfs);
            CHECK (maxStep (out, settle) <= 1.5f * steady + 0.002f);
        }
    }
}

// The swell moves its own read heads with Decay, and reads behind Pre-delay.
TEST_CASE ("automating Decay or Pre-delay under a swell does not click", "[automation][shape]")
{
    constexpr double kRate = 48000.0;
    const std::size_t from = samples (kSettleSeconds, kRate);
    for (const double shape : { -100.0, 100.0 })
        for (const std::string_view id : { "decay", "pre_delay" })
        {
            std::size_t p = 0;
            while (params::kAll[p].id != id)
                ++p;
            INFO ("parameter " << id << " at Shape " << shape);
            const Stereo low = render (p, kRate, 0.0, {}, shape), high = render (p, kRate, 1.0, {}, shape);
            const float steady = std::max (maxStep (low, from), maxStep (high, from));
            for (const auto travel : { sweep, jumps })
            {
                const Stereo out = render (p, kRate, 0.0, travel, shape);
                CHECK_FALSE (identical (out, low));
                CHECK (std::max (clickDbfs (out.l, kRate, from), clickDbfs (out.r, kRate, from)) < kClickLimitDbfs);
                CHECK (maxStep (out, from) <= 1.5f * steady + 0.002f);
            }
        }
}

// Around the centre the direct feed is still there, unlike at the two ends of the sweep.
TEST_CASE ("jumping between Shape 0 and -30 does not click", "[automation][shape]")
{
    constexpr double kRate = 48000.0;
    std::size_t p = 0;
    while (params::kAll[p].id != "shape")
        ++p;
    const std::size_t from = samples (kSettleSeconds, kRate);
    const Stereo low = render (p, kRate, 0.35, {}), high = render (p, kRate, 0.5, {});
    const float steady = std::max (maxStep (low, from), maxStep (high, from));
    const Stereo out = render (p, kRate, 0.35, [] (double t) { return jumps (t) > 0.5 ? 0.5 : 0.35; });
    CHECK_FALSE (identical (out, low));
    CHECK (std::max (clickDbfs (out.l, kRate, from), clickDbfs (out.r, kRate, from)) < kClickLimitDbfs);
    CHECK (maxStep (out, from) <= 1.5f * steady + 0.002f);
}

// --- Size and Spread: a 50 ms crossfade between two read heads ------------------------------------

namespace
{
constexpr double kFadeSeconds = 0.05;

// Wet only, one echo per line and pass: nothing but the delay lines.
Stereo renderLines (double rate, const Stereo& in, double size, double spread, const char* id = nullptr, double to = 0.0, std::size_t at = 0)
{
    Engine e;
    e.setParameter ("mix", 100.0);
    e.setParameter ("pre_delay", 0.0);
    e.setParameter ("density", 0.0);
    e.setParameter ("mod_depth", 0.0); // the crossfade alone (ADR 0010)
    e.setParameter ("size", size);
    e.setParameter ("spread", spread);
    e.prepare (rate, static_cast<int> (kBlock));
    Stereo out (in.size());
    for (std::size_t pos = 0; pos < in.size(); pos += kBlock)
    {
        if (id != nullptr && pos == at)
            e.setParameter (id, to);
        const float* ip[2] = { in.l.data() + pos, in.r.data() + pos };
        float* op[2] = { out.l.data() + pos, out.r.data() + pos };
        e.process (ip, 2, op, 2, static_cast<int> (std::min (kBlock, in.size() - pos)));
    }
    return out;
}
} // namespace

TEST_CASE ("a new Size crossfades between the old and new echo over 50 ms, without gliding", "[automation]")
{
    for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const auto& [from, to] : { std::pair { 120.0, 180.0 }, std::pair { 180.0, 120.0 } })
        {
            CAPTURE (rate, from, to);
            const std::size_t start = 1024 * kBlock, fade = samples (kFadeSeconds, rate);
            const long shift = static_cast<long> (samples (to / 1000.0, rate)) - static_cast<long> (samples (from / 1000.0, rate));
            Stereo in (start + samples (0.2, rate));
            std::mt19937 rng (7);
            std::uniform_real_distribution<float> noise (-0.5f, 0.5f);
            for (std::size_t i = 0; i < in.size(); ++i)
                in.l[i] = in.r[i] = noise (rng);
            const Stereo old = renderLines (rate, in, from, 0.0);
            const Stereo moved = renderLines (rate, in, from, 0.0, "size", to, start);

            // The new head reads what the old one read `shift` samples earlier: the same pitch, not a glide.
            float worst = 0.0f;
            for (std::size_t n = start; n < start + fade; ++n)
            {
                const float mix = static_cast<float> (n - start + 1) / static_cast<float> (fade);
                const auto other = static_cast<std::size_t> (static_cast<long> (n) - shift);
                worst = std::max (worst, std::abs (moved.l[n] - (old.l[n] + mix * (old.l[other] - old.l[n]))));
                worst = std::max (worst, std::abs (moved.r[n] - (old.r[n] + mix * (old.r[other] - old.r[n]))));
            }
            CHECK (worst < 1.0e-6f);
        }
}

TEST_CASE ("a new Spread fades every line in at its new length over 50 ms, without gliding", "[automation]")
{
    for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        CAPTURE (rate);
        // At Spread 25 % the lines last 107 to 200 ms: before Size (200 ms), each is heard exactly once.
        const std::size_t firstPass = samples (0.2, rate);
        const std::size_t start = samples (0.1, rate) / kBlock * kBlock, fade = samples (kFadeSeconds, rate);
        Stereo in (firstPass);
        in.l[0] = in.r[0] = 1.0f;
        const Stereo spread = renderLines (rate, in, 200.0, 25.0);
        const Stereo moved = renderLines (rate, in, 200.0, 0.0, "spread", 25.0, start);

        float worst = 0.0f, faded = 0.0f;
        for (std::size_t n = 0; n < firstPass; ++n)
        {
            const float mix = n < start ? 0.0f : std::min (1.0f, static_cast<float> (n - start + 1) / static_cast<float> (fade));
            worst = std::max ({ worst, std::abs (moved.l[n] - mix * spread.l[n]), std::abs (moved.r[n] - mix * spread.r[n]) });
            if (mix > 0.0f && mix < 1.0f)
                faded = std::max (faded, std::abs (spread.l[n]));
        }
        CHECK (worst < 1.0e-6f);
        CHECK (faded > 0.0f); // some echoes did fall inside the fade
    }
}

// --- Endless modes: their protections come and go without a click ---------------------------------

namespace
{
constexpr double kChangeAt = 4.0, kChangingFor = 2.0, kTogglesPerSecond = 8.0;

// A tone at `level`, wet only, without modulation; `value` of `id` over time.
Stereo renderTone (float level, double seconds, const char* id, const std::function<double (double)>& value)
{
    constexpr double kRate = 48000.0;
    Engine e;
    e.setParameter ("mix", 100.0);
    e.setParameter ("mod_depth", 0.0);
    e.setParameter ("decay", 59.0);
    e.setParameter (id, value (0.0));
    e.prepare (kRate, static_cast<int> (kBlock));
    std::vector<float> in (samples (seconds, kRate));
    for (std::size_t i = 0; i < in.size(); ++i)
        in[i] = level * static_cast<float> (std::sin (2.0 * kPi * kToneHz * static_cast<double> (i) / kRate));
    Stereo out (in.size());
    for (std::size_t pos = 0; pos < in.size(); pos += kBlock)
    {
        e.setParameter (id, value (static_cast<double> (pos) / kRate));
        const float* ip[2] = { in.data() + pos, in.data() + pos };
        float* op[2] = { out.l.data() + pos, out.r.data() + pos };
        e.process (ip, 2, op, 2, static_cast<int> (std::min (kBlock, in.size() - pos)));
    }
    return out;
}

double loudClickDbfs (const Stereo& x)
{
    const std::size_t from = samples (kChangeAt - 1.0, 48000.0);
    return std::max (clickDbfs (x.l, 48000.0, from), clickDbfs (x.r, 48000.0, from));
}

bool toggledOn (double t)
{
    return t >= kChangeAt && t < kChangeAt + kChangingFor
           && static_cast<int> ((t - kChangeAt) * kTogglesPerSecond) % 2 == 0;
}

// Loud signals are bent by the protections themselves, so the band above 5 kHz is compared with what
// they leave when held: ramped over 50 ms, the toggling stays within `marginDb` of it.
void checkToggleDecay (float level, double marginDb)
{
    const double seconds = kChangeAt + kChangingFor + 1.0;
    const double held = std::max (loudClickDbfs (renderTone (level, seconds, "decay", [] (double) { return 59.0; })),
                                  loudClickDbfs (renderTone (level, seconds, "decay", [] (double) { return 60.0; })));
    const double toggled = loudClickDbfs (renderTone (level, seconds, "decay", [] (double t) { return toggledOn (t) ? 60.0 : 59.0; }));
    CAPTURE (level, held, toggled);
    CHECK (toggled < held + marginDb);
}
} // namespace

// Correct: +25 dB; guard engaged in one sample: +61 dB.
TEST_CASE ("the guard on the effect comes and goes without a click", "[automation][ceiling]")
{
    checkToggleDecay (2.0f, 40.0);
}

// Quiet enough for the guard to stay idle. Correct: +11 dB; lines clipped in one sample: +62 dB.
TEST_CASE ("the clip in the lines comes and goes without a click", "[automation][ceiling]")
{
    checkToggleDecay (0.5f, 25.0);
}

TEST_CASE ("Bypass closes and opens an endless loop without leaving a click in it", "[automation][ceiling]")
{
    const double seconds = kChangeAt + kChangingFor + 2.0;
    const auto bypass = [] (double t) { return toggledOn (t) ? 1.0 : 0.0; };
    // "decay" keeps its 59 s from renderTone unless set: here the loop must be endless.
    constexpr double kRate = 48000.0;
    Engine e;
    e.setParameter ("mix", 100.0);
    e.setParameter ("mod_depth", 0.0);
    e.setParameter ("decay", 60.0);
    e.prepare (kRate, static_cast<int> (kBlock));
    std::vector<float> in (samples (seconds, kRate));
    for (std::size_t i = 0; i < in.size(); ++i)
        in[i] = 0.05f * static_cast<float> (std::sin (2.0 * kPi * kToneHz * static_cast<double> (i) / kRate));
    Stereo out (in.size());
    for (std::size_t pos = 0; pos < in.size(); pos += kBlock)
    {
        e.setParameter ("bypass", bypass (static_cast<double> (pos) / kRate));
        const float* ip[2] = { in.data() + pos, in.data() + pos };
        float* op[2] = { out.l.data() + pos, out.r.data() + pos };
        e.process (ip, 2, op, 2, static_cast<int> (std::min (kBlock, in.size() - pos)));
    }
    // What a click leaves in a lossless loop is still there once Bypass has stopped moving.
    const std::size_t after = samples (kChangeAt + kChangingFor + 0.5, kRate);
    CHECK (std::max (clickDbfs (out.l, kRate, after), clickDbfs (out.r, kRate, after)) < kClickLimitDbfs);
}
