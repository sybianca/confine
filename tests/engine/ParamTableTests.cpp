// SPDX-License-Identifier: AGPL-3.0-only
// Expected values are copied from docs/SPEC.md on purpose, not derived from the table under test.
#include <clocale>
#include <string>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

#include "ParamTable.h"

using namespace confine::params;

namespace
{
struct Expected { const char* id; double min, max, def; };
// Order is the order of SPEC.md.
constexpr Expected kSpec[] = {
    { "pre_delay", 0, 2000, 40 },     { "pre_delay_sync", 0, 14, 0 }, { "shape", -100, 100, 0 },
    { "size", 10, 2000, 320 },        { "size_sync", 0, 14, 0 },      { "spread", 0, 100, 62 },
    { "density", 0, 100, 80 },        { "decay", 0.2, 60, 8 },        { "freeze", 0, 1, 0 },
    { "mod_rate", 0.01, 10, 0.3 },    { "mod_depth", 0, 50, 8 },      { "low_decay", 10, 100, 80 },
    { "high_decay", 10, 100, 50 },    { "low_cut", 20, 1000, 20 },    { "high_cut", 1000, 20000, 20000 },
    { "width", 0, 200, 100 },         { "mix", 0, 100, 35 },          { "output", -24, 12, 0 },
    { "bypass", 0, 1, 0 },            { "swirl", 0, 100, 0 },
    { "sweep", 0, 100, 0 },           { "sweep_rate", 0.01, 10, 0.25 }, { "sweep_res", 0, 100, 70 },
    { "heat", 0, 100, 0 },
    { "shimmer", 0, 100, 0 },
    { "duck", 0, 100, 0 },            { "duck_source", 0, 1, 0 },       { "duck_threshold", -60, 0, -18 },
    { "duck_release", 10, 1000, 150 }, { "duck_dry", 0, 100, 0 },
};
} // namespace

TEST_CASE ("table matches SPEC.md: ids, ranges, defaults")
{
    REQUIRE (kAll.size() == std::size (kSpec));
    for (std::size_t i = 0; i < kAll.size(); ++i)
    {
        CAPTURE (kSpec[i].id);
        CHECK (kAll[i].id == kSpec[i].id);
        CHECK (kAll[i].min == kSpec[i].min);
        CHECK (kAll[i].max == kSpec[i].max);
        CHECK (kAll[i].def == kSpec[i].def);
    }
}

TEST_CASE ("normalisation round-trips and hits the ends")
{
    for (const auto& p : kAll)
    {
        CAPTURE (p.id);
        CHECK_THAT (fromNormalized (p, 0.0), Catch::Matchers::WithinRel (p.min, 1e-12) || Catch::Matchers::WithinAbs (p.min, 1e-12));
        CHECK_THAT (fromNormalized (p, 1.0), Catch::Matchers::WithinRel (p.max, 1e-12));
        for (double n : { 0.0, 0.1, 0.37, 0.5, 0.9, 1.0 })
            CHECK_THAT (toNormalized (p, fromNormalized (p, n)), Catch::Matchers::WithinAbs (n, 1e-9));
        CHECK_THAT (fromNormalized (p, toNormalized (p, p.def)), Catch::Matchers::WithinRel (p.def, 1e-9) || Catch::Matchers::WithinAbs (p.def, 1e-9));
    }
}

TEST_CASE ("default texts follow the mockup")
{
    auto text = [] (const char* id, double v) { return toText (*find (id), v); };
    CHECK (text ("pre_delay", 40) == "40 ms");
    CHECK (text ("pre_delay", 1500) == "1.50 s");
    CHECK (text ("shape", 0) == "Direct");
    CHECK (text ("shape", -50) == "Reverse 50");
    CHECK (text ("shape", 60) == "Bloom 60");
    CHECK (text ("size", 320) == "320 ms");
    CHECK (text ("spread", 62) == "62 %");
    CHECK (text ("decay", 8) == "8.0 s");
    CHECK (text ("decay", 12) == "12 s");
    CHECK (text ("decay", 60) == "\xE2\x88\x9E");
    CHECK (text ("mod_rate", 0.3) == "0.30 Hz");
    CHECK (text ("mod_depth", 8) == "8 cents");
    CHECK (text ("low_cut", 20) == "Off");
    CHECK (text ("low_cut", 120) == "120 Hz");
    CHECK (text ("high_cut", 20000) == "Off");
    CHECK (text ("high_cut", 8000) == "8.0 kHz");
    CHECK (text ("output", 0) == "0.0 dB");
    CHECK (text ("output", 6) == "+6.0 dB");
    CHECK (text ("pre_delay_sync", 0) == "Off");
    CHECK (text ("size_sync", 10) == "1/4.");
    CHECK (text ("freeze", 0) == "No");
    CHECK (text ("bypass", 1) == "Yes");
}

