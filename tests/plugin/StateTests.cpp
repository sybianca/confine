// SPDX-License-Identifier: AGPL-3.0-only
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <juce_audio_processors/juce_audio_processors.h>

#include <random>

#include "ParamTable.h"
#include "PluginProcessor.h"

namespace
{
juce::RangedAudioParameter* param (ConfineProcessor& p, std::string_view id)
{
    auto* r = p.getAPVTS().getParameter (juce::String (id.data(), id.size()));
    REQUIRE (r != nullptr);
    return r;
}

float real (ConfineProcessor& p, std::string_view id)
{
    auto* r = param (p, id);
    return r->convertFrom0to1 (r->getValue());
}

void setReal (ConfineProcessor& p, std::string_view id, float v)
{
    auto* r = param (p, id);
    r->setValueNotifyingHost (r->convertTo0to1 (v));
}

void requireDefaults (ConfineProcessor& p)
{
    for (const auto& info : confine::params::kAll)
    {
        CAPTURE (info.id);
        CHECK_THAT (static_cast<double> (real (p, info.id)), Catch::Matchers::WithinRel (info.def, 1e-5) || Catch::Matchers::WithinAbs (info.def, 1e-6));
    }
}

void randomise (ConfineProcessor& p, unsigned seed)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> u (0.f, 1.f);
    for (const auto& info : confine::params::kAll)
        param (p, info.id)->setValueNotifyingHost (u (rng));
}
} // namespace

TEST_CASE ("19 parameters with SPEC ids, ranges, defaults and versionHint 1")
{
    ConfineProcessor p;
    REQUIRE (p.getParameters().size() == 19);
    for (const auto& info : confine::params::kAll)
    {
        CAPTURE (info.id);
        auto* r = param (p, info.id);
        CHECK (r->getParameterID() == juce::String (info.id.data(), info.id.size()));
        CHECK (r->getVersionHint() == 1);
        CHECK (r->isAutomatable());
        CHECK_THAT (static_cast<double> (r->convertFrom0to1 (0.0f)), Catch::Matchers::WithinAbs (info.min, 1e-4));
        CHECK_THAT (static_cast<double> (r->convertFrom0to1 (1.0f)), Catch::Matchers::WithinRel (info.max, 1e-5));
        CHECK_THAT (static_cast<double> (r->convertFrom0to1 (r->getDefaultValue())), Catch::Matchers::WithinRel (info.def, 1e-4) || Catch::Matchers::WithinAbs (info.def, 1e-4));
    }
}

TEST_CASE ("range ends map exactly to 0 and 1 in float (AU reports it otherwise)")
{
    ConfineProcessor p;
    for (const auto& info : confine::params::kAll)
    {
        CAPTURE (info.id);
        auto* r = param (p, info.id);
        CHECK (r->convertTo0to1 (static_cast<float> (info.min)) == 0.0f);
        CHECK (r->convertTo0to1 (static_cast<float> (info.max)) == 1.0f);
    }
}

TEST_CASE ("value texts come from the table")
{
    ConfineProcessor p;
    CHECK (param (p, "size")->getText (param (p, "size")->convertTo0to1 (320.f), 0) == "320 ms");
    CHECK (param (p, "decay")->getText (1.0f, 0) == juce::String::fromUTF8 ("\xE2\x88\x9E"));
    CHECK (param (p, "low_cut")->getText (0.0f, 0) == "Off");
    CHECK (param (p, "size_sync")->getText (param (p, "size_sync")->convertTo0to1 (9.f), 0) == "1/4");
    CHECK (param (p, "decay")->getValueForText ("1.2 s") == Catch::Approx (param (p, "decay")->convertTo0to1 (1.2f)).margin (1e-5));
}

TEST_CASE ("bypass is the host bypass parameter")
{
    ConfineProcessor p;
    CHECK (p.getBypassParameter() == param (p, "bypass"));
}

TEST_CASE ("save then restore gives identical values")
{
    for (unsigned seed : { 1u, 2u, 3u, 99u })
    {
        ConfineProcessor a, b;
        randomise (a, seed);
        juce::MemoryBlock state;
        a.getStateInformation (state);
        REQUIRE (state.getSize() > 0);
        b.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        for (const auto& info : confine::params::kAll)
        {
            CAPTURE (info.id, seed);
            CHECK (real (b, info.id) == Catch::Approx (real (a, info.id)).epsilon (1e-6).margin (1e-6));
        }
    }
}

