// SPDX-License-Identifier: AGPL-3.0-only
// The response curve as numbers (CONF-32, CONF-35): pure functions, no component. compute() runs the
// engine of engine/ on an impulse at a low sample rate (plan J3, C1); it allocates, so it belongs to
// ResponseWorker or a test, never to the audio thread.
#pragma once

#include <array>
#include <vector>

#include <juce_core/juce_core.h>

#include "ParameterSet.h"

namespace confine::ui
{

inline constexpr int kBarCount = 318;
inline constexpr double kMinModelRate = 900.0;
inline constexpr double kMaxModelRate = 9600.0;
inline constexpr int kMaxModelSamples = 75000;
// The 128 taps of a swell cost several times the network alone: fewer samples keep the time the same.
inline constexpr int kMaxSwellModelSamples = 30000;
inline constexpr double kEndlessWindowSeconds = 20.0;
inline constexpr double kCurveFloorDb = -60.0;

// What the height of a bar measures (plan J3, C4). peak: the strongest sample of the bar, which moves with
// the rate of the render (up to 9 dB on a dense tail). energy: the strongest mean power over 5 ms, which
// does not. Energy was chosen on the mockup (variant 3B).
enum class BarMeasure { peak, energy };
inline constexpr BarMeasure kBarMeasure = BarMeasure::energy;

// Rate and length of the render of `seconds` of response.
struct ModelSize
{
    double rate;
    int samples;
};
ModelSize modelSizeFor (double seconds, int maxSamples = kMaxModelSamples) noexcept;

struct ResponseRequest
{
    ParameterValues values = defaultValues();
    double bpm = 120.0;
};

// What ends the curve: the right-hand label and its colour. With infinite Decay and Shape at -100 the
// sound stops: stopsAt, blue (plan J3, C3).
enum class EndKind { decayMark, stopsAt, frozen, infinite };

struct ResponseData
{
    std::array<float, kBarCount> bars {}; // 0: floor (-60 dB), 1: peak
    double windowSeconds = 1.0;           // width of the time axis
    double endSeconds = 0.0;              // the -60 dB point measured on the curve, or where it stops
    EndKind end = EndKind::decayMark;
};

// Orange curve.
constexpr bool isEndless (EndKind k) noexcept { return k == EndKind::frozen || k == EndKind::infinite; }

// The curve shows Decay as set: tone (Low and High decay, Low and High cut), width, Depth, Mix, Output and
// Bypass are neutralised.
ResponseData computeResponse (const ResponseRequest&, BarMeasure = kBarMeasure);

// Whether two requests draw the same curve (the neutralised settings and Rate do not move it).
bool sameCurve (const ResponseRequest&, const ResponseRequest&) noexcept;

// Axis: 1, 2, 5, 10, 20, 50 or 100 s.
double windowSecondsFor (double endSeconds, bool endless) noexcept;
// Horizontal position in layout::curve coordinates: square root time, dilated at the start.
float xForSeconds (double seconds, double windowSeconds) noexcept;

struct Tick
{
    float x;
    juce::String label;
    juce::Justification::Flags anchor;
};
std::vector<Tick> ticksFor (double windowSeconds);

juce::String endLabel (const ResponseData&);

// Opacity of the two traces, from Mix.
float wetOpacity (const ParameterValues&) noexcept;
float dryOpacity (const ParameterValues&) noexcept;

} // namespace confine::ui
