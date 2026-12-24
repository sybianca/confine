// SPDX-License-Identifier: AGPL-3.0-only
// Tests of CONF-32, CONF-33 and CONF-35.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <thread>
#include <vector>

#include "Engine.h"
#include "Fonts.h"
#include "HelpBar.h"
#include "Layout.h"
#include "PluginProcessor.h"
#include "ResponseModel.h"
#include "ResponseView.h"
#include "ResponseWorker.h"
#include "Strings.h"
#include "Theme.h"
#include "ZoneModel.h"

using namespace confine;
using namespace confine::ui;
using Catch::Approx;
namespace curve = confine::ui::layout::curve;

namespace
{
constexpr double kReferenceRate = 48000.0;
constexpr int kBlockSize = 512;
constexpr double kDecayMarkTolerance = 0.05; // CONF-32
constexpr int kTimeoutMs = 20000;

ResponseRequest with (std::initializer_list<std::pair<Param, double>> settings, double bpm = 120.0)
{
    ResponseRequest r;
    for (const auto& [p, v] : settings)
        r.values[indexOf (p)] = v;
    r.bpm = bpm;
    return r;
}

// ---- The reference of the -60 dB mark: the real engine at 48 kHz, tone neutral, measured as
// confine-render measures (backward-integrated energy of both channels, from the first non-zero sample).
// The time is counted from the input, as on the axis of the curve.
double measuredSeconds (const ResponseRequest& r, double renderSeconds)
{
    Engine engine;
    engine.setTempo (r.bpm);
    for (std::size_t i = 0; i < kNumParams; ++i)
        engine.setParameter (i, r.values[i]);
    engine.setParameter ("low_decay", 100.0);
    engine.setParameter ("high_decay", 100.0);
    engine.setParameter ("mix", 100.0);
    engine.prepare (kReferenceRate, kBlockSize);

    const auto total = static_cast<std::size_t> (renderSeconds * kReferenceRate);
    std::vector<float> left (total, 0.0f), right (total, 0.0f);
    left[0] = right[0] = 1.0f;
    for (std::size_t pos = 0; pos < total; pos += kBlockSize)
    {
        const int n = static_cast<int> (std::min<std::size_t> (kBlockSize, total - pos));
        float* io[2] = { left.data() + pos, right.data() + pos };
        engine.process (io, 2, io, 2, n);
    }

    std::vector<double> rest (total, 0.0);
    double sum = 0.0;
    std::size_t first = total;
    for (std::size_t i = total; i-- > 0;)
    {
        const double e = static_cast<double> (left[i]) * left[i] + static_cast<double> (right[i]) * right[i];
        if (e > 0.0)
            first = i;
        sum += e;
        rest[i] = sum;
    }
    REQUIRE (first < total);
    const double limit = rest[first] * 1.0e-6;
    std::size_t i = first;
    while (i < total && rest[i] > limit)
        ++i;
    REQUIRE (i < total);
    return static_cast<double> (i) / kReferenceRate;
}

struct Case
{
    const char* name;
    ResponseRequest request;
    double renderSeconds;
};

std::vector<Case> nineteenSettings()
{
    using P = Param;
    return {
        { "default", with ({}), 13.0 },
        { "decay 0.5 s", with ({ { P::decay, 0.5 } }), 2.5 },
        { "decay 2 s", with ({ { P::decay, 2.0 } }), 5.0 },
        { "decay 30 s", with ({ { P::decay, 30.0 } }), 42.0 },
        { "decay 59 s", with ({ { P::decay, 59.0 } }), 79.0 },
        { "small room", with ({ { P::preDelay, 8.0 }, { P::size, 38.0 }, { P::spread, 85.0 }, { P::density, 100.0 }, { P::decay, 0.9 } }), 2.0 },
        { "size 2 s", with ({ { P::size, 2000.0 } }), 17.0 },
        // Not a whole number of echoes per Decay: there, echo k lands exactly on -60 dB and rounding alone
        // decides whether the measure, here or in confine-render, counts it.
        { "single repeats", with ({ { P::preDelay, 0.0 }, { P::size, 500.0 }, { P::spread, 0.0 }, { P::density, 0.0 }, { P::decay, 6.2 } }), 11.0 },
        { "loose steps", with ({ { P::preDelay, 0.0 }, { P::size, 500.0 }, { P::spread, 22.0 }, { P::density, 25.0 }, { P::decay, 7.0 } }), 11.0 },
        { "wide wash", with ({ { P::size, 900.0 }, { P::spread, 100.0 }, { P::density, 100.0 }, { P::decay, 20.0 } }), 30.0 },
        { "density 0", with ({ { P::density, 0.0 } }), 13.0 },
        { "pre-delay 2 s", with ({ { P::preDelay, 2000.0 }, { P::decay, 4.0 } }), 9.0 },
        { "reverse 100", with ({ { P::preDelay, 0.0 }, { P::shape, -100.0 }, { P::decay, 3.0 } }), 5.0 },
        { "reverse 50", with ({ { P::shape, -50.0 }, { P::decay, 6.0 } }), 15.0 },
        { "bloom 70", with ({ { P::shape, 70.0 }, { P::size, 700.0 }, { P::decay, 14.0 } }), 27.0 },
        { "bloom 100", with ({ { P::shape, 100.0 } }), 19.0 },
        { "decay 0.2 s", with ({ { P::preDelay, 0.0 }, { P::size, 100.0 }, { P::decay, 0.2 } }), 1.0 },
        { "synced, 90 BPM", with ({ { P::preDelaySync, 7.0 }, { P::sizeSync, 9.0 }, { P::decay, 5.0 } }, 90.0), 10.0 },
        { "low and high decay 10 %", with ({ { P::lowDecay, 10.0 }, { P::highDecay, 10.0 }, { P::decay, 12.0 } }), 18.0 },
    };
}

float maxBar (const ResponseData& d, int from, int to)
{
    float m = 0.0f;
    for (int i = from; i < to; ++i)
        m = std::max (m, d.bars[static_cast<std::size_t> (i)]);
    return m;
}

int barAt (double seconds, double window) { return static_cast<int> (std::sqrt (seconds / window) * kBarCount); }

struct Fixture
{
    juce::TemporaryFile presets;
    ConfineProcessor processor;
    ParameterSet parameters { processor.getAPVTS() };
    CompareSlots compare { parameters };
    PresetStore store { presets.getFile() };
    PresetSession session { store, parameters };
    std::atomic<double> bpm { 120.0 };
    std::atomic<int> scale { 0 };
    Context context { parameters, compare, session, bpm, scale };
};

juce::Image paint (juce::Component& c)
{
    juce::Image image (juce::Image::ARGB, c.getWidth(), c.getHeight(), true);
    juce::Graphics g (image);
    c.paintEntireComponent (g, false);
    return image;
}

// Pixels of `area` close to `colour`.
int countNear (const juce::Image& image, juce::Colour colour, juce::Rectangle<int> area)
{
    constexpr int kNear = 24;
    int n = 0;
    for (int y = area.getY(); y < area.getBottom(); ++y)
        for (int x = area.getX(); x < area.getRight(); ++x)
        {
            const auto p = image.getPixelAt (x, y);
            if (std::abs (p.getRed() - colour.getRed()) + std::abs (p.getGreen() - colour.getGreen())
                    + std::abs (p.getBlue() - colour.getBlue()) <= kNear)
                ++n;
        }
    return n;
}
} // namespace

