// SPDX-License-Identifier: AGPL-3.0-only
#include "Accessibility.h"

#include "Engine.h"
#include "ControlGesture.h"
#include "Strings.h"
#include "Tempo.h"
#include "ValueEntry.h"

namespace confine::ui
{
namespace
{
constexpr double kShortfallShownCents = 1.0; // Depth: below this, only the set value is given
constexpr const char* kSyncedSpoken = ", "; // spoken as a pause: "1/4, 500 ms"

bool isSyncedNow (Param p, const ParameterValues& values) noexcept
{
    if (p == Param::preDelay)
        return values[indexOf (Param::preDelaySync)] >= 0.5;
    return p == Param::size && values[indexOf (Param::sizeSync)] >= 0.5;
}

juce::String valueString (Param p, double value)
{
    return juce::String::fromUTF8 (params::toText (infoOf (p), value).c_str());
}

class KnobValue final : public juce::AccessibilityValueInterface
{
public:
    KnobValue (Param p, ParameterSet& s, const std::atomic<double>& bpm, std::function<void (double)> set)
        : param_ (p), parameters_ (s), bpm_ (bpm), set_ (std::move (set))
    {
    }

    bool isReadOnly() const override { return false; }
    double getCurrentValue() const override { return ControlGesture::positionOf (parameters_, param_); }
    juce::String getCurrentValueAsString() const override
    {
        return spokenValue (param_, parameters_.read(), bpm_.load (std::memory_order_relaxed));
    }

    void setValue (double position) override
    {
        if (set_)
            set_ (position);
    }

    // Text is read as in the value field of the knob.
    void setValueAsString (const juce::String& text) override
    {
        const auto values = parameters_.read();
        const auto writes = parseEntry (param_, text, values, bpm_.load (std::memory_order_relaxed));
        if (! writes)
            return;
        for (const auto& w : *writes)
        {
            if (w.param == param_)
                setValue (params::toNormalized (infoOf (param_), w.value));
            else if (isSyncedNow (param_, values) && w.value >= 1.0) // the dial counts notes
                setValue ((w.value - 1.0) / (ControlGesture::kNotes - 1));
        }
    }

    AccessibleValueRange getRange() const override
    {
        const double interval = isSyncedNow (param_, parameters_.read()) ? 1.0 / (ControlGesture::kNotes - 1)
                                                                         : ControlGesture::kStep;
        return { { 0.0, 1.0 }, interval };
    }

private:
    Param param_;
    ParameterSet& parameters_;
    const std::atomic<double>& bpm_;
    std::function<void (double)> set_;
};

class KnobHandler final : public juce::AccessibilityHandler
{
public:
    KnobHandler (juce::Component& c, juce::String name, std::unique_ptr<juce::AccessibilityValueInterface> value,
                 std::function<void()> toggle)
        : AccessibilityHandler (c, juce::AccessibilityRole::slider, actionsFor (std::move (toggle)), { std::move (value) }),
          name_ (std::move (name))
    {
    }

    juce::String getTitle() const override { return name_; }

private:
    static juce::AccessibilityActions actionsFor (std::function<void()> toggle)
    {
        juce::AccessibilityActions actions;
        if (toggle != nullptr)
            actions.addAction (juce::AccessibilityActionType::toggle, std::move (toggle));
        return actions;
    }

    juce::String name_;
};

class ToggleHandler final : public juce::AccessibilityHandler
{
public:
    ToggleHandler (juce::Component& c, juce::String name, std::function<bool()> isOn, const std::function<void()>& toggle)
        : AccessibilityHandler (c, juce::AccessibilityRole::toggleButton,
                                juce::AccessibilityActions()
                                    .addAction (juce::AccessibilityActionType::press, toggle)
                                    .addAction (juce::AccessibilityActionType::toggle, toggle)),
          name_ (std::move (name)),
          isOn_ (std::move (isOn))
    {
    }

    juce::String getTitle() const override { return name_; }

    juce::AccessibleState getCurrentState() const override
    {
        const auto state = AccessibilityHandler::getCurrentState().withCheckable();
        return isOn_ && isOn_() ? state.withChecked() : state;
    }

private:
    juce::String name_;
    std::function<bool()> isOn_;
};

class TextValue final : public juce::AccessibilityTextValueInterface
{
public:
    explicit TextValue (std::function<juce::String()> current) : current_ (std::move (current)) {}
    bool isReadOnly() const override { return true; }
    juce::String getCurrentValueAsString() const override { return current_(); }
    void setValueAsString (const juce::String&) override {}

private:
    std::function<juce::String()> current_;
};

class ChoiceHandler final : public juce::AccessibilityHandler
{
public:
    ChoiceHandler (juce::Component& c, juce::String name, std::function<juce::String()> current, std::function<void()> next)
        : AccessibilityHandler (c, juce::AccessibilityRole::button,
                                juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, std::move (next)),
                                { std::make_unique<TextValue> (std::move (current)) }),
          name_ (std::move (name))
    {
    }

