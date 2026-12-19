// SPDX-License-Identifier: AGPL-3.0-only
// Minimal WAV reader and writer for confine-render (no dependency). Reads PCM 8/16/24/32 and float
// 32/64, plain or extensible, any channel count. Writes 32-bit float.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace confine::render
{

struct Audio
{
    double sampleRate = 48000.0;
    std::vector<std::vector<float>> channels; // [channel][sample]

    std::size_t numSamples() const { return channels.empty() ? 0 : channels[0].size(); }
};

// On failure returns nullopt and fills `error`.
std::optional<Audio> readWav (const std::string& path, std::string& error);
bool writeWavFloat32 (const std::string& path, const Audio& audio, std::string& error);

// Same codecs on memory, for tests.
std::optional<Audio> decodeWav (const std::vector<std::uint8_t>& bytes, std::string& error);
std::vector<std::uint8_t> encodeWavFloat32 (const Audio& audio);

} // namespace confine::render