//==============================================================================
TEST_CASE ("the time axis is 1, 2, 5, 10, 20, 50 or 100 s")
{
    CHECK (windowSecondsFor (0.3, false) == 1.0);
    CHECK (windowSecondsFor (0.96, false) == 1.0);
    CHECK (windowSecondsFor (1.0, false) == 2.0); // the end keeps 4 % of room
    CHECK (windowSecondsFor (8.1, false) == 10.0);
    CHECK (windowSecondsFor (30.0, false) == 50.0);
    CHECK (windowSecondsFor (65.0, false) == 100.0);
    CHECK (windowSecondsFor (200.0, false) == 100.0);
    CHECK (windowSecondsFor (3.0, true) == kEndlessWindowSeconds);
}

TEST_CASE ("time maps to a square root axis across the plot")
{
    CHECK (xForSeconds (0.0, 10.0) == Approx (curve::kPlotLeft));
    CHECK (xForSeconds (10.0, 10.0) == Approx (curve::kPlotRight));
    CHECK (xForSeconds (2.5, 10.0) == Approx (500.0f));
    CHECK (xForSeconds (-1.0, 10.0) == Approx (curve::kPlotLeft));
    CHECK (xForSeconds (99.0, 10.0) == Approx (curve::kPlotRight));
}

TEST_CASE ("ticks start at 0, end at the window and keep their distance")
{
    for (const double window : { 1.0, 2.0, 5.0, 10.0, 20.0, 50.0, 100.0 })
    {
        INFO ("window " << window);
        const auto ticks = ticksFor (window);
        REQUIRE (ticks.size() >= 3);
        CHECK (ticks.front().label == "0");
        CHECK (ticks.front().x == Approx (curve::kPlotLeft));
        CHECK (ticks.front().anchor == juce::Justification::left);
        CHECK (ticks.back().x == Approx (curve::kPlotRight));
        CHECK (ticks.back().anchor == juce::Justification::right);
        CHECK (ticks.back().label == juce::String (juce::roundToInt (window)) + " s");
        for (std::size_t i = 2; i < ticks.size(); ++i)
            CHECK (ticks[i].x - ticks[i - 1].x > curve::kTickMinGap);
    }
    const auto ticks = ticksFor (1.0);
    CHECK (std::any_of (ticks.begin(), ticks.end(), [] (const Tick& t) { return t.label == "250 ms"; }));
}

