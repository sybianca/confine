// SPDX-License-Identifier: AGPL-3.0-only
// Tests of CONF-37.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <limits>
#include <thread>
#include <vector>

#include "Accessibility.h"
#include "CompareBar.h"
#include "CompareSlots.h"
#include "EditHistory.h"
#include "Layout.h"
#include "PluginProcessor.h"

using namespace confine;
namespace layout = confine::ui::layout;
using Slot = CompareSlots::Slot;

namespace
{
constexpr double kRelativeTolerance = 1.0e-6; // plan J3, read back of a value
constexpr int kRequiredSteps = 50;            // CONF-37

struct Fixture
{
    ConfineProcessor processor;
    ParameterSet set { processor.getAPVTS() };
    CompareSlots compare { set };

    double get (Param p) const { return set.get (p); }
};

ParameterValues with (ParameterValues v, Param p, double value)
{
    v[indexOf (p)] = value;
    return v;
}

void checkSame (const ParameterValues& a, const ParameterValues& b)
{
    for (std::size_t i = 0; i < kNumParams; ++i)
    {
        INFO (params::kAll[i].id);
        CHECK (a[i] == Catch::Approx (b[i]).epsilon (kRelativeTolerance));
    }
}

double decayOfStep (int i) { return 1.0 + 0.1 * i; }

juce::String throughText (const juce::XmlElement& xml) { return xml.toString(); }
} // namespace

TEST_CASE ("history: a step gives back the values before and after it")
{
    EditHistory history;
    const auto before = defaultValues();
    const auto after = with (before, Param::decay, 3.0);
    CHECK_FALSE (history.canUndo());
    CHECK_FALSE (history.undo (before).has_value());

    history.begin (before);
    history.end (after);
    REQUIRE (history.canUndo());
    CHECK_FALSE (history.canRedo());
    const auto undone = history.undo (after);
    REQUIRE (undone.has_value());
    CHECK (*undone == before);
    REQUIRE (history.canRedo());
    const auto redone = history.redo (*undone);
    REQUIRE (redone.has_value());
    CHECK (*redone == after);
}

TEST_CASE ("history: a step touches only the values it changed")
{
    EditHistory history;
    const auto before = defaultValues();
    history.begin (before);
    history.end (with (before, Param::decay, 3.0));

    // Mix moved since, outside any gesture (host automation).
    const auto current = with (with (before, Param::decay, 3.0), Param::mix, 90.0);
    const auto undone = history.undo (current);
    REQUIRE (undone.has_value());
    CHECK (*undone == with (before, Param::mix, 90.0));
}

TEST_CASE ("history: no step without a change, or for Bypass and Freeze alone")
{
    EditHistory history;
    const auto before = defaultValues();
    history.end (before); // no begin
    history.begin (before);
    history.end (before);
    history.begin (before);
    history.end (with (before, Param::bypass, 1.0));
    history.begin (before);
    history.end (with (before, Param::freeze, 1.0));
    CHECK_FALSE (history.canUndo());

    history.begin (before);
    history.end (with (before, Param::size, 500.0));
    CHECK (history.undo (with (before, Param::size, 500.0)).has_value());
    history.begin (before);
    history.end (with (before, Param::freeze, 1.0));
    CHECK (history.canRedo()); // an ignored action keeps redo
    history.begin (before);
    history.end (with (before, Param::mix, 50.0));
    CHECK_FALSE (history.canRedo()); // a recorded one clears it
    history.clear();
    CHECK_FALSE (history.canUndo());
    CHECK_FALSE (history.canRedo());
}

TEST_CASE ("history: keeps the last kDepth steps")
{
    static_assert (EditHistory::kDepth >= kRequiredSteps);
    EditHistory history;
    auto values = defaultValues();
    constexpr int kSteps = EditHistory::kDepth + 5;
    for (int i = 0; i < kSteps; ++i)
    {
        history.begin (values);
        values[indexOf (Param::decay)] = decayOfStep (i);
        history.end (values);
    }
    int undone = 0;
    while (const auto v = history.undo (values))
    {
        values = *v;
        ++undone;
    }
    CHECK (undone == EditHistory::kDepth);
    CHECK (values[indexOf (Param::decay)] == Catch::Approx (decayOfStep (4)));
}

