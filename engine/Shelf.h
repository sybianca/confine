// SPDX-License-Identifier: AGPL-3.0-only
// Second-order shelving cut (SPEC.md, rule 4), in the state-variable form of Andrew Simper, which
// stays well behaved while its gain moves. Its response is that of an RBJ shelf of slope 1.
// With cutDb <= 0 it never amplifies; at 0 dB the output is the input, bit for bit.
#pragma once

#include <algorithm>
#include <cmath>

namespace confine
{

class Shelf
{
public:
    enum class Type { low, high };

    void prepare (Type type, double cornerHz, double sampleRate) noexcept
    {
        constexpr double kPi = 3.14159265358979323846;
        type_ = type;
        // Past half the sample rate the filter is unstable. Only the low rates of the response curve
        // come near it: from 44.1 kHz up the corner is the one asked for.
        constexpr double kMaxCornerShare = 0.45; // of the sample rate
        tan_ = static_cast<float> (std::tan (kPi * std::min (cornerHz, kMaxCornerShare * sampleRate) / sampleRate));
        ic1_ = ic2_ = 0.0f;
        setCut (0.0f);
    }

    // Gain of the shelf, in dB, zero or negative.
    void setCut (float cutDb) noexcept
    {
        constexpr float kDamping = 1.41421356237309504880f; // 1 / Q, Q = 1 / sqrt(2): no overshoot
        constexpr float kLn10Over40 = 0.05756462732485114f;
        const float a = std::exp (cutDb * kLn10Over40); // 10^(cutDb / 40)
        const float rootA = std::sqrt (a);
        const bool low = type_ == Type::low;
        const float g = low ? tan_ / rootA : tan_ * rootA;
        a1_ = 1.0f / (1.0f + g * (g + kDamping));
        a2_ = g * a1_;
        a3_ = g * a2_;
        m0_ = low ? 1.0f : a * a;
        m1_ = low ? kDamping * (a - 1.0f) : kDamping * (1.0f - a) * a;
        m2_ = low ? a * a - 1.0f : 1.0f - a * a;
    }

    float process (float x) noexcept
    {
        const float v3 = x - ic2_;
        const float v1 = a1_ * ic1_ + a2_ * v3;
        const float v2 = ic2_ + a2_ * ic1_ + a3_ * v3;
        ic1_ = 2.0f * v1 - ic1_;
        ic2_ = 2.0f * v2 - ic2_;
        return m0_ * x + m1_ * v1 + m2_ * v2;
    }

private:
    Type type_ = Type::low;
    float tan_ = 0.0f, ic1_ = 0.0f, ic2_ = 0.0f;
    float a1_ = 1.0f, a2_ = 0.0f, a3_ = 0.0f, m0_ = 1.0f, m1_ = 0.0f, m2_ = 0.0f;
};

} // namespace confine
