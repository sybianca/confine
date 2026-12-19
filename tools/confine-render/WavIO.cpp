// SPDX-License-Identifier: AGPL-3.0-only
#include "WavIO.h"

#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>

namespace confine::render
{
namespace
{
constexpr std::uint16_t kFormatPcm = 1;
constexpr std::uint16_t kFormatFloat = 3;
constexpr std::uint16_t kFormatExtensible = 0xFFFE;
constexpr std::size_t kMaxChannels = 64;

std::uint32_t rd32 (const std::uint8_t* p) { return static_cast<std::uint32_t> (p[0]) | static_cast<std::uint32_t> (p[1]) << 8 | static_cast<std::uint32_t> (p[2]) << 16 | static_cast<std::uint32_t> (p[3]) << 24; }
std::uint16_t rd16 (const std::uint8_t* p) { return static_cast<std::uint16_t> (p[0] | p[1] << 8); }

void put32 (std::vector<std::uint8_t>& v, std::uint32_t x) { for (int i = 0; i < 4; ++i) v.push_back (static_cast<std::uint8_t> (x >> (8 * i))); }
void put16 (std::vector<std::uint8_t>& v, std::uint16_t x) { v.push_back (static_cast<std::uint8_t> (x)); v.push_back (static_cast<std::uint8_t> (x >> 8)); }
void putTag (std::vector<std::uint8_t>& v, const char* t) { for (int i = 0; i < 4; ++i) v.push_back (static_cast<std::uint8_t> (t[i])); }

float sampleAt (const std::uint8_t* p, std::uint16_t format, int bits)
{
    if (format == kFormatFloat)
    {
        if (bits == 32) { float f; std::uint32_t u = rd32 (p); std::memcpy (&f, &u, 4); return f; }
        double d; std::uint64_t u = static_cast<std::uint64_t> (rd32 (p)) | static_cast<std::uint64_t> (rd32 (p + 4)) << 32; std::memcpy (&d, &u, 8);
        return static_cast<float> (d);
    }
    switch (bits)
    {
        case 8:  return static_cast<float> (static_cast<int> (p[0]) - 128) / 128.0f;
        case 16: return static_cast<float> (static_cast<std::int16_t> (rd16 (p))) / 32768.0f;
        case 24: { std::int32_t v = static_cast<std::int32_t> (static_cast<std::uint32_t> (p[0]) << 8 | static_cast<std::uint32_t> (p[1]) << 16 | static_cast<std::uint32_t> (p[2]) << 24); return static_cast<float> (v / 256) / 8388608.0f; }
        default: return static_cast<float> (static_cast<double> (static_cast<std::int32_t> (rd32 (p))) / 2147483648.0);
    }
}
} // namespace

std::optional<Audio> decodeWav (const std::vector<std::uint8_t>& b, std::string& error)
{
    if (b.size() < 12 || std::memcmp (b.data(), "RIFF", 4) != 0 || std::memcmp (b.data() + 8, "WAVE", 4) != 0)
    {
        error = "not a RIFF/WAVE file";
        return std::nullopt;
    }
    std::uint16_t format = 0, channels = 0, bits = 0;
    std::uint32_t rate = 0;
    bool haveFmt = false;
    const std::uint8_t* data = nullptr;
    std::size_t dataSize = 0;

    std::size_t pos = 12;
    while (pos + 8 <= b.size())
    {
        const std::uint8_t* h = b.data() + pos;
        std::size_t size = rd32 (h + 4);
        const std::size_t body = pos + 8;
        if (body + size > b.size())
            size = b.size() - body; // tolerate a truncated last chunk
        if (std::memcmp (h, "fmt ", 4) == 0 && size >= 16)
        {
            format = rd16 (b.data() + body);
            channels = rd16 (b.data() + body + 2);
            rate = rd32 (b.data() + body + 4);
            bits = rd16 (b.data() + body + 14);
            if (format == kFormatExtensible && size >= 26)
                format = rd16 (b.data() + body + 24);
            haveFmt = true;
        }
        else if (std::memcmp (h, "data", 4) == 0)
        {
            data = b.data() + body;
            dataSize = size;
        }
        pos = body + size + (size & 1);
    }
    if (! haveFmt || data == nullptr)
    {
        error = "missing fmt or data chunk";
        return std::nullopt;
    }
    const bool okFormat = (format == kFormatPcm && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) || (format == kFormatFloat && (bits == 32 || bits == 64));
    if (! okFormat || channels == 0 || channels > kMaxChannels || rate == 0)
    {
        error = "unsupported WAV encoding";
        return std::nullopt;
    }
    const std::size_t frameBytes = static_cast<std::size_t> (channels) * (bits / 8u);
    const std::size_t frames = dataSize / frameBytes;
    Audio a;
    a.sampleRate = rate;
    a.channels.assign (channels, std::vector<float> (frames));
    for (std::size_t i = 0; i < frames; ++i)
        for (std::size_t c = 0; c < channels; ++c)
            a.channels[c][i] = sampleAt (data + i * frameBytes + c * (bits / 8u), format, bits);
    return a;
}

std::vector<std::uint8_t> encodeWavFloat32 (const Audio& a)
{
    const auto channels = static_cast<std::uint16_t> (a.channels.size());
    const std::size_t frames = a.numSamples();
    const std::uint32_t dataBytes = static_cast<std::uint32_t> (frames * channels * 4u);
    std::vector<std::uint8_t> v;
    v.reserve (44 + dataBytes);
    putTag (v, "RIFF"); put32 (v, 36 + dataBytes); putTag (v, "WAVE");
    putTag (v, "fmt "); put32 (v, 16); put16 (v, kFormatFloat); put16 (v, channels);
    put32 (v, static_cast<std::uint32_t> (std::lround (a.sampleRate)));
    put32 (v, static_cast<std::uint32_t> (std::lround (a.sampleRate)) * channels * 4u);
    put16 (v, static_cast<std::uint16_t> (channels * 4u)); put16 (v, 32);
    putTag (v, "data"); put32 (v, dataBytes);
    for (std::size_t i = 0; i < frames; ++i)
        for (std::size_t c = 0; c < channels; ++c)
        {
            std::uint32_t u;
            std::memcpy (&u, &a.channels[c][i], 4);
            put32 (v, u);
        }
    return v;
}

std::optional<Audio> readWav (const std::string& path, std::string& error)
{
    std::ifstream f (path, std::ios::binary);
    if (! f)
    {
        error = "cannot open " + path;
        return std::nullopt;
    }
    std::vector<std::uint8_t> bytes ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
    return decodeWav (bytes, error);
}

bool writeWavFloat32 (const std::string& path, const Audio& audio, std::string& error)
{
    const auto bytes = encodeWavFloat32 (audio);
    std::ofstream f (path, std::ios::binary | std::ios::trunc);
    if (! f || ! f.write (reinterpret_cast<const char*> (bytes.data()), static_cast<std::streamsize> (bytes.size())))
    {
        error = "cannot write " + path;
        return false;
    }
    return true;
}

} // namespace confine::render