TEST_CASE ("the end label says what ends the curve")
{
    ResponseData d;
    d.endSeconds = 8.12;
    CHECK (endLabel (d) == juce::String::fromUTF8 ("\xe2\x88\x92" "60 dB at 8.1 s"));
    d.end = EndKind::stopsAt;
    CHECK (endLabel (d) == "Stops at 8.1 s");
    d.end = EndKind::frozen;
    CHECK (endLabel (d) == "Frozen");
    d.end = EndKind::infinite;
    CHECK (endLabel (d) == juce::String::fromUTF8 ("\xe2\x88\x9e"));
}

TEST_CASE ("Mix sets the opacity of both traces, Freeze dims the dry one")
{
    CHECK (wetOpacity (with ({ { Param::mix, 0.0 } }).values) == Approx (0.45f));
    CHECK (wetOpacity (with ({ { Param::mix, 50.0 } }).values) == Approx (1.0f));
    CHECK (wetOpacity (with ({ { Param::mix, 100.0 } }).values) == Approx (1.0f));
    CHECK (dryOpacity (with ({ { Param::mix, 0.0 } }).values) == Approx (1.0f));
    CHECK (dryOpacity (with ({ { Param::mix, 75.0 } }).values) == Approx (0.625f));
    CHECK (dryOpacity (with ({ { Param::mix, 100.0 } }).values) == Approx (0.25f));
    CHECK (dryOpacity (with ({ { Param::mix, 0.0 }, { Param::freeze, 1.0 } }).values) == Approx (0.25f));
}

TEST_CASE ("only what moves the curve asks for a new one")
{
    const ResponseRequest base;
    using P = Param;
    for (const auto& same : { with ({ { P::mix, 80.0 } }), with ({ { P::output, -6.0 } }), with ({ { P::width, 0.0 } }),
                              with ({ { P::modDepth, 40.0 } }), with ({ { P::modRate, 5.0 } }), with ({ { P::lowCut, 500.0 } }),
                              with ({ { P::highCut, 3000.0 } }), with ({ { P::lowDecay, 20.0 } }), with ({ { P::highDecay, 100.0 } }),
                              with ({ { P::bypass, 1.0 } }), with ({ { P::shape, 1.5 } }), with ({}, 90.0) })
        CHECK (sameCurve (base, same));
    for (const auto& other : { with ({ { P::preDelay, 41.0 } }), with ({ { P::shape, 30.0 } }), with ({ { P::size, 330.0 } }),
                               with ({ { P::spread, 0.0 } }), with ({ { P::density, 10.0 } }), with ({ { P::decay, 9.0 } }),
                               with ({ { P::freeze, 1.0 } }), with ({ { P::sizeSync, 9.0 } }) })
        CHECK_FALSE (sameCurve (base, other));

    CHECK_FALSE (sameCurve (with ({ { P::sizeSync, 9.0 } }, 120.0), with ({ { P::sizeSync, 9.0 } }, 90.0)));
    CHECK (sameCurve (with ({ { P::decay, 59.6 } }), with ({ { P::decay, 60.0 } })));
    CHECK (sameCurve (with ({ { P::freeze, 1.0 }, { P::decay, 8.0 } }), with ({ { P::freeze, 1.0 }, { P::decay, 30.0 } })));
    CHECK_FALSE (sameCurve (with ({ { P::freeze, 1.0 } }), with ({ { P::decay, 60.0 } })));
}