TEST_CASE ("texts read and write the same whatever the host's numeric locale")
{
    const std::string previous = std::setlocale (LC_NUMERIC, nullptr);
    const bool comma = std::setlocale (LC_NUMERIC, "fr_FR.UTF-8") != nullptr;
    if (! comma)
        SKIP ("no comma-decimal locale on this machine");
    const auto read = fromText (*find ("decay"), "1.25 s");
    const auto readComma = fromText (*find ("decay"), "1,25");
    const auto readDb = fromText (*find ("output"), "-3.5dB");
    const auto written = toText (*find ("decay"), 1.25);
    std::setlocale (LC_NUMERIC, previous.c_str());
    CHECK (read.value_or (0.0) == 1.25);
    CHECK (readComma.value_or (0.0) == 1.25);
    CHECK (readDb.value_or (0.0) == -3.5);
    CHECK (written.find (',') == std::string::npos);
}

TEST_CASE ("text input: unit optional, comma or point")
{
    auto parse = [] (const char* id, const char* t) { return fromText (*find (id), t); };
    CHECK (parse ("decay", "1.2 s").value() == 1.2);
    CHECK (parse ("decay", "1,2").value() == 1.2);
    CHECK (parse ("decay", "500 ms").value() == 0.5);
    CHECK (parse ("decay", "inf").value() == 60.0);
    CHECK (parse ("decay", "\xE2\x88\x9E").value() == 60.0);
    CHECK (parse ("pre_delay", "1.2 s").value() == 1200.0);
    CHECK (parse ("pre_delay", "35").value() == 35.0);
    CHECK (parse ("high_cut", "8 kHz").value() == 8000.0);
    CHECK (parse ("high_cut", "off").value() == 20000.0);
    CHECK (parse ("low_cut", "off").value() == 20.0);
    CHECK (parse ("spread", "50%").value() == 50.0);
    CHECK (parse ("output", "-3 dB").value() == -3.0);
    CHECK (parse ("shape", "reverse 40").value() == -40.0);
    CHECK (parse ("shape", "direct").value() == 0.0);
    CHECK (parse ("size_sync", "1/8.").value() == 8.0);
    CHECK (parse ("freeze", "yes").value() == 1.0);
    CHECK (parse ("mix", "999").value() == 100.0); // clamped
    CHECK_FALSE (parse ("mix", "banana").has_value());
    CHECK_FALSE (parse ("mix", "").has_value());
}

TEST_CASE ("find")
{
    CHECK (find ("decay") != nullptr);
    CHECK (find ("nope") == nullptr);
}

TEST_CASE ("every displayed text parses back to a value that displays the same")
{
    for (const auto& p : kAll)
        for (int i = 0; i <= 200; ++i)
        {
            const double v = p.kind == Kind::Float ? fromNormalized (p, i / 200.0) : std::round (fromNormalized (p, i / 200.0));
            const auto text = toText (p, v);
            const auto back = fromText (p, text);
            CAPTURE (p.id, v, text);
            REQUIRE (back.has_value());
            CHECK (toText (p, *back) == text);
        }
}

TEST_CASE ("physical midpoints follow the specified parameter curves")
{
    for (const auto& p : kAll)
    {
        CAPTURE (p.id);
        double expected = (p.min + p.max) / 2.0;
        if (p.id == "pre_delay")
            expected = 250.0;
        else if (p.id == "size" || p.id == "mod_rate" || p.id == "decay" || p.id == "low_cut" || p.id == "high_cut" || p.id == "sweep_rate"
                 || p.id == "duck_release")
            expected = std::sqrt (p.min * p.max);
        CHECK_THAT (fromNormalized (p, 0.5), Catch::Matchers::WithinAbs (expected, 1e-9));
        CHECK_THAT (toNormalized (p, expected), Catch::Matchers::WithinAbs (0.5, 1e-9));
    }
}

TEST_CASE ("special values respect the exact ADR boundaries")
{
    CHECK (toText (*find ("low_cut"), 20.99) == "Off");
    CHECK (toText (*find ("low_cut"), 21) == "21 Hz");
    CHECK (toText (*find ("high_cut"), 19500) == "19.5 kHz");
    CHECK (toText (*find ("high_cut"), 19500.01) == "Off");
    CHECK (toText (*find ("decay"), 59.49) == "59 s");
    CHECK (toText (*find ("decay"), 59.5) == "∞");
}

TEST_CASE ("parameters added after the first release carry a later version hint")
{
    for (const auto& p : kAll)
    {
        CAPTURE (p.id);
        CHECK (p.since == (p.id.substr (0, 4) == "duck" ? 6 : p.id == "shimmer" ? 5 : p.id == "heat" ? 4 : p.id.substr (0, 5) == "sweep" ? 3 : p.id == "swirl" ? 2 : 1));
    }
}
