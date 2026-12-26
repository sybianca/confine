// SPDX-License-Identifier: AGPL-3.0-only
// CONF-03: offline rendering WAV to WAV, determinism, impulse report.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <sstream>

#include "Cli.h"
#include "WavIO.h"

using namespace confine::render;

namespace
{
std::string tmp (const char* name) { return std::string (CONFINE_TEST_TMP_DIR) + "/" + name; }

std::vector<std::uint8_t> slurp (const std::string& p)
{
    std::ifstream f (p, std::ios::binary);
    return { std::istreambuf_iterator<char> (f), std::istreambuf_iterator<char>() };
}

Audio impulse (int n, double sr, int channels = 2)
{
    Audio a;
    a.sampleRate = sr;
    a.channels.assign (static_cast<std::size_t> (channels), std::vector<float> (static_cast<std::size_t> (n), 0.0f));
    for (auto& c : a.channels) c[10] = 1.0f;
    return a;
}

struct CliResult { int code; std::string out, err; };
CliResult cli (std::vector<std::string> args)
{
    std::ostringstream o, e;
    const int code = runCli (args, o, e);
    return { code, o.str(), e.str() };
}
} // namespace

TEST_CASE ("WAV float32 round trip is bit exact")
{
    Audio a = impulse (100, 44100.0);
    a.channels[0][3] = 0.123456789f;
    a.channels[1][5] = -std::numeric_limits<float>::denorm_min();
    std::string err;
    const auto back = decodeWav (encodeWavFloat32 (a), err);
    REQUIRE (back.has_value());
    CHECK (back->sampleRate == 44100.0);
    REQUIRE (back->channels.size() == 2);
    for (std::size_t c = 0; c < 2; ++c)
        CHECK (std::memcmp (back->channels[c].data(), a.channels[c].data(), 100 * sizeof (float)) == 0);
}

TEST_CASE ("WAV reader decodes PCM16 and rejects garbage")
{
    std::vector<std::uint8_t> w;
    auto p32 = [&] (std::uint32_t x) { for (int i = 0; i < 4; ++i) w.push_back (static_cast<std::uint8_t> (x >> (8 * i))); };
    auto p16 = [&] (std::uint16_t x) { w.push_back (static_cast<std::uint8_t> (x)); w.push_back (static_cast<std::uint8_t> (x >> 8)); };
    for (char c : std::string ("RIFF")) w.push_back (static_cast<std::uint8_t> (c));
    p32 (36 + 4);
    for (char c : std::string ("WAVEfmt ")) w.push_back (static_cast<std::uint8_t> (c));
    p32 (16); p16 (1); p16 (1); p32 (96000); p32 (192000); p16 (2); p16 (16);
    for (char c : std::string ("data")) w.push_back (static_cast<std::uint8_t> (c));
    p32 (4); p16 (0x4000); p16 (0x8000);
    std::string err;
    const auto a = decodeWav (w, err);
    REQUIRE (a.has_value());
    CHECK (a->sampleRate == 96000.0);
    REQUIRE (a->channels.size() == 1);
    CHECK (a->channels[0][0] == 0.5f);
    CHECK (a->channels[0][1] == -1.0f);
    CHECK_FALSE (decodeWav ({ 1, 2, 3 }, err).has_value());
    CHECK_FALSE (err.empty());
}

TEST_CASE ("render: Mix 0 is a bit-exact passthrough, mono feeds both channels")
{
    std::string err;
    Audio in = impulse (5000, 48000.0, 1);
    for (std::size_t i = 0; i < 5000; ++i) in.channels[0][i] = std::sin (0.01f * static_cast<float> (i)) * 0.5f;
    REQUIRE (writeWavFloat32 (tmp ("in_mono.wav"), in, err));
    const auto r = cli ({ "confine-render", tmp ("in_mono.wav"), tmp ("out_mono.wav"), "--set", "mix=0" });
    REQUIRE (r.code == 0);
    const auto out = readWav (tmp ("out_mono.wav"), err);
    REQUIRE (out.has_value());
    REQUIRE (out->channels.size() == 2);
    CHECK (out->sampleRate == 48000.0);
    for (std::size_t c = 0; c < 2; ++c)
        CHECK (std::memcmp (out->channels[c].data(), in.channels[0].data(), 5000 * sizeof (float)) == 0);
}