TEST_CASE ("the render stays between 900 and 9600 Hz and under 75 000 samples")
{
    for (double seconds = 0.1; seconds < 200.0; seconds *= 1.13)
    {
        const auto size = modelSizeFor (seconds);
        INFO ("seconds " << seconds << ", rate " << size.rate << ", samples " << size.samples);
        CHECK (size.rate >= kMinModelRate);
        CHECK (size.rate <= kMaxModelRate);
        CHECK (size.samples > 0);
        CHECK (size.samples <= kMaxModelSamples);
    }
    CHECK (modelSizeFor (1.0).rate == kMaxModelRate);
    CHECK (modelSizeFor (80.0).samples >= static_cast<int> (79.0 * kMinModelRate));
    CHECK (modelSizeFor (20.0, kMaxSwellModelSamples).samples == kMaxSwellModelSamples);
    CHECK (modelSizeFor (80.0, kMaxSwellModelSamples).rate == kMinModelRate); // never slower, nor cut short
    CHECK (modelSizeFor (80.0, kMaxSwellModelSamples).samples == 72000);
}

TEST_CASE ("the default curve: 10 s axis, -60 dB at 8.1 s")
{
    const auto d = computeResponse ({});
    CHECK (d.end == EndKind::decayMark);
    CHECK (d.windowSeconds == 10.0);
    CHECK (d.endSeconds == Approx (8.1).margin (0.05));
    CHECK (maxBar (d, 0, kBarCount) == Approx (1.0f));
    for (const float b : d.bars)
    {
        CHECK (b >= 0.0f);
        CHECK (b <= 1.0f);
    }
    CHECK (maxBar (d, 0, barAt (0.04, d.windowSeconds)) == 0.0f); // nothing before the pre-delay
    CHECK (maxBar (d, barAt (1.0, 10.0), barAt (1.2, 10.0)) > maxBar (d, barAt (6.0, 10.0), barAt (6.2, 10.0)));
}

TEST_CASE ("the -60 dB mark is within 5 % of the measured duration on 19 settings")
{
    const auto settings = nineteenSettings();
    REQUIRE (settings.size() == 19);
    for (const auto& c : settings)
    {
        const auto d = computeResponse (c.request);
        const double reference = measuredSeconds (c.request, c.renderSeconds);
        const double error = d.endSeconds / reference - 1.0;
        INFO (c.name << ": mark " << d.endSeconds << " s, measured " << reference << " s, error " << 100.0 * error << " %");
        CHECK (std::abs (error) <= kDecayMarkTolerance);
        CHECK (d.windowSeconds >= d.endSeconds);
    }
}

TEST_CASE ("tone, width, Depth, Mix and Output leave the curve as it is")
{
    const auto base = computeResponse ({});
    const auto other = computeResponse (with ({ { Param::lowDecay, 10.0 }, { Param::highDecay, 10.0 }, { Param::lowCut, 900.0 },
                                               { Param::highCut, 1500.0 }, { Param::width, 0.0 }, { Param::modDepth, 50.0 },
                                               { Param::mix, 0.0 }, { Param::output, -24.0 }, { Param::bypass, 1.0 } }));
    CHECK (base.bars == other.bars);
    CHECK (base.endSeconds == other.endSeconds);
}

TEST_CASE ("synced times follow the tempo")
{
    const auto firstBar = [] (const ResponseData& d)
    {
        for (int i = 0; i < kBarCount; ++i)
            if (d.bars[static_cast<std::size_t> (i)] > 0.0f)
                return i;
        return kBarCount;
    };
    // Pre-delay 1/4: 500 ms at 120 BPM, 1 s at 60.
    const auto fast = computeResponse (with ({ { Param::preDelaySync, 9.0 } }, 120.0));
    const auto slow = computeResponse (with ({ { Param::preDelaySync, 9.0 } }, 60.0));
    CHECK (firstBar (fast) >= barAt (0.5, fast.windowSeconds));
    CHECK (firstBar (slow) >= barAt (1.0, slow.windowSeconds));
    CHECK (slow.endSeconds - fast.endSeconds == Approx (0.5).margin (0.05));
}

