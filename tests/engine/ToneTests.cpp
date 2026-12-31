// SPDX-License-Identifier: AGPL-3.0-only
// CONF-12: Low decay and High decay. Method and domain: docs/adr/0005-duree-des-bandes.md.
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

#include "Analysis.h"
#include "Engine.h"

namespace
{
using confine::render::Audio;

constexpr double kPi = 3.14159265358979323846;
constexpr int kBlockSize = 512;
constexpr double kLowProbeHz = 100.0;
constexpr double kHighProbeHz = 10000.0;
constexpr double kBandQ = 3.0;
constexpr int kBandStages = 4;       // one third of an octave wide, steep enough to reject the mid band
constexpr double kTolerance = 0.15;
constexpr double kMinDecayPerSize = 8.0;
// Below this Spread the lines are so close that they beat against each other inside the narrow
// low band, and its duration is not defined (ADR 0005).
constexpr double kMinLowBandSpread = 25.0;

// Cascade of constant-peak band-pass biquads (RBJ).
void bandPass (std::vector<float>& x, double fc, double sampleRate)
{
    const double w = 2.0 * kPi * fc / sampleRate;
    const double alpha = std::sin (w) / (2.0 * kBandQ);
    const double a0 = 1.0 + alpha, a1 = -2.0 * std::cos (w) / a0, a2 = (1.0 - alpha) / a0, b0 = alpha / a0;
    for (int stage = 0; stage < kBandStages; ++stage)
    {
        double z1 = 0.0, z2 = 0.0;
        for (float& sample : x)
        {
            const double in = sample;
            const double out = b0 * in + z1;
            z1 = z2 - a1 * out;
            z2 = -b0 * in - a2 * out;
            sample = static_cast<float> (out);
        }
    }
}

double bandDecay (Audio audio, double fc)
{
    // Cut the silence before the first echo, then filter backwards in time: the filter's delay and
    // ringing then fall before the decay instead of lengthening it, which matters for short ones.
    auto first = audio.numSamples();
    for (const auto& channel : audio.channels)
        first = std::min (first, static_cast<std::size_t> (std::find_if (channel.begin(), channel.end(), [] (float x) { return x != 0.0f; }) - channel.begin()));
    for (auto& channel : audio.channels)
    {
        channel.erase (channel.begin(), channel.begin() + static_cast<std::ptrdiff_t> (first));
        std::reverse (channel.begin(), channel.end());
        bandPass (channel, fc, audio.sampleRate);
        std::reverse (channel.begin(), channel.end());
    }
    const auto measured = confine::render::analyse (audio).decay60Seconds;
    return measured.value_or (0.0); // 0 never passes a tolerance check
}

struct Setting
{
    double sampleRate, sizeMs, spread, density, decayS, lowPercent, highPercent;
};

void configure (confine::Engine& engine, const Setting& s)
{
    engine.setParameter ("size", s.sizeMs);
    engine.setParameter ("spread", s.spread);
    engine.setParameter ("density", s.density);
    engine.setParameter ("decay", s.decayS);
    engine.setParameter ("low_decay", s.lowPercent);
    engine.setParameter ("high_decay", s.highPercent);
    engine.setParameter ("mix", 100.0);
}

void process (confine::Engine& engine, Audio& audio, std::size_t from, std::size_t count)
{
    for (std::size_t pos = from; pos < from + count; pos += static_cast<std::size_t> (kBlockSize))
    {
        const int n = static_cast<int> (std::min (static_cast<std::size_t> (kBlockSize), from + count - pos));
        float* io[2] = { audio.channels[0].data() + pos, audio.channels[1].data() + pos };
        engine.process (io, 2, io, 2, n);
    }
}

Audio silence (double sampleRate, double seconds)
{
    Audio audio;
    audio.sampleRate = sampleRate;
    audio.channels.assign (2, std::vector<float> (static_cast<std::size_t> (seconds * sampleRate), 0.0f));
    return audio;
}

// The band's duration must follow Decay x percentage, where that duration is measurable.
void checkBand (const Setting& s, double probeHz)
{
    const double percent = probeHz < 1000.0 ? s.lowPercent : s.highPercent;
    const double target = s.decayS * percent / 100.0;
    if (target < kMinDecayPerSize * s.sizeMs / 1000.0 || (probeHz < 1000.0 && s.spread < kMinLowBandSpread))
        return;

    confine::Engine engine;
    configure (engine, s);
    engine.prepare (s.sampleRate, kBlockSize);
    // The whole of Decay, not only of the band: cutting the longer mid band short would leave a step
    // that the backward filter turns into band energy.
    auto audio = silence (s.sampleRate, 1.3 * s.decayS + 3.0 * s.sizeMs / 1000.0 + 0.5);
    audio.channels[0][0] = audio.channels[1][0] = 1.0f;
    process (engine, audio, 0, audio.numSamples());

    const double measured = bandDecay (std::move (audio), probeHz);
    INFO ("rate " << s.sampleRate << ", size " << s.sizeMs << " ms, spread " << s.spread << " %, density " << s.density
                  << " %, decay " << s.decayS << " s, low " << s.lowPercent << " %, high " << s.highPercent
                  << " %, at " << probeHz << " Hz: " << measured << " s for " << target);
    CHECK (std::abs (measured / target - 1.0) < kTolerance);
}

double energy (const Audio& a, std::size_t from, std::size_t count)
{
    double sum = 0.0;
    for (const auto& channel : a.channels)
        for (std::size_t i = from; i < from + count; ++i)
            sum += static_cast<double> (channel[i]) * channel[i];
    return sum;
}

void fillNoise (Audio& a, std::size_t count)
{
    std::mt19937 rng (12);
    std::uniform_real_distribution<float> u (-0.5f, 0.5f);
    for (auto& channel : a.channels)
        for (std::size_t i = 0; i < count; ++i)
            channel[i] = u (rng);
}
} // namespace

