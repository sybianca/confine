// SPDX-License-Identifier: AGPL-3.0-only
// The one way the interface reads and writes parameters. Values are physical (ms, s, %, choice index,
// 0 or 1), in the order of params::kAll. Reads take the atomics of the APVTS. Writes are host gestures,
// reported to one listener so that history needs no help from the controls. No UndoManager and no
// attachment classes: they may post messages from the audio thread.
// Message thread only, except read() and get().
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <functional>

#include <juce_audio_processors/juce_audio_processors.h>

#include "ParamTable.h"

namespace confine
{

// Index in params::kAll.
enum class Param : std::size_t
{
    preDelay, preDelaySync, shape, size, sizeSync, spread, density, decay, freeze, modRate,
    modDepth, lowDecay, highDecay, lowCut, highCut, width, mix, output, bypass,
    swirl, sweep, sweepRate, sweepRes, heat, shimmer, duck, duckSource, duckThreshold, duckRelease, duckDry
};

inline constexpr std::size_t kNumParams = params::kAll.size();
constexpr std::size_t indexOf (Param p) noexcept { return static_cast<std::size_t> (p); }
constexpr const params::Info& infoOf (Param p) noexcept { return params::kAll[indexOf (p)]; }

static_assert (indexOf (Param::duckDry) + 1 == kNumParams);
static_assert (infoOf (Param::shimmer).id == "shimmer");
static_assert (infoOf (Param::preDelaySync).id == "pre_delay_sync");
static_assert (infoOf (Param::sizeSync).id == "size_sync");
static_assert (infoOf (Param::decay).id == "decay");
static_assert (infoOf (Param::modRate).id == "mod_rate");
static_assert (infoOf (Param::mix).id == "mix");

using ParameterValues = std::array<double, kNumParams>;

// Every parameter at the default of the table.
ParameterValues defaultValues() noexcept;

class ParameterSet
{
public:
    // Told once per user action, however many parameters or nested gestures it holds.
    struct GestureListener
    {
        virtual ~GestureListener() = default;
        virtual void gestureBegan (const ParameterValues& before) = 0;
        virtual void gestureEnded (const ParameterValues& after) = 0;
    };

    // Groups several writes (a preset load) into one user action.
    class ScopedAction
    {
    public:
        explicit ScopedAction (ParameterSet& s) : set_ (s) { set_.openAction(); }
        ~ScopedAction() { set_.closeAction(); }

    private:
        ParameterSet& set_;
        JUCE_DECLARE_NON_COPYABLE (ScopedAction)
    };

    explicit ParameterSet (juce::AudioProcessorValueTreeState&);

    double get (Param) const noexcept;
    ParameterValues read() const noexcept;
    juce::RangedAudioParameter& parameter (Param) const noexcept;

    void setListener (GestureListener* l) noexcept { listener_ = l; }

    // A drag or a wheel run: begin, set any number of times, end. Calls must pair.
    void beginGesture (Param);
    void set (Param, double value);
    void endGesture (Param);

    // Also used when undo or a slot switch ends a still-open gesture.
    ParameterValues actionResult() const noexcept;

    // A whole gesture: double-click, typed value, button.
    void write (Param, double value);

    // Undo, redo and A/B: writes what differs without telling the listener. Bypass is never restored;
    // Freeze only when `includeFreeze`.
    // Stops as soon as `keepGoing` says no: a callback of the host may have replaced the session.
    void restore (const ParameterValues&, bool includeFreeze = false, const std::function<bool()>& keepGoing = {});

private:
    void openAction();
    void closeAction();

    std::array<juce::RangedAudioParameter*, kNumParams> parameters_ {};
    std::array<std::atomic<float>*, kNumParams> raw_ {};
    GestureListener* listener_ = nullptr;
    int openActions_ = 0;
    ParameterValues before_ {};
    std::array<bool, kNumParams> written_ {};

    JUCE_DECLARE_NON_COPYABLE (ParameterSet)
};

} // namespace confine