TEST_CASE ("both bar measures draw the response, so the choice is one switch")
{
    for (const auto measure : { BarMeasure::peak, BarMeasure::energy })
    {
        const auto d = computeResponse ({}, measure);
        CHECK (maxBar (d, 0, kBarCount) == Approx (1.0f));
        CHECK (maxBar (d, 0, barAt (0.04, d.windowSeconds) - 2) == 0.0f);
    }
    CHECK (computeResponse ({}, BarMeasure::peak).bars != computeResponse ({}, BarMeasure::energy).bars);
    CHECK (computeResponse ({}).bars == computeResponse ({}, kBarMeasure).bars);
}

//==============================================================================
TEST_CASE ("Freeze and infinite Decay are endless, over 20 s")
{
    const auto infinite = computeResponse (with ({ { Param::decay, 60.0 } }));
    const auto frozen = computeResponse (with ({ { Param::freeze, 1.0 }, { Param::decay, 1.0 } }));
    CHECK (infinite.end == EndKind::infinite);
    CHECK (frozen.end == EndKind::frozen);
    for (const auto& d : { infinite, frozen })
    {
        CHECK (isEndless (d.end));
        CHECK (d.windowSeconds == kEndlessWindowSeconds);
        CHECK (d.endSeconds == kEndlessWindowSeconds);
        CHECK (maxBar (d, kBarCount - 10, kBarCount) > 0.5f); // still there at the right edge
    }
}

TEST_CASE ("with Shape -100 an infinite Decay stops, and says so in blue")
{
    const auto d = computeResponse (with ({ { Param::shape, -100.0 }, { Param::decay, 60.0 } }));
    CHECK (d.end == EndKind::stopsAt);
    CHECK_FALSE (isEndless (d.end));
    CHECK (d.endSeconds == Approx (4.04).margin (0.15)); // pre-delay and a 4 s swell
    CHECK (d.windowSeconds == 5.0);
    CHECK (maxBar (d, barAt (4.6, 5.0), kBarCount) == 0.0f);

    CHECK (computeResponse (with ({ { Param::shape, -100.0 }, { Param::decay, 3.0 } })).end == EndKind::stopsAt);
    // The engine only drops the network at exactly -100 (the mockup rounds from -99).
    CHECK (computeResponse (with ({ { Param::shape, -99.0 }, { Param::decay, 60.0 } })).end == EndKind::infinite);
    CHECK (computeResponse (with ({ { Param::shape, -99.0 }, { Param::decay, 3.0 } })).end == EndKind::decayMark);
}

TEST_CASE ("Freeze holds even a reverse shape")
{
    const auto d = computeResponse (with ({ { Param::shape, -100.0 }, { Param::freeze, 1.0 } }));
    CHECK (d.end == EndKind::frozen);
    CHECK (maxBar (d, kBarCount - 10, kBarCount) > 0.5f);
}

