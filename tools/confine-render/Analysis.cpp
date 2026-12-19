// SPDX-License-Identifier: AGPL-3.0-only
#include "Analysis.h"

#include <algorithm>
#include <cmath>

namespace confine::render
{
namespace
{
constexpr double kDecayDropDb = 60.0;
}

Report analyse (const Audio& a)
{
    Report r;
    const std::size_t n = a.numSamples();
    if (n == 0 || a.channels.empty())
        return r;

    double peak = 0.0, sumSquares = 0.0;
    std::vector<double> energy (n, 0.0);
    for (const auto& ch : a.channels)
        for (std::size_t i = 0; i < n; ++i)
        {
            const double x = static_cast<double> (ch[i]);
            peak = std::max (peak, std::abs (x));
            energy[i] += x * x;
            sumSquares += x * x;
        }
    if (peak <= 0.0)
        return r;

    r.peakDbfs = 20.0 * std::log10 (peak);
    r.rmsDbfs = 10.0 * std::log10 (sumSquares / static_cast<double> (n * a.channels.size()));

    std::size_t first = 0;
    while (first < n && energy[first] <= 0.0)
        ++first;

    // Integration alone can cross the threshold solely because the file ends.
    // Require the final frame to have fallen 60 dB from the loudest frame too.
    const double ratio = std::pow (10.0, -kDecayDropDb / 10.0);
    if (energy.back() > *std::max_element (energy.begin(), energy.end()) * ratio)
        return r;

    // Backward integration, in place: energy[i] becomes the energy from i to the end.
    for (std::size_t i = n - 1; i-- > 0;)
        energy[i] += energy[i + 1];

    const double total = energy[first];
    const double limit = total * ratio;
    std::size_t i = first;
    while (i < n && energy[i] > limit)
        ++i;
    if (i < n)
        r.decay60Seconds = static_cast<double> (i - first) / a.sampleRate;
    return r;
}

} // namespace confine::render
