// SPDX-License-Identifier: AGPL-3.0-only
// CONF-41: the factory presets sit at comparable loudness, never clip, and their texts fit their tiles.
// Loudness is that of the whole output (dry and effect, at the preset's Mix), ITU-R BS.1770 integrated,
// averaged over three sources made here.
#include <algorithm>
#include <cmath>
#include <functional>
#include <random>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "Engine.h"
#include "FactoryPresets.h"
#include "Fonts.h"
#include "Layout.h"
#include "Strings.h"
#include "Theme.h"

using namespace confine;
namespace layout = confine::ui::layout;
namespace theme = confine::ui::theme;

namespace
{
constexpr double kRate = 48000.0, kTwoPi = 6.283185307179586;
constexpr double kPlayedSeconds = 2.0, kTotalSeconds = 8.0;
constexpr float kSourcePeak = 0.5f; // -6 dBFS
constexpr double kMaxSpreadLu = 3.0;
constexpr int kEndless = 3;

using Source = std::vector<float>;

Source make (const std::function<double (double)>& sample)
{
    Source x (static_cast<std::size_t> (kTotalSeconds * kRate), 0.0f);
    for (std::size_t i = 0; i < static_cast<std::size_t> (kPlayedSeconds * kRate); ++i)
        x[i] = static_cast<float> (sample (static_cast<double> (i) / kRate));
    float peak = 0.0f;
    for (const float v : x)
        peak = std::max (peak, std::abs (v));
    for (float& v : x)
        v *= kSourcePeak / peak;
    return x;
}

const std::vector<Source>& sources()
{
    static const std::vector<Source> made = []
    {
        std::mt19937 rng (7);
        std::uniform_real_distribution<double> noise (-1.0, 1.0);
        // A snare each half second, a sung note with vibrato, a chord of saws.
        auto snare = make ([&] (double t)
        {
            const double s = std::fmod (t, 0.5);
            return noise (rng) * std::exp (-s / 0.04) + 0.6 * std::sin (kTwoPi * 190.0 * s) * std::exp (-s / 0.07);
        });
        auto voice = make ([] (double t)
        {
            const double phase = kTwoPi * 220.0 * t + 1.5 * std::sin (kTwoPi * 5.0 * t);
            double y = 0.0;
            for (int h = 1; h <= 8; ++h)
                y += std::sin (h * phase) / (h == 3 ? 1.0 : h);
            return y * std::min (1.0, std::min (t, kPlayedSeconds - t) / 0.1);
        });
        auto chord = make ([] (double t)
        {
            double y = 0.0;
            for (const double hz : { 110.0, 164.81, 277.18 })
                y += 2.0 * std::fmod (hz * t, 1.0) - 1.0;
            return y * std::min (1.0, std::min (t, kPlayedSeconds - t) / 0.02);
        });
        return std::vector<Source> { std::move (snare), std::move (voice), std::move (chord) };
    }();
    return made;
}

struct Heard
{
    double lufs = 0.0;
    float peak = 0.0f;
};

// Mean square per 100 ms of the K-weighted channel, added into `steps`.
void weigh (const std::vector<float>& x, std::vector<double>& steps)
{
    struct Biquad
    {
        double b0, b1, b2, a1, a2, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        double run (double in)
        {
            const double out = b0 * in + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = in; y2 = y1; y1 = out;
            return out;
        }
    };
    Biquad shelf { 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585 };
    Biquad highPass { 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 };
    const auto step = static_cast<std::size_t> (0.1 * kRate);
    steps.resize (x.size() / step, 0.0);
    for (std::size_t i = 0; i < steps.size() * step; ++i)
    {
        const double v = highPass.run (shelf.run (x[i]));
        steps[i / step] += v * v / static_cast<double> (step);
    }
}

double integrated (const std::vector<double>& steps)
{
    std::vector<double> blocks; // 400 ms, every 100 ms
    for (std::size_t i = 0; i + 4 <= steps.size(); ++i)
        blocks.push_back ((steps[i] + steps[i + 1] + steps[i + 2] + steps[i + 3]) / 4.0);
    const auto lufs = [] (double power) { return -0.691 + 10.0 * std::log10 (power + 1.0e-20); };
    double gate = -70.0, result = -100.0;
    for (int pass = 0; pass < 2; ++pass)
    {
        double sum = 0.0;
        int count = 0;
        for (const double p : blocks)
            if (lufs (p) > gate)
            {
                sum += p;
                ++count;
            }
        result = count > 0 ? lufs (sum / count) : -100.0;
        gate = result - 10.0;
    }
    return result;
}

Heard play (const Preset& preset)
{
    Heard heard;
    for (const auto& source : sources())
    {
        Engine e;
        for (std::size_t p = 0; p < preset.values.size(); ++p)
            e.setParameter (p, preset.values[p]);
        constexpr std::size_t kBlock = 256;
        e.prepare (kRate, static_cast<int> (kBlock));
        std::vector<float> l (source.size(), 0.0f), r (source.size(), 0.0f);
        for (std::size_t pos = 0; pos < source.size(); pos += kBlock)
        {
            const float* in[2] = { source.data() + pos, source.data() + pos };
            float* out[2] = { l.data() + pos, r.data() + pos };
            e.process (in, 2, out, 2, static_cast<int> (std::min (kBlock, source.size() - pos)));
        }
        for (std::size_t i = 0; i < l.size(); ++i)
            heard.peak = std::max ({ heard.peak, std::abs (l[i]), std::abs (r[i]) });
        std::vector<double> steps;
        weigh (l, steps);
        weigh (r, steps);
        heard.lufs += integrated (steps) / static_cast<double> (sources().size());
    }
    return heard;
}
} // namespace

TEST_CASE ("presets sit within 3 LU of one another, Endless aside, and none clips", "[presets][levels]")
{
    double quietest = 0.0, loudest = -200.0;
    for (const auto& preset : factoryPresets())
    {
        const auto heard = play (preset);
        WARN (preset.name.toStdString() << "  " << heard.lufs << " LUFS, peak " << 20.0 * std::log10 (heard.peak) << " dBFS");
        INFO (preset.name.toStdString());
        CHECK (heard.peak <= 1.0f);
        if (preset.category != kEndless)
        {
            quietest = std::min (quietest, heard.lufs);
            loudest = std::max (loudest, heard.lufs);
        }
    }
    CHECK (loudest - quietest <= kMaxSpreadLu);
}

TEST_CASE ("preset names and descriptions fit their tiles", "[presets]")
{
    const juce::SharedResourcePointer<ui::Fonts> fonts;
    const int column = (layout::browser::kList.getWidth() - layout::browser::kColumnGap) / layout::browser::kColumns;
    const auto room = static_cast<float> (column - 2 * layout::browser::kTilePaddingX);
    for (const auto& preset : factoryPresets())
    {
        INFO (preset.name.toStdString());
        CHECK (juce::GlyphArrangement::getStringWidth (fonts->semiBold (theme::kFontLargePx), preset.name) <= room);
        CHECK (juce::GlyphArrangement::getStringWidth (fonts->regular (theme::kFontBodyPx), preset.description) <= room);
    }
}