TEST_CASE ("compare: undo and redo cover every gesture up to the depth, at least 50")
{
    Fixture f;
    std::vector<ParameterValues> states { f.set.read() };
    for (int i = 0; i < EditHistory::kDepth; ++i)
    {
        f.set.write (i % 2 == 0 ? Param::decay : Param::mix, i % 2 == 0 ? decayOfStep (i) : 0.5 * i);
        states.push_back (f.set.read());
    }
    for (int i = EditHistory::kDepth - 1; i >= 0; --i)
    {
        REQUIRE (f.compare.canUndo());
        f.compare.undo();
        checkSame (f.set.read(), states[static_cast<std::size_t> (i)]);
    }
    CHECK_FALSE (f.compare.canUndo());
    for (int i = 1; i <= EditHistory::kDepth; ++i)
    {
        REQUIRE (f.compare.canRedo());
        f.compare.redo();
        checkSame (f.set.read(), states[static_cast<std::size_t> (i)]);
    }
    CHECK_FALSE (f.compare.canRedo());
}

TEST_CASE ("compare: a drag and a grouped action are one step each")
{
    Fixture f;
    f.set.beginGesture (Param::size);
    f.set.set (Param::size, 400.0);
    f.set.set (Param::size, 500.0);
    f.set.endGesture (Param::size);
    {
        const ParameterSet::ScopedAction action (f.set);
        f.set.write (Param::mix, 60.0);
        f.set.write (Param::preDelaySync, 3.0);
    }
    f.compare.undo();
    CHECK (f.get (Param::mix) == Catch::Approx (35.0));
    CHECK (f.get (Param::preDelaySync) == Catch::Approx (0.0));
    CHECK (f.get (Param::size) == Catch::Approx (500.0));
    f.compare.undo();
    CHECK (f.get (Param::size) == Catch::Approx (320.0));
    CHECK_FALSE (f.compare.canUndo());
}

TEST_CASE ("compare: undo never moves Bypass or Freeze")
{
    Fixture f;
    f.set.write (Param::freeze, 1.0);
    f.set.write (Param::bypass, 1.0);
    CHECK_FALSE (f.compare.canUndo());
    {
        const ParameterSet::ScopedAction action (f.set); // a preset load releases Freeze
        f.set.write (Param::freeze, 0.0);
        f.set.write (Param::decay, 2.0);
    }
    f.compare.undo();
    CHECK (f.get (Param::decay) == Catch::Approx (8.0));
    CHECK (f.get (Param::freeze) < 0.5);
    CHECK (f.get (Param::bypass) > 0.5);
}

TEST_CASE ("compare: B starts as a copy of A and switching is not a step")
{
    Fixture f;
    CHECK (f.compare.active() == Slot::a);
    f.set.write (Param::decay, 3.0);
    f.compare.select (Slot::b);
    CHECK (f.compare.active() == Slot::b);
    CHECK (f.get (Param::decay) == Catch::Approx (3.0));
    CHECK_FALSE (f.compare.canUndo()); // B has its own history

    f.set.write (Param::decay, 5.0);
    f.compare.select (Slot::a);
    CHECK (f.get (Param::decay) == Catch::Approx (3.0));
    f.compare.select (Slot::a); // already there
    CHECK (f.get (Param::decay) == Catch::Approx (3.0));
    f.compare.select (Slot::b);
    CHECK (f.get (Param::decay) == Catch::Approx (5.0));

    f.compare.undo();
    CHECK (f.get (Param::decay) == Catch::Approx (3.0));
    CHECK_FALSE (f.compare.canUndo());
    f.compare.select (Slot::a);
    f.compare.undo();
    CHECK (f.get (Param::decay) == Catch::Approx (8.0));
    f.compare.select (Slot::b);
    CHECK (f.compare.canRedo());
    CHECK (f.get (Param::decay) == Catch::Approx (3.0));
}

TEST_CASE ("compare: Freeze and Bypass are common to A and B")
{
    Fixture f;
    f.compare.select (Slot::b);
    f.set.write (Param::freeze, 1.0);
    f.set.write (Param::bypass, 1.0);
    f.compare.select (Slot::a);
    CHECK (f.get (Param::freeze) > 0.5);
    CHECK (f.get (Param::bypass) > 0.5);
    f.set.write (Param::freeze, 0.0);
    f.compare.select (Slot::b);
    CHECK (f.get (Param::freeze) < 0.5);
}