TEST_CASE ("corrupt or unknown state leaves defaults")
{
    const auto feed = [] (const void* data, int size)
    {
        ConfineProcessor p;
        randomise (p, 5); // make "defaults" meaningful: values must come back to defaults
        p.setStateInformation (data, size);
        requireDefaults (p);
    };

    SECTION ("empty") { feed (nullptr, 0); }
    SECTION ("garbage")
    {
        std::mt19937 rng (7);
        std::vector<unsigned char> junk (512);
        for (auto& c : junk) c = static_cast<unsigned char> (rng());
        feed (junk.data(), static_cast<int> (junk.size()));
    }
    SECTION ("truncated valid state")
    {
        ConfineProcessor a;
        randomise (a, 3);
        juce::MemoryBlock m;
        a.getStateInformation (m);
        feed (m.getData(), static_cast<int> (m.getSize() / 2));
    }
    SECTION ("wrong root tag, or unknown version")
    {
        for (const char* xml : { "<Other stateVersion=\"1\"/>", "<Confine stateVersion=\"999\"><PARAM id=\"mix\" value=\"90\"/></Confine>",
                                 "<Confine stateVersion=\"1abc\"><PARAM id=\"mix\" value=\"90\"/></Confine>",
                                 "<Confine stateVersion=\"4294967297\"><PARAM id=\"mix\" value=\"90\"/></Confine>",
                                 "<Confine><PARAM id=\"mix\" value=\"90\"/></Confine>" })
        {
            juce::MemoryBlock m;
            auto doc = juce::XmlDocument::parse (xml);
            REQUIRE (doc != nullptr);
            juce::AudioProcessor::copyXmlToBinary (*doc, m);
            feed (m.getData(), static_cast<int> (m.getSize()));
        }
    }
}

TEST_CASE ("out-of-range and unknown entries do not crash and are clamped")
{
    ConfineProcessor p;
    auto doc = juce::XmlDocument::parse ("<Confine stateVersion=\"1\"><PARAM id=\"mix\" value=\"1e30\"/>"
                                         "<PARAM id=\"decay\" value=\"nan\"/><PARAM id=\"nope\" value=\"3\"/>"
                                         "<PARAM id=\"size_sync\" value=\"-4\"/></Confine>");
    juce::MemoryBlock m;
    juce::AudioProcessor::copyXmlToBinary (*doc, m);
    p.setStateInformation (m.getData(), static_cast<int> (m.getSize()));
    CHECK (real (p, "mix") == 100.f);
    CHECK (real (p, "decay") == Catch::Approx (8.f).margin (1e-4)); // unparsable: default
    CHECK (real (p, "size_sync") == 0.f);
}

TEST_CASE ("JUCE text conversions round-trip for every parameter (clap-validator param-conversions)")
{
    ConfineProcessor p;
    for (auto* prm : p.getParameters())
    {
        CHECK (prm->getText (0.f, 0) != prm->getText (1.f, 0));
        for (float n : { 0.0f, 0.13f, 0.5f, 0.77f, 1.0f })
        {
            const auto text = prm->getText (n, 0);
            const auto back = prm->getValueForText (text);
            CAPTURE (prm->getName (64), n, text, back);
            CHECK (prm->getText (back, 0) == text);
        }
    }
}

TEST_CASE ("infinity text survives a host that hands UTF-8 bytes to juce::String(const char*)")
{
    ConfineProcessor p;
    auto* decay = param (p, "decay");
    const char* bytes = "\xE2\x88\x9E";
    CHECK (decay->getValueForText (juce::String (juce::CharPointer_ASCII (bytes))) == 1.0f);
    CHECK (decay->getValueForText (juce::String::fromUTF8 (bytes)) == 1.0f);
}

TEST_CASE ("regression decay infinity starts at 59.5 seconds")
{
    ConfineProcessor p;
    auto* decay = param (p, "decay");
    const auto infinity = juce::String::fromUTF8 ("∞");
    CHECK (decay->getText (decay->getValueForText ("59.5 s"), 0) == infinity);
    setReal (p, "decay", 59.5f);
    juce::MemoryBlock state;
    p.getStateInformation (state);
    ConfineProcessor restored;
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK (real (restored, "decay") == 59.5f);
    setReal (p, "decay", 59.49f);
    CHECK (real (p, "decay") < 59.5f);
}

TEST_CASE ("regression unreadable state values are ignored independently")
{
    ConfineProcessor p;
    auto doc = juce::XmlDocument::parse (R"(<Confine stateVersion="1">
        <PARAM id="mix" value="banana"/><PARAM id="decay" value="abc"/>
        <PARAM id="size" value="123junk"/><PARAM id="output" value="inf"/>
        <PARAM id="width" value="1.5e2"/></Confine>)");
    REQUIRE (doc != nullptr);
    juce::MemoryBlock m;
    juce::AudioProcessor::copyXmlToBinary (*doc, m);
    p.setStateInformation (m.getData(), static_cast<int> (m.getSize()));
    CHECK (real (p, "mix") == Catch::Approx (35.f));
    CHECK (real (p, "decay") == Catch::Approx (8.f));
    CHECK (real (p, "size") == Catch::Approx (320.f));
    CHECK (real (p, "output") == Catch::Approx (0.f).margin (1e-5));
    CHECK (real (p, "width") == Catch::Approx (150.f));
}
