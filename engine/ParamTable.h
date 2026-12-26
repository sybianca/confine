// SPDX-License-Identifier: AGPL-3.0-only
// Single source of truth for the parameters of docs/SPEC.md. No JUCE here: the plug-in wraps this
// table and confine-render reads it. Parameter ids are final (ADR 0002 for how special values are encoded).
#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace confine::params
{

inline constexpr int kVersionHint = 1;

// Special values living inside continuous ranges (ADR 0002).
inline constexpr double kDecayInfiniteFromS = 59.5;
inline constexpr double kLowCutOffBelowHz = 21.0;
inline constexpr double kHighCutOffAboveHz = 19500.0;
inline constexpr double kShapeDirectBelow = 2.0;

enum class Kind { Float, Choice, Toggle };
enum class Curve { Linear, Log, Cubic };
enum class Format { Milliseconds, Shape, Percent, Decay, Hertz, Cents, LowCut, HighCut, Decibels, Sync, Toggle, DuckSource };

struct Info
{
    std::string_view id;
    std::string_view name;
    Kind kind;
    Curve curve;
    Format format;
    double min;
    double max;
    double def;
    int since = kVersionHint; // the AU version hint: parameters added later take the next number
};

// "Off, 1/64 to 1/1, dotted": index 0 is Off.
inline constexpr std::array<std::string_view, 15> kSyncNames {
    "Off", "1/64", "1/64.", "1/32", "1/32.", "1/16", "1/16.", "1/8", "1/8.", "1/4", "1/4.", "1/2", "1/2.", "1/1", "1/1."
};

// What commands the ducking (ADR 0019): the input of the track, or the side-chain bus.
inline constexpr std::array<std::string_view, 2> kDuckSourceNames { "Input", "Sidechain" };

inline constexpr std::array<Info, 30> kAll { {
    { "pre_delay",      "Pre-delay",      Kind::Float,  Curve::Cubic,  Format::Milliseconds, 0.0,   2000.0, 40.0 },
    { "pre_delay_sync", "Pre-delay sync", Kind::Choice, Curve::Linear, Format::Sync,         0.0,   14.0,   0.0 },
    { "shape",          "Shape",          Kind::Float,  Curve::Linear, Format::Shape,        -100.0, 100.0, 0.0 },
    { "size",           "Size",           Kind::Float,  Curve::Log,    Format::Milliseconds, 10.0,  2000.0, 320.0 },
    { "size_sync",      "Size sync",      Kind::Choice, Curve::Linear, Format::Sync,         0.0,   14.0,   0.0 },
    { "spread",         "Spread",         Kind::Float,  Curve::Linear, Format::Percent,      0.0,   100.0,  62.0 },
    { "density",        "Density",        Kind::Float,  Curve::Linear, Format::Percent,      0.0,   100.0,  80.0 },
    { "decay",          "Decay",          Kind::Float,  Curve::Log,    Format::Decay,        0.2,   60.0,   8.0 },
    { "freeze",         "Freeze",         Kind::Toggle, Curve::Linear, Format::Toggle,       0.0,   1.0,    0.0 },
    { "mod_rate",       "Rate",           Kind::Float,  Curve::Log,    Format::Hertz,        0.01,  10.0,   0.3 },
    { "mod_depth",      "Depth",          Kind::Float,  Curve::Linear, Format::Cents,        0.0,   50.0,   8.0 },
    { "low_decay",      "Low decay",      Kind::Float,  Curve::Linear, Format::Percent,      10.0,  100.0,  80.0 },
    { "high_decay",     "High decay",     Kind::Float,  Curve::Linear, Format::Percent,      10.0,  100.0,  50.0 },
    { "low_cut",        "Low cut",        Kind::Float,  Curve::Log,    Format::LowCut,       20.0,  1000.0, 20.0 },
    { "high_cut",       "High cut",       Kind::Float,  Curve::Log,    Format::HighCut,      1000.0, 20000.0, 20000.0 },
    { "width",          "Width",          Kind::Float,  Curve::Linear, Format::Percent,      0.0,   200.0,  100.0 },
    { "mix",            "Mix",            Kind::Float,  Curve::Linear, Format::Percent,      0.0,   100.0,  35.0 },
    { "output",         "Output",         Kind::Float,  Curve::Linear, Format::Decibels,     -24.0, 12.0,   0.0 },
    { "bypass",         "Bypass",         Kind::Toggle, Curve::Linear, Format::Toggle,       0.0,   1.0,    0.0 },
    // Added after the first release, in order, after everything that was there (ADR 0017).
    { "swirl",          "Swirl",          Kind::Float,  Curve::Linear, Format::Percent,      0.0,   100.0,  0.0,  2 },
    { "sweep",          "Sweep",          Kind::Float,  Curve::Linear, Format::Percent,      0.0,   100.0,  0.0,  3 },
    { "sweep_rate",     "Sweep rate",     Kind::Float,  Curve::Log,    Format::Hertz,        0.01,  10.0,   0.25, 3 },
    { "sweep_res",      "Resonance",      Kind::Float,  Curve::Linear, Format::Percent,      0.0,   100.0,  70.0, 3 },
    { "heat",           "Heat",           Kind::Float,  Curve::Linear, Format::Percent,      0.0,   100.0,  0.0,  4 },
    { "shimmer",        "Shimmer",        Kind::Float,  Curve::Linear, Format::Percent,      0.0,   100.0,  0.0,  5 },
    { "duck",           "Duck effect",    Kind::Float,  Curve::Linear, Format::Percent,      0.0,   100.0,  0.0,  6 },
    { "duck_source",    "Duck source",    Kind::Choice, Curve::Linear, Format::DuckSource,   0.0,   1.0,    0.0,  6 },
    { "duck_threshold", "Threshold",      Kind::Float,  Curve::Linear, Format::Decibels,     -60.0, 0.0,    -18.0, 6 },
    { "duck_release",   "Release",        Kind::Float,  Curve::Log,    Format::Milliseconds, 10.0,  1000.0, 150.0, 6 },
    { "duck_dry",       "Duck dry",       Kind::Float,  Curve::Linear, Format::Percent,      0.0,   100.0,  0.0,  6 },
} };

const Info* find (std::string_view id);

double toNormalized (const Info&, double value);
double fromNormalized (const Info&, double normalized);

// Display text, as in docs/ui/mockup.html.
std::string toText (const Info&, double value);

// Parses user input (unit optional, comma or point). Returns nullopt when the text means nothing.
std::optional<double> fromText (const Info&, std::string_view text);

} // namespace confine::params