//==============================================================================
TEST_CASE ("each control with a zone lights its part of the axis")
{
    const ResponseRequest request;
    ResponseData data;
    data.windowSeconds = 10.0;
    data.endSeconds = 8.1;

    const auto zone = [&] (Param p, const ResponseRequest& r) { const auto z = zoneFor (p, r, data); REQUIRE (z.has_value()); return *z; };
    const auto check = [] (const Zone& z, double from, double to, const char* label)
    {
        CHECK (z.fromSeconds == Approx (from).margin (1.0e-4));
        CHECK (z.toSeconds == Approx (to).margin (1.0e-4));
        CHECK (z.label == juce::String::fromUTF8 (label));
    };
    const double shortest = 0.320 * std::exp (-0.62 * std::log (12.0));

    check (zone (Param::preDelay, request), 0.0, 0.04, "Pre-delay 40 ms");
    check (zone (Param::preDelaySync, request), 0.0, 0.04, "Pre-delay 40 ms");
    check (zone (Param::shape, request), 0.04, 0.09, "Starts at once");
    check (zone (Param::shape, with ({ { Param::shape, 50.0 } })), 0.04, 4.04, "Swell 4.0 s");
    check (zone (Param::shape, with ({ { Param::shape, -50.0 }, { Param::decay, 1.5 } })), 0.04, 1.54, "Swell 1.5 s");
    check (zone (Param::size, request), 0.04, 0.36, "Longest echo 320 ms");
    check (zone (Param::sizeSync, with ({ { Param::sizeSync, 9.0 } })), 0.04, 0.54, "Longest echo 500 ms");
    check (zone (Param::spread, request), 0.04 + shortest, 0.36, "First echoes, 69 ms to 320 ms");
    check (zone (Param::spread, with ({ { Param::spread, 0.0 } })), 0.36, 0.36, "All echoes land together");
    check (zone (Param::density, request), 0.04, 1.32, "Echo build-up");
    check (zone (Param::density, with ({ { Param::size, 2000.0 }, { Param::preDelay, 2000.0 } })), 2.0, 10.0, "Echo build-up");
    check (zone (Param::decay, request), 0.04, 8.1, "Tail 8.0 s");
    check (zone (Param::decay, with ({ { Param::shape, 50.0 } })), 4.04, 8.1, "Tail 8.0 s");
    check (zone (Param::freeze, request), 0.0, 10.0, "Holds the current tail");

    data.end = EndKind::infinite;
    data.windowSeconds = 20.0;
    check (zone (Param::decay, with ({ { Param::decay, 60.0 } })), 0.04, 20.0, "Never ends");
    data.end = EndKind::frozen;
    check (zone (Param::decay, with ({ { Param::freeze, 1.0 } })), 0.04, 20.0, "Never ends");
    check (zone (Param::freeze, with ({ { Param::freeze, 1.0 } })), 0.0, 20.0, "Tail held, input closed");

    // Infinity belongs to the Decay knob alone when the sound stops (plan J3, C3).
    data.end = EndKind::stopsAt;
    CHECK_FALSE (zoneFor (Param::decay, with ({ { Param::shape, -100.0 }, { Param::decay, 60.0 } }), data).has_value());

    for (const auto p : { Param::modRate, Param::modDepth, Param::lowDecay, Param::highDecay, Param::lowCut,
                          Param::highCut, Param::width, Param::mix, Param::output, Param::bypass })
        CHECK_FALSE (zoneFor (p, request, data).has_value());
}

//==============================================================================
TEST_CASE ("the worker delivers on the message thread, computed elsewhere, the latest request last")
{
    std::vector<ResponseData> results;
    const auto messageThread = std::this_thread::get_id();
    std::vector<std::thread::id> renderThreads;
    ResponseWorker worker ([&] (const ResponseRequest& r)
    {
        renderThreads.push_back (std::this_thread::get_id());
        return computeResponse (r);
    });
    worker.onResult = [&] (const ResponseData& d)
    {
        CHECK (std::this_thread::get_id() == messageThread);
        results.push_back (d);
    };
    CHECK (worker.waitUntilIdle (0));

    for (int i = 0; i < 20; ++i)
        worker.request (with ({ { Param::decay, 1.0 + i } }));
    CHECK (results.empty()); // request() returns at once and calls nothing back
    REQUIRE (worker.waitUntilIdle (kTimeoutMs));
    REQUIRE_FALSE (renderThreads.empty());
    for (const auto& id : renderThreads)
        CHECK (id != messageThread);
    worker.deliverPending();
    REQUIRE (results.size() == 1);
    const auto expected = computeResponse (with ({ { Param::decay, 20.0 } }));
    CHECK (results.back().bars == expected.bars);
    CHECK (results.back().endSeconds == expected.endSeconds);
}

TEST_CASE ("a destroyed worker calls nothing back")
{
    int calls = 0;
    {
        ResponseWorker worker;
        worker.onResult = [&] (const ResponseData&) { ++calls; };
        worker.request (with ({ { Param::decay, 59.0 } }));
        REQUIRE (worker.waitUntilIdle (kTimeoutMs)); // a delivery is queued
    }
    // A sentinel after the delivery proves the queue was actually processed.
    const auto drained = std::make_shared<bool> (false);
    REQUIRE (juce::MessageManager::callAsync ([drained] { *drained = true; }));
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    REQUIRE (*drained);
    CHECK (calls == 0);
}

