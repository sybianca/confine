// SPDX-License-Identifier: AGPL-3.0-only
#include "Cli.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ostream>

#include "Engine.h"
#include "ParamTable.h"

namespace confine::render
{
namespace
{
constexpr int kDefaultBlockSize = 512;
constexpr int kMaxBlockSize = 1 << 20;
constexpr int kOutputChannels = 2;
constexpr int kUsage = 2;
constexpr int kFileError = 1;

std::string num (double v, const char* fmt)
{
    std::array<char, 48> buf {};
    std::snprintf (buf.data(), buf.size(), fmt, v);
    return buf.data();
}

std::string optional (const std::optional<double>& v, const char* fmt)
{
    return v ? num (*v, fmt) : "null";
}

Audio render (const Audio& in, const Audio* side, Engine& engine, int blockSize, const BlockObserver& onBlock)
{
    const std::size_t total = in.numSamples();
    Audio out;
    out.sampleRate = in.sampleRate;
    out.channels.assign (kOutputChannels, std::vector<float> (total, 0.0f));
    const int numIn = std::min (static_cast<int> (in.channels.size()), kOutputChannels); // extra channels are ignored

    // A side-chain shorter than the input is silent after its end.
    std::array<std::vector<float>, kOutputChannels> key;
    const int numSide = side != nullptr ? std::min (static_cast<int> (side->channels.size()), kOutputChannels) : 0;
    for (int c = 0; c < numSide; ++c)
    {
        key[static_cast<std::size_t> (c)] = side->channels[static_cast<std::size_t> (c)];
        key[static_cast<std::size_t> (c)].resize (total, 0.0f);
    }

    engine.prepare (in.sampleRate, blockSize);
    for (std::size_t pos = 0; pos < total; pos += static_cast<std::size_t> (blockSize))
    {
        const int n = static_cast<int> (std::min (static_cast<std::size_t> (blockSize), total - pos));
        const float* inPtr[kOutputChannels] = {};
        float* outPtr[kOutputChannels] = {};
        for (int c = 0; c < numIn; ++c)
            inPtr[c] = in.channels[static_cast<std::size_t> (c)].data() + pos;
        for (int c = 0; c < kOutputChannels; ++c)
            outPtr[c] = out.channels[static_cast<std::size_t> (c)].data() + pos;
        const float* sidePtr[kOutputChannels] = {};
        for (int c = 0; c < numSide; ++c)
            sidePtr[c] = key[static_cast<std::size_t> (c)].data() + pos;
        if (onBlock) onBlock (engine, n);
        engine.process (inPtr, numIn, outPtr, kOutputChannels, n, sidePtr, numSide);
    }
    return out;
}
} // namespace

int runCli (const std::vector<std::string>& args, std::ostream& out, std::ostream& err, const BlockObserver& onBlock)
{
    std::vector<std::string> positional;
    std::vector<std::string> sets;
    std::string sidePath;
    int blockSize = kDefaultBlockSize;
    double bpm = tempo::kDefaultBpm;

    for (std::size_t i = 1; i < args.size(); ++i)
    {
        const auto& a = args[i];
        if (a == "--set" || a == "--block" || a == "--bpm" || a == "--side")
        {
            if (i + 1 >= args.size())
            {
                err << "missing value after " << a << "\n";
                return kUsage;
            }
            const auto& value = args[++i];
            if (a == "--set")
                sets.push_back (value);
            else if (a == "--side")
                sidePath = value;
            else if (a == "--bpm")
            {
                char* end = nullptr;
                bpm = std::strtod (value.c_str(), &end);
                if (end == value.c_str() || *end != '\0' || ! std::isfinite (bpm) || bpm <= 0.0)
                {
                    err << "invalid --bpm value: " << value << "\n";
                    return kUsage;
                }
            }
            else
            {
                char* end = nullptr;
                const long n = std::strtol (value.c_str(), &end, 10);
                if (end == value.c_str() || *end != '\0' || n < 1 || n > kMaxBlockSize)
                {
                    err << "invalid --block value: " << value << "\n";
                    return kUsage;
                }
                blockSize = static_cast<int> (n);
            }
        }
        else if (a.rfind ("--", 0) == 0)
        {
            err << "unknown option " << a << "\n";
            return kUsage;
        }
        else
            positional.push_back (a);
    }
    if (positional.size() != 2)
    {
        err << "usage: confine-render in.wav out.wav [--set id=value]... [--block N] [--bpm N] [--side key.wav]\n"
               "parameters: ";
        for (const auto& p : params::kAll)
            err << p.id << ' ';
        err << "\n";
        return kUsage;
    }

    Engine engine;
    engine.setTempo (bpm);
    for (const auto& s : sets)
    {
        const auto eq = s.find ('=');
        if (eq == std::string::npos || eq == 0)
        {
            err << "expected id=value, got '" << s << "'\n";
            return kUsage;
        }
        const auto id = s.substr (0, eq);
        const auto* info = params::find (id);
        if (info == nullptr)
        {
            err << "unknown parameter '" << id << "'\n";
            return kUsage;
        }
        const auto value = params::fromText (*info, s.substr (eq + 1));
        if (! value)
        {
            err << "cannot read a value for " << id << " from '" << s.substr (eq + 1) << "'\n";
            return kUsage;
        }
        engine.setParameter (id, *value);
    }

    std::string error;
    const auto in = readWav (positional[0], error);
    if (! in)
    {
        err << error << "\n";
        return kFileError;
    }
    std::optional<Audio> side;
    if (! sidePath.empty())
    {
        side = readWav (sidePath, error);
        if (! side)
        {
            err << error << "\n";
            return kFileError;
        }
        if (side->sampleRate != in->sampleRate)
        {
            err << "the side-chain must have the sample rate of the input\n";
            return kUsage;
        }
    }
    const Audio result = render (*in, side ? &*side : nullptr, engine, blockSize, onBlock);
    for (const auto& channel : result.channels)
        if (std::any_of (channel.begin(), channel.end(), [] (float sample) { return ! std::isfinite (sample); }))
        {
            err << "non-finite sample in rendered audio\n";
            return kFileError;
        }
    if (! writeWavFloat32 (positional[1], result, error))
    {
        err << error << "\n";
        return kFileError;
    }

    const Report r = analyse (result);
    out << "{\n"
        << "  \"sample_rate\": " << num (result.sampleRate, "%.0f") << ",\n"
        << "  \"frames\": " << result.numSamples() << ",\n"
        << "  \"peak_dbfs\": " << optional (r.peakDbfs, "%.2f") << ",\n"
        << "  \"rms_dbfs\": " << optional (r.rmsDbfs, "%.2f") << ",\n"
        << "  \"decay_60db_s\": " << optional (r.decay60Seconds, "%.6f") << "\n"
        << "}\n";
    return 0;
}

} // namespace confine::render