TEST_CASE ("compare: undo or a switch during an open gesture keeps the history whole")
{
    Fixture f;
    f.set.write (Param::decay, 3.0);
    f.set.beginGesture (Param::mix); // a wheel run that has not closed yet
    f.set.set (Param::mix, 60.0);
    f.compare.undo();
    CHECK (f.get (Param::mix) == Catch::Approx (35.0));
    CHECK (f.get (Param::decay) == Catch::Approx (3.0));
    f.set.endGesture (Param::mix);
    CHECK (f.compare.canRedo());

    f.set.beginGesture (Param::mix);
    f.set.set (Param::mix, 70.0);
    f.compare.select (Slot::b);
    f.set.endGesture (Param::mix);
    CHECK_FALSE (f.compare.canUndo());
    f.compare.select (Slot::a);
    f.compare.undo();
    CHECK (f.get (Param::mix) == Catch::Approx (35.0));
}

TEST_CASE ("compare: A, B and the active slot are saved with the session")
{
    for (const auto active : { Slot::a, Slot::b })
    {
        Fixture first;
        first.set.write (Param::decay, 3.0);
        first.set.write (Param::size, 123.456);
        first.compare.select (Slot::b);
        first.set.write (Param::decay, 5.5);
        first.set.write (Param::highCut, 4321.0);
        first.compare.select (Slot::a);
        const auto a = first.set.read();
        first.compare.select (Slot::b);
        const auto b = first.set.read();
        first.compare.select (active);

        juce::MemoryBlock session;
        first.processor.getStateInformation (session);
        const auto saved = first.compare.save();
        REQUIRE (saved != nullptr);
        CHECK (saved->hasTagName (CompareSlots::kStateTag));
        const auto xml = juce::parseXML (throughText (*saved));
        REQUIRE (xml != nullptr);

        Fixture second;
        second.set.write (Param::mix, 80.0); // a history that the restore must empty
        second.processor.setStateInformation (session.getData(), static_cast<int> (session.getSize()));
        const auto live = second.set.read();
        second.compare.restore (xml.get());
        checkSame (second.set.read(), live); // restore writes no parameter
        CHECK (second.compare.active() == active);
        CHECK_FALSE (second.compare.canUndo());
        CHECK_FALSE (second.compare.canRedo());

        second.compare.select (active == Slot::a ? Slot::b : Slot::a);
        checkSame (second.set.read(), active == Slot::a ? b : a);
        second.compare.select (active);
        checkSame (second.set.read(), active == Slot::a ? a : b);
    }
}

TEST_CASE ("compare: B stays unmade through a save")
{
    Fixture first;
    const auto saved = first.compare.save();
    REQUIRE (saved != nullptr);
    Fixture second;
    second.compare.restore (saved.get());
    second.set.write (Param::decay, 2.0);
    second.compare.select (Slot::b);
    CHECK (second.get (Param::decay) == Catch::Approx (2.0));
}

TEST_CASE ("compare: restore of nothing or of another tag gives A, no B, no history")
{
    const juce::XmlElement other ("OTHER");
    for (const juce::XmlElement* xml : { static_cast<const juce::XmlElement*> (nullptr), &other })
    {
        Fixture f;
        f.compare.select (Slot::b);
        f.set.write (Param::decay, 5.0);
        f.compare.restore (xml);
        CHECK (f.compare.active() == Slot::a);
        CHECK_FALSE (f.compare.canUndo());
        f.compare.select (Slot::b);
        CHECK (f.get (Param::decay) == Catch::Approx (5.0)); // a fresh copy of the live values
    }
}

