// SPDX-License-Identifier: AGPL-3.0-only
// Screen readers and keyboard order (CONF-38): every control exposes name, value and unit, and Tab
// follows the reading order.
#pragma once

#include <functional>
#include <memory>
#include <optional>

#include <juce_gui_basics/juce_gui_basics.h>

#include "ParameterSet.h"

namespace confine::ui
{

// Explicit focus order (juce::Component::setExplicitFocusOrder), in reading order. Each component takes
// its own constant; MainView's focus container does the rest.
namespace focus
{
enum Order : int
{
    previousPreset = 1, presetName, nextPreset, undo, redo, slotA, slotB, presetBrowser,
    preDelay, preDelaySync, shape, size, sizeSync, spread, density, decay, freeze, mix,
    rate, depth, lowDecay, highDecay, lowCut, highCut, width, output, swirl, shimmer, heat, sweep, sweepRate, resonance, duck, duckDry, duckSource, duckThreshold, duckRelease, resizeHandle
};
} // namespace focus

// Order of the control of `param`; 0 for Bypass, which has none.
int focusOrderOf (Param param) noexcept;

// The Depth really obtained, in cents, when it falls at least a cent short of the one set (SPEC rule 9).
std::optional<double> shortfallDepth (const ParameterValues&, double bpm);

// Spoken value with its unit, e.g. "8.0 s", "1/4., 500 ms".
juce::String spokenValue (Param param, const ParameterValues&, double bpm);

// For Knob::createAccessibilityHandler: a slider named after the parameter, from 0 to 1. `set` receives
// a dial position and must pass it to ControlGesture::commitPosition (for a synced time it counts notes,
// not milliseconds). The component, ParameterSet and bpm must outlive the handler.
std::unique_ptr<juce::AccessibilityHandler> makeKnobHandler (juce::Component&, Param, ParameterSet&,
                                                             const std::atomic<double>& bpm,
                                                             std::function<void (double)> set,
                                                             std::function<void()> toggle = {}); // Mix lock

// For ToggleButton and SyncButton: a toggle button with its state.
std::unique_ptr<juce::AccessibilityHandler> makeToggleHandler (juce::Component&, const juce::String& name,
                                                               std::function<bool()> isOn,
                                                               std::function<void()> toggle);

// For SourceSwitch: a button that reads its current choice and moves to the other one.
std::unique_ptr<juce::AccessibilityHandler> makeChoiceHandler (juce::Component&, const juce::String& name,
                                                               std::function<juce::String()> current,
                                                               std::function<void()> next);

// For DuckMeter: a value that is only read.
std::unique_ptr<juce::AccessibilityHandler> makeReadoutHandler (juce::Component&, const juce::String& name,
                                                                std::function<juce::String()> current);

} // namespace confine::ui