//==============================================================================
TEST_CASE ("the view asks for a curve only when it changes")
{
    Fixture f;
    ResponseView view (f.context);
    view.setBounds (layout::kCurve);
    view.refresh();
    REQUIRE (view.requestCount() == 1);
    view.refresh();
    f.parameters.write (Param::mix, 90.0);
    view.refresh();
    CHECK (view.requestCount() == 1);
    f.parameters.write (Param::decay, 3.0);
    view.refresh();
    CHECK (view.requestCount() == 2);
    f.bpm = 90.0; // nothing is synced
    view.refresh();
    CHECK (view.requestCount() == 2);
    f.parameters.write (Param::sizeSync, 9.0);
    view.refresh();
    f.bpm = 100.0;
    view.refresh();
    CHECK (view.requestCount() == 4);
    REQUIRE (view.settle (kTimeoutMs));
    CHECK (view.data().windowSeconds == 5.0);
}

TEST_CASE ("endless states turn the curve orange, with their text")
{
    Fixture f;
    f.parameters.write (Param::mix, 100.0); // full opacity: the trace has its exact colour
    ResponseView view (f.context);
    view.setBounds (layout::kCurve);
    const juce::Rectangle<int> plot (40, 44, 900, 138), endText (860, 8, 116, 20);
    const auto shot = [&]
    {
        view.refresh();
        REQUIRE (view.settle (kTimeoutMs));
        return paint (view);
    };

    auto image = shot();
    CHECK (countNear (image, theme::kEffect, plot) > 200);
    CHECK (countNear (image, theme::kEndless, plot) == 0);
    CHECK (countNear (image, theme::kEffect, endText) > 0);
    CHECK (view.getTitle() == juce::String (strings::kCurveDescription));

    f.parameters.write (Param::freeze, 1.0);
    image = shot();
    CHECK (countNear (image, theme::kEndless, plot) > 200);
    CHECK (countNear (image, theme::kEffect, plot) == 0);
    CHECK (countNear (image, theme::kEndless, endText) > 0);
    CHECK (endLabel (view.data()) == strings::kFrozen);
    CHECK (view.getDescription() == strings::kFrozen);

    f.parameters.write (Param::freeze, 0.0);
    f.parameters.write (Param::decay, 60.0);
    image = shot();
    CHECK (countNear (image, theme::kEndless, plot) > 200);
    CHECK (view.getDescription() == juce::String::fromUTF8 (strings::kInfinity));

    f.parameters.write (Param::shape, -100.0);
    image = shot();
    CHECK (countNear (image, theme::kEndless, plot) == 0);
    CHECK (view.data().end == EndKind::stopsAt);
}

TEST_CASE ("the lit zone is painted to within 1 px")
{
    Fixture f;
    f.parameters.write (Param::preDelay, 500.0);
    ResponseView view (f.context);
    view.setBounds (layout::kCurve);
    view.refresh();
    REQUIRE (view.settle (kTimeoutMs));
    const auto dark = paint (view);
    view.setHighlight (Param::size); // from 500 to 820 ms: clear of the dry line, which covers x = 24
    const auto lit = paint (view);

    // A row of the plot above every bar but the tallest ones: what differs is the zone.
    const int y = static_cast<int> (curve::kPlotTop) + 1;
    int first = -1, last = -1;
    for (int x = 0; x < lit.getWidth(); ++x)
        if (lit.getPixelAt (x, y) != dark.getPixelAt (x, y))
        {
            if (first < 0)
                first = x;
            last = x;
        }
    CHECK (std::abs (static_cast<float> (first) - xForSeconds (0.5, view.data().windowSeconds)) <= 1.0f);
    CHECK (std::abs (static_cast<float> (last + 1) - xForSeconds (0.82, view.data().windowSeconds)) <= 1.0f);

    view.setHighlight (std::nullopt);
    const auto again = paint (view);
    CHECK (again.getPixelAt (first + 2, y) == dark.getPixelAt (first + 2, y));
}