TEST_CASE ("render: identical output on every run and for every block size")
{
    std::string err;
    REQUIRE (writeWavFloat32 (tmp ("in.wav"), impulse (20000, 44100.0), err));
    REQUIRE (cli ({ "confine-render", tmp ("in.wav"), tmp ("a.wav"), "--set", "decay=8", "--set", "size=250 ms" }).code == 0);
    REQUIRE (cli ({ "confine-render", tmp ("in.wav"), tmp ("b.wav"), "--set", "decay=8", "--set", "size=250 ms" }).code == 0);
    REQUIRE (cli ({ "confine-render", tmp ("in.wav"), tmp ("c.wav"), "--set", "decay=8", "--block", "1" }).code == 0);
    REQUIRE (cli ({ "confine-render", tmp ("in.wav"), tmp ("d.wav"), "--set", "decay=8", "--block", "4096" }).code == 0);
    CHECK (slurp (tmp ("a.wav")) == slurp (tmp ("b.wav")));
    CHECK (slurp (tmp ("c.wav")) == slurp (tmp ("d.wav")));
}

TEST_CASE ("set option: values with units, unknown ids and bad values are reported")
{
    std::string err;
    REQUIRE (writeWavFloat32 (tmp ("in2.wav"), impulse (1000, 48000.0), err));
    CHECK (cli ({ "confine-render", tmp ("in2.wav"), tmp ("o.wav"), "--set", "decay=8" }).code == 0);
    CHECK (cli ({ "confine-render", tmp ("in2.wav"), tmp ("o.wav"), "--set", "high_cut=8 kHz", "--set", "freeze=yes" }).code == 0);

    auto r = cli ({ "confine-render", tmp ("in2.wav"), tmp ("o.wav"), "--set", "nope=1" });
    CHECK (r.code == 2);
    CHECK (r.err.find ("nope") != std::string::npos);
    r = cli ({ "confine-render", tmp ("in2.wav"), tmp ("o.wav"), "--set", "decay=banana" });
    CHECK (r.code == 2);
    r = cli ({ "confine-render", tmp ("in2.wav"), tmp ("o.wav"), "--set", "decay" });
    CHECK (r.code == 2);
    r = cli ({ "confine-render", tmp ("missing.wav"), tmp ("o.wav") });
    CHECK (r.code == 1);
    r = cli ({ "confine-render" });
    CHECK (r.code == 2);
}

TEST_CASE ("report: measured duration, peak and RMS of an impulse render")
{
    std::string err;
    REQUIRE (writeWavFloat32 (tmp ("imp.wav"), impulse (48000, 48000.0), err));
    const auto r = cli ({ "confine-render", tmp ("imp.wav"), tmp ("imp_out.wav"), "--set", "mix=0" });
    REQUIRE (r.code == 0);
    // Two channels, one unit sample each, over 48000 frames: peak 0 dBFS, RMS 10*log10(2/96000).
    CHECK (r.out.find ("\"peak_dbfs\": 0.00") != std::string::npos);
    CHECK (r.out.find ("\"rms_dbfs\": -46.81") != std::string::npos);
    CHECK (r.out.find ("\"decay_60db_s\": 0.000021") != std::string::npos); // one frame at 48 kHz
    CHECK (r.out.find ("\"sample_rate\": 48000") != std::string::npos);
}

TEST_CASE ("report: silence gives null levels, a long tail gives its duration")
{
    Audio silence;
    silence.sampleRate = 48000.0;
    silence.channels.assign (2, std::vector<float> (1000, 0.0f));
    const auto rs = analyse (silence);
    CHECK_FALSE (rs.peakDbfs.has_value());
    CHECK_FALSE (rs.rmsDbfs.has_value());
    CHECK_FALSE (rs.decay60Seconds.has_value());

    // Exponential tail with a known 60 dB time of 0.5 s.
    Audio tail;
    tail.sampleRate = 48000.0;
    tail.channels.assign (1, std::vector<float> (96000));
    for (std::size_t i = 0; i < tail.channels[0].size(); ++i)
        tail.channels[0][i] = static_cast<float> (std::pow (10.0, -3.0 * static_cast<double> (i) / 48000.0 / 0.5));
    const auto rt = analyse (tail);
    REQUIRE (rt.decay60Seconds.has_value());
    // Backward-integrated energy of an exponential falls 60 dB at T60 + a small offset: stay within 2 %.
    CHECK (*rt.decay60Seconds == Catch::Approx (0.5).epsilon (0.02));
}

TEST_CASE ("regression sustained tone has no measured decay")
{
    Audio a;
    a.sampleRate = 48000;
    a.channels = { std::vector<float> (48000, 1.f) };
    CHECK_FALSE (analyse (a).decay60Seconds.has_value());
}

