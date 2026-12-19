// SPDX-License-Identifier: AGPL-3.0-only
// Linear smoothing of a continuous setting.
#pragma once

namespace confine
{

class Ramp
{
public:
    void reset (float value) noexcept
    {
        value_ = target_ = value;
        left_ = 0;
    }

    void setTarget (float target, int samples) noexcept
    {
        if (target == target_)
            return;
        target_ = target;
        left_ = samples > 0 ? samples : 1;
        step_ = (target - value_) / static_cast<float> (left_);
    }

    float next() noexcept
    {
        if (left_ > 0)
            value_ = --left_ == 0 ? target_ : value_ + step_;
        return value_;
    }

    bool moving() const noexcept { return left_ > 0; }
    float value() const noexcept { return value_; }

private:
    float value_ = 0.0f, target_ = 0.0f, step_ = 0.0f;
    int left_ = 0;
};

} // namespace confine
