// SPDX-License-Identifier: AGPL-3.0-only
// Feedback matrix of the 16-line network (SPEC.md, rule 3): four stages of 2x2 rotations.
// Orthogonal for every angle: identity at 0, fully mixing at pi/4.
#pragma once

namespace confine
{

inline constexpr int kNumLines = 16;

// Applies the matrix in place to kNumLines values. c and s are the cosine and sine of the angle.
inline void applyFeedbackMatrix (float* v, float c, float s) noexcept
{
    for (int h = 1; h < kNumLines; h *= 2)
        for (int i = 0; i < kNumLines; i += 2 * h)
            for (int j = i; j < i + h; ++j)
            {
                const float a = v[j], b = v[j + h];
                v[j] = c * a - s * b;
                v[j + h] = s * a + c * b;
            }
}

} // namespace confine