TEST_CASE ("regression non-finite WAV input fails without a JSON report")
{
    for (float value : { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity() })
    {
        auto a = impulse (100, 48000);
        a.channels[1][11] = value;
        std::string err;
        REQUIRE (writeWavFloat32 (tmp ("invalid.wav"), a, err));
        const auto r = cli ({ "confine-render", tmp ("invalid.wav"), tmp ("invalid-out.wav") });
        CHECK (r.code == 1);
        CHECK (r.out.empty());
        CHECK_FALSE (r.err.empty());
    }
}

TEST_CASE ("CLI applies physical values and splits the last partial block")
{
    std::string err;
    REQUIRE (writeWavFloat32 (tmp ("blocks.wav"), impulse (15, 48000), err));
    std::ostringstream out, errors;
    std::vector<int> sizes;
    const auto observe = [&] (const confine::Engine& engine, int frames)
    {
        sizes.push_back (frames);
        CHECK (engine.getParameter ("high_cut") == 8000.0);
        CHECK (engine.getParameter ("freeze") == 1.0);
    };
    REQUIRE (runCli ({ "confine-render", tmp ("blocks.wav"), tmp ("blocks-out.wav"), "--block", "7",
                       "--set", "high_cut=8 kHz", "--set", "freeze=yes" }, out, errors, observe) == 0);
    CHECK (sizes == std::vector<int> { 7, 7, 1 });
}

TEST_CASE ("the bpm option sets the tempo of the synced times, 120 by default")
{
    const auto in = tmp ("bpm_in.wav");
    std::string err;
    REQUIRE (writeWavFloat32 (in, impulse (48000, 48000.0), err));
    const auto first = [&] (std::vector<std::string> extra)
    {
        const auto out = tmp ("bpm_out.wav");
        std::vector<std::string> args { "confine-render", in, out };
        for (const char* s : { "mix=100", "pre_delay=0", "density=0", "spread=0", "mod_depth=0", "size_sync=1/4" })
            args.insert (args.end(), { "--set", s });
        args.insert (args.end(), extra.begin(), extra.end());
        REQUIRE (cli (args).code == 0);
        const auto a = readWav (out, err);
        REQUIRE (a.has_value());
        std::size_t n = 0;
        while (n < a->numSamples() && std::abs (a->channels[0][n]) < 1.0e-3f)
            ++n;
        return n;
    };
    CHECK (first ({}) == 10 + 24000);
    CHECK (first ({ "--bpm", "90" }) == 10 + 32000);
    for (const char* bad : { "0", "-3", "fast", "nan", "inf", "" })
        CHECK (cli ({ "confine-render", in, tmp ("bpm_bad.wav"), "--bpm", bad }).code == 2);
    CHECK (cli ({ "confine-render", in, tmp ("bpm_bad.wav"), "--bpm" }).code == 2);
}

TEST_CASE ("a side-chain file feeds the ducking, and must share the sample rate of the input")
{
    Audio in = impulse (48000, 48000.0), key = impulse (48000, 48000.0, 1);
    for (std::size_t i = 0; i < key.channels[0].size(); ++i)
        key.channels[0][i] = i % 2 == 0 ? 0.5f : -0.5f;
    std::string err;
    REQUIRE (writeWavFloat32 (tmp ("side_in.wav"), in, err));
    REQUIRE (writeWavFloat32 (tmp ("side_key.wav"), key, err));
    const std::vector<std::string> base { "confine-render", tmp ("side_in.wav"), "", "--set", "mix=100", "--set", "duck=100",
                                          "--set", "duck_source=Sidechain" };
    auto plain = base, keyed = base;
    plain[2] = tmp ("side_plain.wav");
    keyed[2] = tmp ("side_ducked.wav");
    keyed.insert (keyed.end(), { "--side", tmp ("side_key.wav") });
    REQUIRE (cli (plain).code == 0);
    REQUIRE (cli (keyed).code == 0);
    const auto a = readWav (plain[2], err), b = readWav (keyed[2], err);
    REQUIRE (a.has_value());
    REQUIRE (b.has_value());
    const auto peak = [] (const Audio& x)
    {
        float p = 0.0f;
        for (std::size_t i = x.numSamples() / 2; i < x.numSamples(); ++i)
            p = std::max (p, std::abs (x.channels[0][i]));
        return p;
    };
    CHECK (peak (*b) == Catch::Approx (peak (*a) * std::pow (10.0, -24.0 / 20.0)).epsilon (0.02));

    key.sampleRate = 44100.0;
    REQUIRE (writeWavFloat32 (tmp ("side_key.wav"), key, err));
    CHECK (cli (keyed).code == 2);
}
