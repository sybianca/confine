// SPDX-License-Identifier: AGPL-3.0-only
// Linear smoothing of a continuous setting.
#pragma once

namespace confine
{

// `Value` is float, or double for a ramp of many seconds, whose small steps a float would lose.
template <typename Value>
class LinearRamp
{
public:
    void reset (Value value) noexcept
    {
        value_ = target_ = value;
        left_ = 0;
    }

    void setTarget (Value target, int samples) noexcept
    {
        if (target == target_)
            return;
        target_ = target;
        left_ = samples > 0 ? samples : 1;
        step_ = (target - value_) / static_cast<Value> (left_);
    }

    Value next() noexcept
    {
        if (left_ > 0)
            value_ = --left_ == 0 ? target_ : value_ + step_;
        return value_;
    }

    bool moving() const noexcept { return left_ > 0; }
    Value value() const noexcept { return value_; }

private:
    Value value_ = 0, target_ = 0, step_ = 0;
    int left_ = 0;
};

using Ramp = LinearRamp<float>;

} // namespace confine