TEST_CASE ("compare: damaged values are clamped or replaced by the default")
{
    const auto xml = juce::parseXML (R"(<COMPARE active="a"><SLOT id="b" decay="1e9" size="-4" mix="abc"
        width="nan" output="" spread="12junk" density="40" freeze="1" bypass="1"/><SLOT id="z" decay="1"/></COMPARE>)");
    REQUIRE (xml != nullptr);
    Fixture f;
    f.set.write (Param::mix, 90.0);
    f.compare.restore (xml.get());
    f.compare.select (Slot::b);
    CHECK (f.get (Param::decay) == Catch::Approx (60.0));
    CHECK (f.get (Param::size) == Catch::Approx (10.0));
    CHECK (f.get (Param::mix) == Catch::Approx (35.0));
    CHECK (f.get (Param::width) == Catch::Approx (100.0));
    CHECK (f.get (Param::output) == Catch::Approx (0.0).margin (kRelativeTolerance));
    CHECK (f.get (Param::spread) == Catch::Approx (62.0));
    CHECK (f.get (Param::density) == Catch::Approx (40.0));
    CHECK (f.get (Param::freeze) < 0.5);
    CHECK (f.get (Param::bypass) < 0.5);
}

namespace
{
struct BarFixture : Fixture
{
    juce::TemporaryFile directory;
    PresetStore store { directory.getFile() };
    PresetSession presets { store, set };
    std::atomic<double> bpm { 120.0 };
    std::atomic<int> scale { layout::kDefaultScalePercent };
    ui::CompareBar bar { ui::Context { set, compare, presets, bpm, scale } };

    BarFixture()
    {
        bar.setBounds (layout::kCompareBar);
        bar.refresh();
    }

    juce::Button& button (const char* title)
    {
        juce::Button* found = nullptr;
        for (auto* child : bar.getChildren())
            if (auto* b = dynamic_cast<juce::Button*> (child); b != nullptr && b->getTitle() == title)
                found = b;
        INFO ("button " << title);
        REQUIRE (found != nullptr);
        return *found;
    }

    void press (const char* title, int keyCode = juce::KeyPress::returnKey)
    {
        auto& b = button (title);
        static_cast<juce::Component&> (b).keyPressed (juce::KeyPress (keyCode));
    }
};
} // namespace

TEST_CASE ("compare bar: buttons sit on the layout rectangles, in reading order, with names")
{
    BarFixture f;
    const auto origin = layout::kCompareBar.getPosition();
    CHECK (f.button ("Undo").getBounds() + origin == layout::kUndo);
    CHECK (f.button ("Redo").getBounds() + origin == layout::kRedo);
    const auto a = f.button ("Compare slot A").getBounds() + origin;
    const auto b = f.button ("Compare slot B").getBounds() + origin;
    CHECK (layout::kCompareAB.contains (a));
    CHECK (layout::kCompareAB.contains (b));
    CHECK (a.getWidth() == layout::kAbButtonWidth);
    CHECK (b.getWidth() == layout::kAbButtonWidth);
    CHECK (a.getRight() == b.getX());

    CHECK (f.bar.getExplicitFocusOrder() == ui::focus::undo);
    CHECK (f.button ("Undo").getExplicitFocusOrder() == ui::focus::undo);
    CHECK (f.button ("Redo").getExplicitFocusOrder() == ui::focus::redo);
    CHECK (f.button ("Compare slot A").getExplicitFocusOrder() == ui::focus::slotA);
    CHECK (f.button ("Compare slot B").getExplicitFocusOrder() == ui::focus::slotB);
}

TEST_CASE ("compare bar: Undo and Redo are disabled without a step and work from the keyboard")
{
    BarFixture f;
    CHECK_FALSE (f.button ("Undo").isEnabled());
    CHECK_FALSE (f.button ("Redo").isEnabled());
    f.set.write (Param::decay, 3.0);
    f.bar.refresh();
    CHECK (f.button ("Undo").isEnabled());
    f.press ("Undo");
    CHECK (f.get (Param::decay) == Catch::Approx (8.0));
    CHECK_FALSE (f.button ("Undo").isEnabled());
    CHECK (f.button ("Redo").isEnabled());
    f.press ("Redo", juce::KeyPress::spaceKey);
    CHECK (f.get (Param::decay) == Catch::Approx (3.0));
    CHECK_FALSE (f.button ("Redo").isEnabled());
}

