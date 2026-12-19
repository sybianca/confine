// SPDX-License-Identifier: AGPL-3.0-only
// CONF-12: the loop filters can only attenuate, so no setting can make the tail grow.
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

#include "Shelf.h"

using confine::Shelf;

TEST_CASE ("a shelf cut never amplifies, at any frequency, depth or sample rate", "[tone]")
{
    constexpr double kPi = 3.14159265358979323846;
    for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const auto& [type, corner] : { std::pair { Shelf::Type::low, 250.0 }, std::pair { Shelf::Type::high, 4000.0 } })
            for (const float cut : { -0.01f, -1.0f, -6.0f, -24.0f, -60.0f, -100.0f })
            {
                Shelf shelf;
                shelf.prepare (type, corner, rate);
                shelf.setCut (cut);
                std::vector<float> response (1 << 15);
                for (std::size_t i = 0; i < response.size(); ++i)
                    response[i] = shelf.process (i == 0 ? 1.0f : 0.0f);
                double highest = 0.0;
                for (double hz = 10.0; hz < 0.499 * rate; hz *= 1.1)
                {
                    std::complex<double> sum = 0.0, z = 1.0;
                    const auto step = std::polar (1.0, -2.0 * kPi * hz / rate);
                    for (const float sample : response)
                    {
                        sum += static_cast<double> (sample) * z;
                        z *= step;
                    }
                    highest = std::max (highest, std::abs (sum));
                }
                INFO ("rate " << rate << ", corner " << corner << ", cut " << cut << " dB");
                CHECK (highest <= 1.001);
            }
}

TEST_CASE ("a shelf at 0 dB leaves the signal bit for bit", "[tone]")
{
    for (const auto type : { Shelf::Type::low, Shelf::Type::high })
    {
        Shelf shelf;
        shelf.prepare (type, 250.0, 48000.0);
        float x = 0.7f;
        for (int i = 0; i < 1000; ++i)
        {
            x = -x * 0.999f + 0.001f;
            REQUIRE (shelf.process (x) == x);
        }
    }
}
