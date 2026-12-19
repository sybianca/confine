// SPDX-License-Identifier: AGPL-3.0-only
#include "Engine.h"

#include <algorithm>
#include <cstring>

namespace confine
{

Engine::Engine()
{
    for (std::size_t i = 0; i < params::kAll.size(); ++i)
        values_[i] = params::kAll[i].def;
}

void Engine::prepare (double sampleRate, int)
{
    sampleRate_ = sampleRate;
}

bool Engine::setParameter (std::string_view id, double value)
{
    for (std::size_t i = 0; i < params::kAll.size(); ++i)
        if (params::kAll[i].id == id)
        {
            values_[i] = std::clamp (value, params::kAll[i].min, params::kAll[i].max);
            return true;
        }
    return false;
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
    if (numSamples <= 0 || numIn <= 0)
        return;
    const auto bytes = sizeof (float) * static_cast<std::size_t> (numSamples);
    for (int c = 0; c < numOut; ++c)
    {
        const float* src = in[std::min (c, numIn - 1)];
        if (out[c] != src)
            std::memmove (out[c], src, bytes);
    }
}

} // namespace confine
