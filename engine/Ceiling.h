// SPDX-License-Identifier: AGPL-3.0-only
// What bounds the level when the loop no longer loses anything (SPEC.md rule 7, ADR 0013): a soft clip
// in each line, a guard on the effect, and a high-pass that keeps a constant input out of the loop.
#pragma once

#include <cmath>

namespace confine
{

// Untouched up to `knee`, then bent towards `ceiling`, which it never passes.
inline float softClip (float x, float knee, float ceiling) noexcept
{
    const float level = std::abs (x);
    if (level <= knee)
        return x;
    const float room = ceiling - knee;
    return std::copysign (knee + room * std::tanh ((level - knee) / room), x);
}

// In each line of the loop.
inline constexpr float kLineKnee = 0.5f;
inline constexpr float kLineCeiling = 1.0f;

// On the effect, after Width: intact under +3 dBFS, never past +6 dBFS.
inline constexpr float kGuardKnee = 1.41253754f;
inline constexpr float kGuardCeiling = 1.99526231f;

// First-order high-pass: y = x - previous x + pole * previous y.
class DcBlocker
{
public:
    void prepare (double sampleRate, double cornerHz) noexcept
    {
        constexpr double kTwoPi = 6.28318530717958647692;
        pole_ = static_cast<float> (std::exp (-kTwoPi * cornerHz / sampleRate));
        input_ = output_ = 0.0f;
    }

    float process (float x) noexcept
    {
        output_ = x - input_ + pole_ * output_;
        input_ = x;
        return output_;
    }

private:
    float pole_ = 0.0f, input_ = 0.0f, output_ = 0.0f;
};

} // namespace confine