    juce::String getTitle() const override { return name_; }

private:
    juce::String name_;
};

class ReadoutHandler final : public juce::AccessibilityHandler
{
public:
    ReadoutHandler (juce::Component& c, juce::String name, std::function<juce::String()> current)
        : AccessibilityHandler (c, juce::AccessibilityRole::label, {}, { std::make_unique<TextValue> (std::move (current)) }),
          name_ (std::move (name))
    {
    }

    juce::String getTitle() const override { return name_; }

private:
    juce::String name_;
};
} // namespace

int focusOrderOf (Param param) noexcept
{
    switch (param)
    {
        case Param::preDelay:     return focus::preDelay;
        case Param::preDelaySync: return focus::preDelaySync;
        case Param::shape:        return focus::shape;
        case Param::size:         return focus::size;
        case Param::sizeSync:     return focus::sizeSync;
        case Param::spread:       return focus::spread;
        case Param::density:      return focus::density;
        case Param::decay:        return focus::decay;
        case Param::freeze:       return focus::freeze;
        case Param::modRate:      return focus::rate;
        case Param::modDepth:     return focus::depth;
        case Param::lowDecay:     return focus::lowDecay;
        case Param::highDecay:    return focus::highDecay;
        case Param::lowCut:       return focus::lowCut;
        case Param::highCut:      return focus::highCut;
        case Param::width:        return focus::width;
        case Param::mix:          return focus::mix;
        case Param::output:       return focus::output;
        case Param::swirl:        return focus::swirl;
        case Param::shimmer:      return focus::shimmer;
        case Param::heat:         return focus::heat;
        case Param::sweep:        return focus::sweep;
        case Param::sweepRate:    return focus::sweepRate;
        case Param::sweepRes:     return focus::resonance;
        case Param::duck:         return focus::duck;
        case Param::duckDry:      return focus::duckDry;
        case Param::duckSource:   return focus::duckSource;
        case Param::duckThreshold: return focus::duckThreshold;
        case Param::duckRelease:  return focus::duckRelease;
        case Param::bypass:       break;
    }
    return 0;
}

std::optional<double> shortfallDepth (const ParameterValues& values, double bpm)
{
    const auto value = [&values] (Param p) { return values[indexOf (p)]; };
    const auto size = Engine::sizeDuration (value (Param::size), value (Param::sizeSync), bpm);
    const double set = value (Param::modDepth);
    const double obtained = Engine::achievedDepthCents (set, value (Param::modRate), size.ms, value (Param::spread));
    if (set - obtained < kShortfallShownCents)
        return std::nullopt;
    return obtained;
}

juce::String spokenValue (Param param, const ParameterValues& values, double bpm)
{
    if (param == Param::modDepth)
        if (const auto obtained = shortfallDepth (values, bpm))
            return juce::String::fromUTF8 (strings::kDepthSpoken)
                .replace ("{0}", juce::String (juce::roundToInt (values[indexOf (param)])))
                .replace ("{1}", juce::String (juce::roundToInt (*obtained)));

    if (! isSyncedNow (param, values))
        return valueString (param, values[indexOf (param)]);

    const auto sync = param == Param::preDelay ? Param::preDelaySync : Param::sizeSync;
    const int note = juce::roundToInt (values[indexOf (sync)]);
    const auto& time = infoOf (param);
    return valueString (sync, note) + kSyncedSpoken
         + valueString (param, tempo::noteDuration (note, bpm, time.min, time.max).ms);
}

std::unique_ptr<juce::AccessibilityHandler> makeKnobHandler (juce::Component& component, Param param,
                                                             ParameterSet& parameters,
                                                             const std::atomic<double>& bpm,
                                                             std::function<void (double)> set,
                                                             std::function<void()> toggle)
{
    return std::make_unique<KnobHandler> (
        component, juce::String::fromUTF8 (strings::kParamNames[indexOf (param)]),
        std::make_unique<KnobValue> (param, parameters, bpm, std::move (set)), std::move (toggle));
}

std::unique_ptr<juce::AccessibilityHandler> makeChoiceHandler (juce::Component& c, const juce::String& name,
                                                               std::function<juce::String()> current,
                                                               std::function<void()> next)
{
    return std::make_unique<ChoiceHandler> (c, name, std::move (current), std::move (next));
}

std::unique_ptr<juce::AccessibilityHandler> makeReadoutHandler (juce::Component& c, const juce::String& name,
                                                                std::function<juce::String()> current)
{
    return std::make_unique<ReadoutHandler> (c, name, std::move (current));
}

std::unique_ptr<juce::AccessibilityHandler> makeToggleHandler (juce::Component& component, const juce::String& name,
                                                               std::function<bool()> isOn,
                                                               std::function<void()> toggle)
{
    return std::make_unique<ToggleHandler> (component, name, std::move (isOn), toggle);
}

} // namespace confine::ui
