// SPDX-License-Identifier: AGPL-3.0-only
#include "ParameterSet.h"

namespace confine
{

ParameterValues defaultValues() noexcept
{
    ParameterValues v {};
    for (std::size_t i = 0; i < kNumParams; ++i)
        v[i] = params::kAll[i].def;
    return v;
}

ParameterSet::ParameterSet (juce::AudioProcessorValueTreeState& apvts)
{
    for (std::size_t i = 0; i < kNumParams; ++i)
    {
        const auto id = params::kAll[i].id;
        const juce::String name (id.data(), id.size());
        parameters_[i] = apvts.getParameter (name);
        raw_[i] = apvts.getRawParameterValue (name);
        jassert (parameters_[i] != nullptr && raw_[i] != nullptr);
    }
}

double ParameterSet::get (Param p) const noexcept
{
    return static_cast<double> (raw_[indexOf (p)]->load (std::memory_order_relaxed));
}

ParameterValues ParameterSet::read() const noexcept
{
    ParameterValues v {};
    for (std::size_t i = 0; i < kNumParams; ++i)
        v[i] = get (static_cast<Param> (i));
    return v;
}

juce::RangedAudioParameter& ParameterSet::parameter (Param p) const noexcept { return *parameters_[indexOf (p)]; }

void ParameterSet::openAction()
{
    if (openActions_++ != 0)
        return;
    written_.fill (false);
    before_ = read();
    if (listener_ != nullptr)
        listener_->gestureBegan (before_);
}

ParameterValues ParameterSet::actionResult() const noexcept
{
    // Ignore host automation on parameters this action did not write.
    auto result = before_;
    for (std::size_t i = 0; i < kNumParams; ++i)
        if (written_[i])
            result[i] = get (static_cast<Param> (i));
    return result;
}

void ParameterSet::closeAction()
{
    jassert (openActions_ > 0);
    if (--openActions_ == 0 && listener_ != nullptr)
        listener_->gestureEnded (actionResult());
}

void ParameterSet::beginGesture (Param p)
{
    openAction();
    parameter (p).beginChangeGesture();
}

void ParameterSet::set (Param p, double value)
{
    written_[indexOf (p)] = true;
    auto& target = parameter (p);
    target.setValueNotifyingHost (target.convertTo0to1 (static_cast<float> (value)));
}

void ParameterSet::endGesture (Param p)
{
    parameter (p).endChangeGesture();
    closeAction();
}

void ParameterSet::write (Param p, double value)
{
    beginGesture (p);
    set (p, value);
    endGesture (p);
}

void ParameterSet::restore (const ParameterValues& values, bool includeFreeze, const std::function<bool()>& keepGoing)
{
    for (std::size_t i = 0; i < kNumParams; ++i)
    {
        const auto p = static_cast<Param> (i);
        if (p == Param::bypass || (p == Param::freeze && ! includeFreeze))
            continue;
        auto& target = parameter (p);
        const float wanted = target.convertTo0to1 (static_cast<float> (values[i]));
        if (juce::exactlyEqual (wanted, target.getValue()))
            continue;
        if (keepGoing && ! keepGoing())
            return;
        target.beginChangeGesture();
        target.setValueNotifyingHost (wanted);
        target.endChangeGesture();
    }
}

} // namespace confine