TEST_CASE ("the band measurement reads a known decay next to a much longer mid band", "[tone]")
{
    for (const double rate : { 44100.0, 192000.0 })
        for (const double probe : { kLowProbeHz, kHighProbeHz })
            for (const double decay : { 0.5, 2.0, 8.0 })
            {
                auto audio = silence (rate, 1.6 * decay + 0.5);
                for (std::size_t i = 0; i < audio.numSamples(); ++i)
                {
                    const double t = static_cast<double> (i) / rate;
                    const double band = std::sin (2.0 * kPi * probe * t) * std::pow (10.0, -3.0 * t / decay);
                    const double mid = std::sin (2.0 * kPi * 1000.0 * t) * std::pow (10.0, -3.0 * t / (4.0 * decay));
                    audio.channels[0][i] = audio.channels[1][i] = static_cast<float> (band + mid);
                }
                INFO ("rate " << rate << ", " << probe << " Hz, " << decay << " s");
                CHECK (std::abs (bandDecay (std::move (audio), probe) / decay - 1.0) < 0.03);
            }
}

TEST_CASE ("Low decay sets the duration at 100 Hz", "[tone][slow]")
{
    for (const double sizeMs : { 10.0, 60.0, 320.0 })
        for (const double spread : { 25.0, 62.0, 100.0 })
            for (const double density : { 0.0, 80.0, 100.0 })
                for (const double decay : { 2.0, 8.0 })
                    for (const double low : { 100.0, 80.0, 50.0, 25.0 })
                        checkBand ({ 48000.0, sizeMs, spread, density, decay, low, 50.0 }, kLowProbeHz);
}

TEST_CASE ("High decay sets the duration at 10 kHz", "[tone][slow]")
{
    for (const double sizeMs : { 10.0, 60.0, 320.0 })
        for (const double spread : { 1.0, 62.0, 100.0 })
            for (const double density : { 0.0, 80.0, 100.0 })
                for (const double decay : { 2.0, 8.0 })
                    for (const double high : { 100.0, 80.0, 50.0, 25.0 })
                        checkBand ({ 48000.0, sizeMs, spread, density, decay, 80.0, high }, kHighProbeHz);
}