//==============================================================================
TEST_CASE ("the help bar names the highlighted control and says what it does")
{
    HelpBar bar;
    CHECK (bar.name().isEmpty());
    CHECK (bar.help() == juce::String (strings::kDefaultHelp));
    for (std::size_t i = 0; i < kNumParams; ++i)
    {
        const auto p = static_cast<Param> (i);
        bar.setHighlight (p);
        if (p == Param::bypass) // no control in the window
        {
            CHECK (bar.name().isEmpty());
            CHECK (bar.help() == juce::String (strings::kDefaultHelp));
            continue;
        }
        CHECK (bar.name() == juce::String (strings::kParamNames[i]));
        CHECK (bar.help() == juce::String::fromUTF8 (strings::kParamHelp[i]));
        CHECK (bar.getTitle() == bar.name() + ". " + bar.help());
    }
    bar.setHighlight (std::nullopt);
    CHECK (bar.name().isEmpty());
    CHECK (bar.getTitle() == juce::String (strings::kDefaultHelp));
}

TEST_CASE ("every help sentence fits on its line, and the bar paints it")
{
    const juce::SharedResourcePointer<Fonts> fonts;
    const auto width = [] (const juce::Font& font, const juce::String& t) { return juce::GlyphArrangement::getStringWidth (font, t); };
    const float room = static_cast<float> (layout::kWidth - 2 * layout::kMargin);
    CHECK (width (fonts->regular (theme::kFontLargePx), strings::kDefaultHelp) <= room);
    HelpBar bar;
    bar.setBounds (layout::kHelpBar);
    for (std::size_t i = 0; i + 1 < kNumParams; ++i)
    {
        bar.setHighlight (static_cast<Param> (i));
        INFO (bar.name());
        CHECK (width (fonts->semiBold (theme::kFontLargePx), bar.name()) + layout::kHelpNameGap
                   + width (fonts->regular (theme::kFontLargePx), bar.help())
               <= room);
    }
    bar.setHighlight (Param::spread);
    const auto image = paint (bar);
    CHECK (image.getPixelAt (2, 2) == theme::kHelpBackground);
    CHECK (countNear (image, theme::kText, { layout::kMargin, 10, 60, 24 }) > 0);
}

//==============================================================================
// Local timing thresholds of plan J3, on a quiet machine: run with `confine_ui_tests "[timing]"`.
TEST_CASE ("timing: computation p95 <= 30 ms, request to result < 50 ms", "[.timing]")
{
    constexpr int kRuns = 40;
    constexpr double kComputeP95Ms = 30.0, kGestureMs = 50.0;
    const auto p95 = [] (std::vector<double> ms)
    {
        std::sort (ms.begin(), ms.end());
        return ms[ms.size() * 95 / 100];
    };
    ResponseWorker worker;
    bool delivered = false;
    worker.onResult = [&] (const ResponseData&) { delivered = true; };
    for (const auto& c : nineteenSettings())
    {
        std::vector<double> compute, gesture;
        for (int i = 0; i < kRuns; ++i)
        {
            auto start = juce::Time::getMillisecondCounterHiRes();
            const auto d = computeResponse (c.request);
            compute.push_back (juce::Time::getMillisecondCounterHiRes() - start);
            REQUIRE (d.windowSeconds >= 1.0);

            delivered = false;
            start = juce::Time::getMillisecondCounterHiRes();
            worker.request (c.request);
            REQUIRE (worker.waitUntilIdle (kTimeoutMs));
            worker.deliverPending();
            gesture.push_back (juce::Time::getMillisecondCounterHiRes() - start);
            REQUIRE (delivered);
        }
        WARN (c.name << ": compute p95 " << p95 (compute) << " ms, request to result p95 " << p95 (gesture) << " ms");
        CHECK (p95 (compute) <= kComputeP95Ms);
        CHECK (p95 (gesture) < kGestureMs);
    }
    // The longest ones: endless, 20 s.
    for (const auto& r : { with ({ { Param::freeze, 1.0 } }), with ({ { Param::decay, 60.0 }, { Param::shape, 50.0 } }) })
    {
        std::vector<double> compute;
        for (int i = 0; i < kRuns; ++i)
        {
            const auto start = juce::Time::getMillisecondCounterHiRes();
            const auto d = computeResponse (r);
            compute.push_back (juce::Time::getMillisecondCounterHiRes() - start);
            REQUIRE (d.windowSeconds >= 1.0);
        }
        WARN ("endless: compute p95 " << p95 (compute) << " ms");
        CHECK (p95 (compute) <= kComputeP95Ms);
    }
}

TEST_CASE ("response: the bars are drawn from energy (chosen on the mockup, variant 3B)")
{
    CHECK (kBarMeasure == BarMeasure::energy);
}
