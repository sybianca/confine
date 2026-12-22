// SPDX-License-Identifier: AGPL-3.0-only
// Pre-delay of the effect input (ADR 0007): a stereo ring buffer. A new time is crossfaded between
// two read heads, so the pitch never glides.
// prepare() allocates; everything else is safe on the audio thread.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace confine
{

class PreDelay
{
public:
    // Reserves memory for `maxMs` and starts from silence with `ms` already in place.
    void prepare (double sampleRate, double maxMs, double ms)
    {
        sampleRate_ = sampleRate;
        capacity_ = samplesFor (maxMs) + 1;
        left_.assign (static_cast<std::size_t> (capacity_), 0.0f);
        right_.assign (static_cast<std::size_t> (capacity_), 0.0f);
        fadeLength_ = std::max (1, samplesFor (kFadeMs));
        write_ = 0;
        fadePosition_ = 0;
        fading_ = false;
        current_ = next_ = wanted_ = std::clamp (samplesFor (ms), 0, capacity_ - 1);
    }

    // New target time. A change that arrives during a fade waits for it to finish.
    void setDelayMs (double ms) noexcept { wanted_ = std::clamp (samplesFor (ms), 0, capacity_ - 1); }

    // Replaces one stereo sample with the delayed one.
    void process (float& left, float& right) noexcept
    {
        left_[static_cast<std::size_t> (write_)] = left;
        right_[static_cast<std::size_t> (write_)] = right;

        if (! fading_ && wanted_ != current_)
        {
            next_ = wanted_;
            fadePosition_ = 0;
            fading_ = true;
        }

        const auto from = indexFor (current_);
        left = left_[from];
        right = right_[from];
        if (fading_)
        {
            const float mix = static_cast<float> (++fadePosition_) / static_cast<float> (fadeLength_);
            const auto to = indexFor (next_);
            left += mix * (left_[to] - left);
            right += mix * (right_[to] - right);
            if (fadePosition_ >= fadeLength_)
            {
                current_ = next_;
                fading_ = false;
            }
        }

        if (++write_ == capacity_)
            write_ = 0;
    }

private:
    static constexpr double kFadeMs = 50.0; // same as a Size or Spread change (SPEC.md rule 8)

    int samplesFor (double ms) const noexcept { return static_cast<int> (std::lround (ms * sampleRate_ / 1000.0)); }

    std::size_t indexFor (int delay) const noexcept
    {
        const int index = write_ - delay;
        return static_cast<std::size_t> (index < 0 ? index + capacity_ : index);
    }

    std::vector<float> left_, right_;
    double sampleRate_ = 48000.0;
    int capacity_ = 1;
    int write_ = 0;
    int current_ = 0, next_ = 0, wanted_ = 0;
    int fadeLength_ = 1;
    int fadePosition_ = 0;
    bool fading_ = false;
};

} // namespace confine