TEST_CASE ("band durations hold with long decays, large sizes and both bands short", "[tone][slow]")
{
    for (const double sizeMs : { 320.0, 1000.0 })
        for (const double percent : { 50.0, 25.0 })
        {
            const Setting s { 48000.0, sizeMs, 62.0, 80.0, 30.0, percent, percent };
            checkBand (s, kLowProbeHz);
            checkBand (s, kHighProbeHz);
        }
}

TEST_CASE ("band durations hold at 44.1, 96 and 192 kHz", "[tone][slow]")
{
    for (const double rate : { 44100.0, 96000.0, 192000.0 })
        for (const double sizeMs : { 60.0, 250.0 })
            for (const double percent : { 80.0, 50.0, 25.0 })
            {
                const Setting s { rate, sizeMs, 62.0, 80.0, 8.0, percent, percent };
                checkBand (s, kLowProbeHz);
                checkBand (s, kHighProbeHz);
            }
}

// From 59.5 s on, Decay is infinite and has no band durations (ADR 0013).
constexpr double kLongestFiniteDecay = 59.0;

TEST_CASE ("no combination of Low and High decay makes the tail grow", "[tone][slow]")
{
    constexpr double kRate = 48000.0;
    constexpr std::size_t kSecond = 48000;
    for (const double low : { 10.0, 55.0, 100.0 })
        for (const double high : { 10.0, 55.0, 100.0 })
            for (const double density : { 0.0, 100.0 })
            {
                confine::Engine engine;
                configure (engine, { kRate, 320.0, 62.0, density, kLongestFiniteDecay, low, high });
                engine.prepare (kRate, kBlockSize);
                auto audio = silence (kRate, 12.0);
                fillNoise (audio, kSecond);
                process (engine, audio, 0, audio.numSamples());
                INFO ("low " << low << ", high " << high << ", density " << density);
                // Two-second windows: longer than the interference between lines.
                for (std::size_t w = 4; w + 2 <= 12; w += 2)
                    CHECK (energy (audio, w * kSecond, 2 * kSecond) < energy (audio, (w - 2) * kSecond, 2 * kSecond));
            }
}

TEST_CASE ("automating Low and High decay during a tail adds no energy", "[tone]")
{
    constexpr double kRate = 48000.0;
    constexpr std::size_t kSecond = 48000, kStep = 480; // a new pair of values every 10 ms
    for (const double sizeMs : { 10.0, 320.0 })
    {
        const Setting s { kRate, sizeMs, 62.0, 100.0, kLongestFiniteDecay, 100.0, 100.0 };
        auto still = silence (kRate, 8.0);
        fillNoise (still, kSecond);
        auto moving = still;

        confine::Engine reference, automated;
        configure (reference, s);
        configure (automated, s);
        reference.prepare (kRate, kBlockSize);
        automated.prepare (kRate, kBlockSize);
        process (reference, still, 0, still.numSamples());

        process (automated, moving, 0, kSecond);
        std::mt19937 rng (3);
        std::bernoulli_distribution coin;
        for (std::size_t pos = kSecond; pos + kStep <= moving.numSamples(); pos += kStep)
        {
            automated.setParameter ("low_decay", coin (rng) ? 100.0 : 10.0);
            automated.setParameter ("high_decay", coin (rng) ? 100.0 : 10.0);
            process (automated, moving, pos, kStep);
        }
        INFO ("size " << sizeMs);
        for (std::size_t w = 1; w < 8; ++w)
            CHECK (energy (moving, w * kSecond, kSecond) < 1.05 * energy (still, w * kSecond, kSecond));
    }
}

TEST_CASE ("the shortest settings stay finite", "[tone][slow]")
{
    for (const double rate : { 44100.0, 192000.0 })
    {
        confine::Engine engine;
        configure (engine, { rate, 2000.0, 100.0, 100.0, 0.2, 10.0, 10.0 });
        engine.prepare (rate, kBlockSize);
        auto audio = silence (rate, 6.0);
        fillNoise (audio, static_cast<std::size_t> (rate));
        process (engine, audio, 0, audio.numSamples());
        for (const auto& channel : audio.channels)
            CHECK (std::all_of (channel.begin(), channel.end(), [] (float x) { return std::isfinite (x); }));
    }
}
