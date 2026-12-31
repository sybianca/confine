// SPDX-License-Identifier: AGPL-3.0-only
// CONF-11: Decay keeps its promise. Criteria and method: docs/adr/0004-mesure-de-la-duree.md.
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

#include "Analysis.h"
#include "Engine.h"

namespace
{
using confine::render::Audio;

constexpr int kBlockSize = 512;
constexpr double kLongDecayS = 2.0;      // from here the tighter tolerance applies
constexpr double kLongTolerance = 0.05;
constexpr double kShortTolerance = 0.12;
constexpr double kMinDecayPerSize = 8.0; // the duration criterion holds when Decay >= 8 x Size
constexpr double kRenderPerDecay = 1.5;  // long enough for the end of the file to be below -60 dB

struct Setting
{
    double sampleRate, sizeMs, spreadPercent, densityPercent, decayS;
};

// Response of the effect alone to an impulse on both inputs.
Audio impulseResponse (const Setting& s, double seconds, double depthCents = 8.0)
{
    confine::Engine engine;
    engine.setParameter ("pre_delay", 0.0); // echo positions are counted from the impulse
    engine.setParameter ("mod_depth", depthCents);
    engine.setParameter ("size", s.sizeMs);
    engine.setParameter ("spread", s.spreadPercent);
    engine.setParameter ("density", s.densityPercent);
    engine.setParameter ("decay", s.decayS);
    engine.setParameter ("low_decay", 100.0); // Decay is the duration with both bands at 100 % (ADR 0004)
    engine.setParameter ("high_decay", 100.0);
    engine.setParameter ("mix", 100.0);
    engine.prepare (s.sampleRate, kBlockSize);

    const auto total = static_cast<std::size_t> (seconds * s.sampleRate);
    Audio audio;
    audio.sampleRate = s.sampleRate;
    audio.channels.assign (2, std::vector<float> (total, 0.0f));
    audio.channels[0][0] = audio.channels[1][0] = 1.0f;

    for (std::size_t pos = 0; pos < total; pos += kBlockSize)
    {
        const int n = static_cast<int> (std::min<std::size_t> (kBlockSize, total - pos));
        float* io[2] = { audio.channels[0].data() + pos, audio.channels[1].data() + pos };
        engine.process (io, 2, io, 2, n);
    }
    return audio;
}

// Measured with the same code as confine-render.
void checkDuration (const Setting& s)
{
    if (s.decayS < kMinDecayPerSize * s.sizeMs / 1000.0)
        return;
    INFO ("rate " << s.sampleRate << ", size " << s.sizeMs << " ms, spread " << s.spreadPercent
                  << " %, density " << s.densityPercent << " %, decay " << s.decayS << " s");
    const auto audio = impulseResponse (s, kRenderPerDecay * s.decayS + 3.0 * s.sizeMs / 1000.0);
    const auto measured = confine::render::analyse (audio).decay60Seconds;
    REQUIRE (measured.has_value());
    const double tolerance = s.decayS >= kLongDecayS ? kLongTolerance : kShortTolerance;
    INFO ("measured " << *measured << " s");
    CHECK (std::abs (*measured / s.decayS - 1.0) < tolerance);
}

// Equal lines (Spread 0): echo k (from 1) is the single sample at k x Size.
double echoEnergy (const Audio& a, std::size_t lineSamples, int k)
{
    const auto n = static_cast<std::size_t> (k) * lineSamples;
    const double l = a.channels[0][n], r = a.channels[1][n];
    return l * l + r * r;
}

template <typename Check>
void forEachEcho (double densityPercent, Check&& check)
{
    for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const double sizeMs : { 60.0, 250.0, 1000.0 })
            for (const double decayS : { 2.0, 8.0, 30.0 })
            {
                const auto length = static_cast<std::size_t> (std::lround (sizeMs * rate / 1000.0));
                const auto audio = impulseResponse ({ rate, sizeMs, 0.0, densityPercent, decayS }, decayS + 2.0 * sizeMs / 1000.0, 0.0); // exact echo levels: still lines (ADR 0010)
                const double first = echoEnergy (audio, length, 1);
                INFO ("rate " << rate << ", size " << sizeMs << " ms, density " << densityPercent << " %, decay " << decayS << " s");
                REQUIRE (first > 0.0);
                for (int k = 2; static_cast<std::size_t> (k) * length < audio.numSamples(); ++k)
                {
                    const double expectedDb = -60.0 * (k - 1) * static_cast<double> (length) / (rate * decayS);
                    if (expectedDb < -60.0)
                        break;
                    check (k, 10.0 * std::log10 (echoEnergy (audio, length, k) / first + 1.0e-30), expectedDb);
                }
            }
}
} // namespace

TEST_CASE ("Decay lasts what it says at 48 kHz", "[decay][slow]")
{
    for (const double sizeMs : { 10.0, 60.0, 320.0, 1000.0, 2000.0 })
        for (const double spread : { 1.0, 5.0, 25.0, 62.0, 100.0 })
            for (const double density : { 0.0, 40.0, 100.0 })
                for (const double decayS : { 0.2, 0.5, 1.99, 2.0, 8.0 })
                    checkDuration ({ 48000.0, sizeMs, spread, density, decayS });
}

TEST_CASE ("Long decays last what they say at 48 kHz", "[decay][slow]")
{
    for (const double sizeMs : { 10.0, 320.0, 2000.0 })
        for (const double spread : { 1.0, 62.0, 100.0 })
            for (const double density : { 0.0, 40.0, 100.0 })
                checkDuration ({ 48000.0, sizeMs, spread, density, 30.0 });
    checkDuration ({ 48000.0, 320.0, 62.0, 80.0, 59.0 });
}

TEST_CASE ("Decay lasts what it says at 44.1, 96 and 192 kHz", "[decay][slow]")
{
    for (const double rate : { 44100.0, 96000.0, 192000.0 })
        for (const double sizeMs : { 60.0, 250.0 })
            for (const double spread : { 1.0, 62.0 })
                for (const double density : { 0.0, 80.0 })
                    for (const double decayS : { 0.5, 2.0, 8.0 })
                        checkDuration ({ rate, sizeMs, spread, density, decayS });
}

TEST_CASE ("At Spread 0 and Density 0 every echo is at the level Decay asks for", "[decay][slow]")
{
    forEachEcho (0.0, [] (int k, double levelDb, double expectedDb)
    {
        INFO ("echo " << k << ": " << levelDb << " dB, expected " << expectedDb);
        CHECK (std::abs (levelDb - expectedDb) < 0.1);
    });
}

TEST_CASE ("At Spread 0 no echo rises above the Decay envelope", "[decay][slow]")
{
    for (const double density : { 40.0, 80.0, 100.0 })
        forEachEcho (density, [] (int k, double levelDb, double expectedDb)
        {
            INFO ("echo " << k << ": " << levelDb << " dB, envelope " << expectedDb);
            CHECK (levelDb < expectedDb + 0.5);
        });
}
