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

TEST_CASE ("30 parameters with SPEC ids, ranges, defaults and version hints")
{
    ConfineProcessor p;
    REQUIRE (p.getParameters().size() == 30);
    for (const auto& info : confine::params::kAll)
    {
        CAPTURE (info.id);
        auto* r = param (p, info.id);
        CHECK (r->getParameterID() == juce::String (info.id.data(), info.id.size()));
        CHECK (r->getVersionHint() == info.since);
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

TEST_CASE ("A and B, the preset choice, the Mix lock and the window size are saved with the session")
{
    ConfineProcessor first;
    auto a = first.editorContext();
    setReal (first, "decay", 3.0f);
    a.compare.select (confine::CompareSlots::Slot::b);
    setReal (first, "decay", 9.0f);
    a.presets.setMixLocked (true);
    a.windowScalePercent = 150;
    juce::MemoryBlock state;
    first.getStateInformation (state);

    ConfineProcessor second;
    auto b = second.editorContext();
    second.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK (b.presets.isMixLocked());
    CHECK (b.windowScalePercent.load() == 150);
    CHECK (b.compare.active() == confine::CompareSlots::Slot::b);
    b.compare.select (confine::CompareSlots::Slot::a);
    CHECK (b.parameters.get (confine::Param::decay) == Catch::Approx (3.0));

    // A state that holds none of this, or that is rejected, forgets all of it.
    for (const char* xml : { "<Confine stateVersion=\"1\"/>", "<Other/>" })
    {
        CAPTURE (xml);
        second.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        juce::MemoryBlock bare;
        juce::AudioProcessor::copyXmlToBinary (*juce::parseXML (xml), bare);
        second.setStateInformation (bare.getData(), static_cast<int> (bare.getSize()));
        CHECK_FALSE (b.presets.isMixLocked());
        CHECK (b.windowScalePercent.load() == 0);
        CHECK (b.compare.active() == confine::CompareSlots::Slot::a);
        CHECK_FALSE (b.compare.canUndo());
    }
}

TEST_CASE ("each of A and B keeps its own preset name, through the session too")
{
    ConfineProcessor p;
    auto c = p.editorContext();
    const auto nameOf = [&c] (int i) { return c.presets.store().get (i).name; };
    c.presets.load (0);
    c.compare.select (confine::CompareSlots::Slot::b);
    CHECK (c.presets.currentName() == nameOf (0)); // B starts as a copy of A
    c.presets.load (3);
    c.compare.select (confine::CompareSlots::Slot::a);
    CHECK (c.presets.currentName() == nameOf (0));
    CHECK_FALSE (c.presets.isModified());

    juce::MemoryBlock state;
    p.getStateInformation (state);
    ConfineProcessor second;
    auto d = second.editorContext();
    second.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK (d.presets.currentName() == nameOf (0));
    d.compare.select (confine::CompareSlots::Slot::b);
    CHECK (d.presets.currentName() == nameOf (3));
    CHECK_FALSE (d.presets.isModified());
}

TEST_CASE ("the host is told of state that no parameter carries")
{
    struct Watch final : juce::AudioProcessorListener
    {
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override
        {
            told += d.nonParameterStateChanged ? 1 : 0;
        }
        int told = 0;
    } watch;
    ConfineProcessor p;
    p.addListener (&watch);
    auto c = p.editorContext();
    const auto tells = [&watch] (const std::function<void()>& action)
    {
        const int before = watch.told;
        action();
        return watch.told > before;
    };
    CHECK (tells ([&] { c.presets.setMixLocked (true); }));
    CHECK (tells ([&] { c.presets.load (1); }));
    CHECK (tells ([&] { c.compare.select (confine::CompareSlots::Slot::b); }));
    p.removeListener (&watch);
}

namespace
{
// Runs `action` when the host is first told that a gesture on `param` has ended.
struct AtGestureEnd final : juce::AudioProcessorParameter::Listener
{
    AtGestureEnd (juce::AudioProcessorParameter& p, std::function<void()> a) : parameter (p), action (std::move (a))
    {
        parameter.addListener (this);
    }
    ~AtGestureEnd() override { parameter.removeListener (this); }
    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int, bool starting) override
    {
        if (! starting && action)
            std::exchange (action, {}) ();
    }
    juce::AudioProcessorParameter& parameter;
    std::function<void()> action;
};

void makeTwoSlots (ConfineProcessor& p)
{
    auto c = p.editorContext();
    c.presets.load (0);
    c.compare.select (confine::CompareSlots::Slot::b);
    c.presets.load (3);
    c.compare.select (confine::CompareSlots::Slot::a);
}
}

TEST_CASE ("a state taken in the middle of an A/B switch is whole")
{
    ConfineProcessor p;
    makeTwoSlots (p);
    auto c = p.editorContext();
    const auto a = c.parameters.read();
    juce::MemoryBlock state;
    {
        const AtGestureEnd probe (c.parameters.parameter (confine::Param::preDelay),
                                  [&] { p.getStateInformation (state); });
        const AtGestureEnd other (c.parameters.parameter (confine::Param::size), [&] { if (state.isEmpty()) p.getStateInformation (state); });
        c.compare.select (confine::CompareSlots::Slot::b);
    }
    REQUIRE (! state.isEmpty());
    const auto b = c.parameters.read();

    ConfineProcessor second;
    auto d = second.editorContext();
    second.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK (d.compare.active() == confine::CompareSlots::Slot::b);
    CHECK (d.presets.currentName() == d.presets.store().get (3).name);
    for (std::size_t i = 0; i < confine::kNumParams; ++i)
        CHECK (d.parameters.read()[i] == Catch::Approx (b[i]).epsilon (1.0e-5));
    d.compare.select (confine::CompareSlots::Slot::a);
    CHECK (d.presets.currentName() == d.presets.store().get (0).name);
    for (std::size_t i = 0; i < confine::kNumParams; ++i)
        CHECK (d.parameters.read()[i] == Catch::Approx (a[i]).epsilon (1.0e-5));
}

TEST_CASE ("a session restored in the middle of an A/B switch is not overwritten")
{
    ConfineProcessor p;
    makeTwoSlots (p);
    auto c = p.editorContext();
    const auto a = c.parameters.read();
    juce::MemoryBlock saved;
    p.getStateInformation (saved);
    {
        const auto restore = [&] { p.setStateInformation (saved.getData(), static_cast<int> (saved.getSize())); };
        const AtGestureEnd probe (c.parameters.parameter (confine::Param::preDelay), restore);
        const AtGestureEnd other (c.parameters.parameter (confine::Param::size), restore);
        c.compare.select (confine::CompareSlots::Slot::b);
    }
    CHECK (c.compare.active() == confine::CompareSlots::Slot::a);
    CHECK (c.presets.currentName() == c.presets.store().get (0).name);
    for (std::size_t i = 0; i < confine::kNumParams; ++i)
        CHECK (c.parameters.read()[i] == Catch::Approx (a[i]).epsilon (1.0e-5));
}

// CONF-60: a session saved before the ducking existed comes back without it.
TEST_CASE ("a state without the ducking settings leaves them at their defaults")
{
    ConfineProcessor p;
    setReal (p, "duck", 80.0f);
    setReal (p, "duck_source", 1.0f);
    const juce::XmlElement old = [] {
        juce::XmlElement root ("Confine");
        root.setAttribute ("stateVersion", ConfineProcessor::kStateVersion);
        auto* e = root.createNewChildElement ("PARAM");
        e->setAttribute ("id", "decay");
        e->setAttribute ("value", "12.0");
        return root;
    }();
    juce::MemoryBlock state;
    juce::AudioProcessor::copyXmlToBinary (old, state);
    p.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK (real (p, "decay") == Catch::Approx (12.0));
    CHECK (real (p, "duck") == 0.0);
    CHECK (real (p, "duck_source") == 0.0);
}