TEST_CASE ("compare bar: A and B show and choose the active slot")
{
    BarFixture f;
    CHECK (f.button ("Compare slot A").getToggleState());
    CHECK_FALSE (f.button ("Compare slot B").getToggleState());
    f.press ("Compare slot B");
    CHECK (f.compare.active() == Slot::b);
    CHECK_FALSE (f.button ("Compare slot A").getToggleState());
    CHECK (f.button ("Compare slot B").getToggleState());

    f.compare.restore (nullptr); // the session changes under the window
    f.bar.refresh();
    CHECK (f.button ("Compare slot A").getToggleState());
}

TEST_CASE ("compare bar: the active slot and the disabled state are drawn")
{
    BarFixture f;
    const auto image = [&f] { return f.bar.createComponentSnapshot (f.bar.getLocalBounds()); };
    const auto origin = layout::kCompareBar.getPosition();
    const auto corner = [] (juce::Rectangle<int> r) { return r.getPosition().translated (4, 4); };
    const auto a = corner (f.button ("Compare slot A").getBounds());
    const auto b = corner (f.button ("Compare slot B").getBounds());
    CHECK (image().getPixelAt (a.x, a.y) == juce::Colour (0xffecedea));
    CHECK (image().getPixelAt (b.x, b.y).getAlpha() == 0);

    const auto brightest = [&] (juce::Rectangle<int> window)
    {
        const auto picture = image();
        const auto area = window - origin;
        int alpha = 0;
        for (int y = area.getY(); y < area.getBottom(); ++y)
            for (int x = area.getX(); x < area.getRight(); ++x)
                alpha = std::max (alpha, static_cast<int> (picture.getPixelAt (x, y).getAlpha()));
        return alpha;
    };
    const int disabled = brightest (layout::kUndo);
    f.set.write (Param::decay, 3.0);
    f.bar.refresh();
    CHECK (disabled > 0);
    CHECK (brightest (layout::kUndo) > disabled);
}

// A host may wait, inside a parameter callback, on a thread that is asking for the state.
TEST_CASE ("compare: no lock is held while the host is told of undo, redo or a switch")
{
    Fixture f;
    f.set.write (Param::decay, 3.0);
    f.compare.select (Slot::b);
    f.set.write (Param::decay, 5.0);

    struct Probe final : juce::AudioProcessorValueTreeState::Listener
    {
        explicit Probe (CompareSlots& c) : compare (c) {}
        void parameterChanged (const juce::String&, float) override
        {
            if (asking.joinable())
                return;
            asking = std::thread ([this] { compare.save(); done.signal(); });
            free = done.wait (2000);
        }
        CompareSlots& compare;
        juce::WaitableEvent done { true };
        std::thread asking;
        bool free = false;
    };

    const auto check = [&f] (const auto& action)
    {
        Probe probe (f.compare);
        f.processor.getAPVTS().addParameterListener ("decay", &probe);
        action();
        f.processor.getAPVTS().removeParameterListener ("decay", &probe);
        REQUIRE (probe.asking.joinable()); // the action did write
        probe.asking.join();
        CHECK (probe.free);
    };
    check ([&f] { f.compare.undo(); });
    check ([&f] { f.compare.redo(); });
    check ([&f] { f.compare.select (Slot::a); });
}

TEST_CASE ("undo and redo leave concurrent host automation alone", "[j3-regression]")
{
    Fixture f;
    const auto original = f.get (Param::spread);
    f.set.beginGesture (Param::spread);
    f.set.set (Param::spread, 25.0);
    auto& mix = f.set.parameter (Param::mix);
    mix.setValueNotifyingHost (mix.convertTo0to1 (80.0f));
    SECTION ("after mouse-up")
    {
        f.set.endGesture (Param::spread);
        f.compare.undo();
    }
    SECTION ("while the wheel gesture is still open")
    {
        f.compare.undo();
        f.set.endGesture (Param::spread);
    }
    SECTION ("after a round trip through slot B")
    {
        f.compare.select (Slot::b);
        f.set.endGesture (Param::spread);
        f.compare.select (Slot::a);
        f.compare.undo();
    }
    CHECK (f.get (Param::spread) == Catch::Approx (original));
    CHECK (f.get (Param::mix) == Catch::Approx (80.0));
    mix.setValueNotifyingHost (mix.convertTo0to1 (70.0f));
    f.compare.redo();
    CHECK (f.get (Param::spread) == Catch::Approx (25.0));
    CHECK (f.get (Param::mix) == Catch::Approx (70.0));
}
