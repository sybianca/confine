// SPDX-License-Identifier: AGPL-3.0-only
// Tempo sync (ADR 0015): the duration of a note value at a given tempo. Pure functions, no state.
#pragma once

#include <algorithm>
#include <cmath>

namespace confine::tempo
{

inline constexpr double kDefaultBpm = 120.0; // when the host gives no tempo
// A change of tempo smaller than this is ignored: each one crossfades the synced lines, which wears
// down an endless tail.
inline constexpr double kIgnoredBpmRatio = 0.001;
inline constexpr double kMinBpm = 1.0, kMaxBpm = 10000.0; // keeps the halving and doubling short
inline constexpr double kBeatMsAtOneBpm = 60000.0; // a quarter note
inline constexpr double kShortestNoteBeats = 0.0625; // 1/64
inline constexpr double kDotted = 1.5;
inline constexpr double kToleranceMs = 0.01; // under one sample: a tempo of 119.99999 is 120

struct Duration
{
    double ms;
    int halvings; // times the note was halved to fit; negative: times it was doubled
};

inline double sanitiseBpm (double bpm) noexcept
{
    return std::isfinite (bpm) && bpm > 0.0 ? std::clamp (bpm, kMinBpm, kMaxBpm) : kDefaultBpm;
}

// `note` is the index of a sync choice, 1 (1/64) to 14 (dotted 1/1): each value, then dotted.
// Halved while longer than maxMs, doubled while shorter than minMs (0: no minimum).
inline Duration noteDuration (int note, double bpm, double minMs, double maxMs) noexcept
{
    const double beats = std::ldexp (kShortestNoteBeats, (note - 1) / 2) * ((note - 1) % 2 == 1 ? kDotted : 1.0);
    double ms = beats * kBeatMsAtOneBpm / sanitiseBpm (bpm);
    int halvings = 0;
    while (ms > maxMs + kToleranceMs)
    {
        ms *= 0.5;
        ++halvings;
    }
    while (ms < minMs - kToleranceMs)
    {
        ms *= 2.0;
        --halvings;
    }
    return { std::clamp (ms, minMs, maxMs), halvings };
}

} // namespace confine::tempo
