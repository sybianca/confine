// SPDX-License-Identifier: AGPL-3.0-only
#include "Engine.h"

#include <algorithm>
#include <cmath>

namespace confine
{
namespace
{
constexpr double kMixRampMs = 20.0;       // Mix and Bypass smoothing.
constexpr float kNetworkInputLimit = 64.0f; // +36 dBFS: keeps a wild input from overflowing the loop.

constexpr std::size_t indexOf (std::string_view id)
{
    for (std::size_t i = 0; i < params::kAll.size(); ++i)
        if (params::kAll[i].id == id)
            return i;
    return params::kAll.size(); // out of range: std::get below would not compile
}

constexpr auto kPreDelay = indexOf ("pre_delay");
constexpr auto kSize = indexOf ("size");
constexpr auto kSpread = indexOf ("spread");
constexpr auto kDensity = indexOf ("density");
constexpr auto kDecay = indexOf ("decay");
constexpr auto kLowDecay = indexOf ("low_decay");
constexpr auto kHighDecay = indexOf ("high_decay");
constexpr auto kMix = indexOf ("mix");
constexpr auto kBypass = indexOf ("bypass");

float wetTarget (double mixPercent, double bypass) noexcept
{
    return bypass >= 0.5 ? 0.0f : static_cast<float> (mixPercent / 100.0);
}

float toNetwork (float x) noexcept
{
    return std::isfinite (x) ? std::clamp (x, -kNetworkInputLimit, kNetworkInputLimit) : 0.0f;
}
} // namespace

Engine::Engine()
{
    for (std::size_t i = 0; i < params::kAll.size(); ++i)
        values_[i] = params::kAll[i].def;
}

double Engine::tailSeconds (double decay, double preDelayMs) noexcept
{
    return preDelayMs / 1000.0 + std::min (decay, params::kAll[kDecay].max);
}

Network::Settings Engine::networkSettings() const noexcept
{
    const double decay = std::get<kDecay> (values_);
    return { std::get<kSize> (values_), std::get<kSpread> (values_), std::get<kDensity> (values_),
             decay >= params::kDecayInfiniteFromS ? params::kAll[kDecay].max : decay,
             std::get<kLowDecay> (values_), std::get<kHighDecay> (values_) };
}

void Engine::prepare (double sampleRate, int)
{
    sampleRate_ = sampleRate;
    preDelay_.prepare (sampleRate, params::kAll[kPreDelay].max, std::get<kPreDelay> (values_));
    network_.prepare (sampleRate, params::kAll[kSize].max, networkSettings());
    mixRampLength_ = std::max (1, static_cast<int> (std::lround (kMixRampMs * sampleRate / 1000.0)));
    wetAmount_.reset (wetTarget (std::get<kMix> (values_), std::get<kBypass> (values_)));
    prepared_ = true;
}

bool Engine::setParameter (std::string_view id, double value)
{
    for (std::size_t i = 0; i < params::kAll.size(); ++i)
        if (params::kAll[i].id == id)
        {
            setParameter (i, value);
            return true;
        }
    return false;
}

void Engine::setParameter (std::size_t index, double value) noexcept
{
    if (index < values_.size() && std::isfinite (value))
        values_[index] = std::clamp (value, params::kAll[index].min, params::kAll[index].max);
}

double Engine::getParameter (std::string_view id) const
{
    for (std::size_t i = 0; i < params::kAll.size(); ++i)
        if (params::kAll[i].id == id)
            return values_[i];
    return 0.0;
}

void Engine::process (const float* const* in, int numIn, float* const* out, int numOut, int numSamples) noexcept
{
    if (numSamples <= 0 || numIn <= 0 || numOut < 2)
        return;
    const float* inLeft = in[0];
    const float* inRight = in[numIn > 1 ? 1 : 0];

    if (prepared_)
    {
        preDelay_.setDelayMs (std::get<kPreDelay> (values_));
        network_.setTargets (networkSettings());
        wetAmount_.setTarget (wetTarget (std::get<kMix> (values_), std::get<kBypass> (values_)), mixRampLength_);
    }

    for (int n = 0; n < numSamples; ++n)
    {
        // Read before writing: the buffers may be the same.
        const float dry[2] = { inLeft[n], inRight[n] };
        float wet[2] = { 0.0f, 0.0f };
        float amount = 0.0f;
        if (prepared_)
        {
            float effect[2] = { toNetwork (dry[0]), toNetwork (dry[1]) };
            preDelay_.process (effect[0], effect[1]);
            network_.process (effect[0], effect[1], wet[0], wet[1]);
            amount = wetAmount_.next();
        }
        for (int c = 0; c < 2; ++c)
        {
            // The ends are exact: no arithmetic touches the signal that passes through.
            if (amount <= 0.0f)
                out[c][n] = dry[c];
            else if (amount >= 1.0f)
                out[c][n] = wet[c];
            else
                out[c][n] = dry[c] + amount * (wet[c] - dry[c]);
        }
    }
}

} // namespace confine
