// SPDX-License-Identifier: AGPL-3.0-only
// Tests of CONF-30.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <utility>
#include <vector>

#include "Accessibility.h"
#include "Knob.h"
#include "Layout.h"
#include "PluginProcessor.h"
#include "Strings.h"
#include "SyncButton.h"
#include "Tempo.h"
#include "Theme.h"
#include "ToggleButton.h"

using namespace confine;
namespace ui = confine::ui;
namespace layout = confine::ui::layout;
namespace theme = confine::ui::theme;

namespace
{
// What the host sees: gestures and value changes, per parameter.
struct HostSpy final : juce::AudioProcessorParameter::Listener
{
    explicit HostSpy (ParameterSet& s) : set (s)
    {
        for (std::size_t i = 0; i < kNumParams; ++i)
            set.parameter (static_cast<Param> (i)).addListener (this);
    }
    ~HostSpy() override
    {
        for (std::size_t i = 0; i < kNumParams; ++i)
            set.parameter (static_cast<Param> (i)).removeListener (this);
    }
    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int index, bool starting) override
    {
        if (starting)
            began.push_back (index);
        else
            ++ended;
    }
    bool only (Param p) const
    {
        return began.size() == 1 && ended == 1 && began.front() == set.parameter (p).getParameterIndex();
    }

    ParameterSet& set;
    std::vector<int> began;
    int ended = 0;
};

struct Fixture
{
    ~Fixture() { directory.deleteRecursively(); }

    double get (Param p) const { return set.get (p); }

    juce::File directory = juce::File::getSpecialLocation (juce::File::tempDirectory)
                               .getNonexistentChildFile ("confine-controls-test", {});
    ConfineProcessor processor;
    ParameterSet set { processor.getAPVTS() };
    CompareSlots compare { set };
    PresetStore store { directory };
    PresetSession session { store, set };
    std::atomic<double> bpm { 120.0 };
    std::atomic<int> scale { 100 };
    ui::Context context { set, compare, session, bpm, scale };
};

struct KnobUnderTest
{
    KnobUnderTest (Fixture& f, Param p, ui::Knob::Style style, layout::Rect cell) : knob (f.context, p, style)
    {
        knob.setBounds (cell);
        knob.onHighlight = [this] (Param which, bool on) { highlights.push_back ({ which, on }); };
        knob.onValueChanged = [this] { ++changes; };
    }

    ui::Knob knob;
    std::vector<std::pair<Param, bool>> highlights;
    int changes = 0;
};

juce::MouseEvent mouse (juce::Component& c, juce::Point<float> at, juce::Point<float> down, int clicks = 1,
                        int modifiers = juce::ModifierKeys::leftButtonModifier)
{
    const auto now = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (modifiers),
             juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
             juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX,
             juce::MouseInputSource::defaultTiltY, &c, &c, now, down, now, clicks, at != down };
}

juce::MouseEvent mouse (juce::Component& c, juce::Point<float> at) { return mouse (c, at, at); }

void click (juce::Component& c, juce::Point<float> at)
{
    c.mouseDown (mouse (c, at));
    c.mouseUp (mouse (c, at));
}

juce::Image snapshot (juce::Component& c) { return c.createComponentSnapshot (c.getLocalBounds()); }

bool differ (const juce::Image& a, const juce::Image& b)
{
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
            if (a.getPixelAt (x, y) != b.getPixelAt (x, y))
                return true;
    return false;
}

bool isNear (juce::Colour a, juce::Colour b)
{
    constexpr int kTolerance = 12;
    return std::abs (a.getRed() - b.getRed()) <= kTolerance && std::abs (a.getGreen() - b.getGreen()) <= kTolerance
        && std::abs (a.getBlue() - b.getBlue()) <= kTolerance;
}

int countPixels (const juce::Image& image, juce::Colour colour)
{
    int n = 0;
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x)
            if (isNear (image.getPixelAt (x, y), colour))
                ++n;
    return n;
}

// The point of the big dial's track at `proportion` of the sweep.
juce::Colour trackColour (const juce::Image& image, const juce::Component& knob, float proportion)
{
    namespace big = layout::bigKnob;
    const juce::Point<float> centre (static_cast<float> (knob.getWidth()) * 0.5f,
                                     static_cast<float> (big::kDialY) + big::kDialSize * 0.5f);
    const float angle = juce::degreesToRadians (layout::kKnobStartDegrees + layout::kKnobSweepDegrees * proportion);
    const auto p = centre + juce::Point<float> (std::cos (angle), std::sin (angle)) * big::kTrackRadius;
    return image.getPixelAt (juce::roundToInt (std::floor (p.x)), juce::roundToInt (std::floor (p.y)));
}

const juce::Point<float> kBigDial (56.0f, 58.0f);
const juce::Point<float> kBigValue (56.0f, 103.0f);
const juce::Point<float> kBigName (52.0f, 8.0f);

bool entryIsOpen (juce::Component& knob)
{
    for (auto* child : knob.getChildren())
        if (auto* entry = dynamic_cast<ui::ValueEntry*> (child))
            return entry->isOpen();
    return false;
}

// Rest, hover, drag (or press), keyboard focus, disabled: five different pictures. A knob being
// dragged is lit as when hovered (mockup) and shows the moving value.
void checkFiveStates (Fixture& f, ui::Control& c, juce::Point<float> at, juce::Point<float> dragTo)
{
    const double value = f.get (c.param());
    const auto rest = snapshot (c);
    c.mouseEnter (mouse (c, at));
    const auto hover = snapshot (c);
    c.mouseDown (mouse (c, at));
    c.mouseDrag (mouse (c, dragTo, at));
    const auto drag = snapshot (c);
    // Released outside, so that a button is not pressed.
    const juce::Point<float> outside (-20.0f, -20.0f);
    c.mouseUp (mouse (c, outside, at));
    c.mouseExit (mouse (c, outside));
    f.set.write (c.param(), value); // the other states are compared at the value of rest
    c.refresh();
    c.focusLost (juce::Component::focusChangedByMouseClick);
    c.focusGained (juce::Component::focusChangedByTabKey);
    const auto focus = snapshot (c);
    c.focusLost (juce::Component::focusChangedByTabKey);
    c.setEnabled (false);
    const auto disabled = snapshot (c);
    c.setEnabled (true);

    const std::vector<juce::Image> states { rest, hover, drag, focus, disabled };
    for (std::size_t i = 0; i < states.size(); ++i)
        for (std::size_t j = i + 1; j < states.size(); ++j)
        {
            INFO ("states " << i << " and " << j);
            CHECK (differ (states[i], states[j]));
        }
}
} // namespace

TEST_CASE ("knobs show the value texts of the mockup at the defaults")
{
    Fixture f;
    const std::vector<std::pair<Param, const char*>> expected {
        { Param::preDelay, "40 ms" }, { Param::shape, "Direct" },   { Param::size, "320 ms" },
        { Param::spread, "62 %" },    { Param::density, "80 %" },   { Param::decay, "8.0 s" },
        { Param::mix, "35 %" },       { Param::modRate, "0.30 Hz" }, { Param::modDepth, "8 cents" },
        { Param::lowDecay, "80 %" },  { Param::highDecay, "50 %" }, { Param::lowCut, "Off" },
        { Param::highCut, "Off" },    { Param::width, "100 %" },    { Param::output, "0.0 dB" } };
    for (const auto& [param, text] : expected)
    {
        const ui::Knob knob (f.context, param, ui::Knob::Style::big);
        CHECK (knob.param() == param);
        CHECK (knob.valueText() == juce::String (text));
        CHECK_FALSE (knob.isEndless());
    }
}

TEST_CASE ("infinite Decay is shown in orange with the infinity sign")
{
    Fixture f;
    KnobUnderTest k (f, Param::decay, ui::Knob::Style::big, layout::kDecayCell);
    CHECK (countPixels (snapshot (k.knob), theme::kEndless) == 0);
    f.set.write (Param::decay, 60.0);
    k.knob.refresh();
    CHECK (k.knob.isEndless());
    CHECK (k.knob.valueText() == ui::text (ui::strings::kInfinity));
    CHECK (countPixels (snapshot (k.knob), theme::kEndless) > 0);
    CHECK (countPixels (snapshot (k.knob), theme::kEffect) == 0);
}

TEST_CASE ("a synced time shows its note and real duration and follows the tempo")
{
    Fixture f;
    KnobUnderTest k (f, Param::size, ui::Knob::Style::big, layout::kSizeCell);
    f.set.write (Param::sizeSync, 9.0); // 1/4
    k.knob.refresh();
    CHECK (k.knob.valueText() == ui::text ("1/4 \xc2\xb7 500 ms"));
    f.bpm = 90.0;
    k.knob.refresh();
    CHECK (k.knob.valueText() == ui::text ("1/4 \xc2\xb7 667 ms"));

    for (const double bpm : { 40.0, 120.0, 400.0 })
        for (int note = 1; note < static_cast<int> (params::kSyncNames.size()); ++note)
        {
            f.bpm = bpm;
            f.set.write (Param::sizeSync, note);
            k.knob.refresh();
            const auto& info = infoOf (Param::size);
            const auto ms = tempo::noteDuration (note, bpm, info.min, info.max).ms;
            CHECK (k.knob.valueText().startsWith (juce::String (params::kSyncNames[static_cast<std::size_t> (note)].data())));
            CHECK (k.knob.valueText().endsWith (juce::String (params::toText (info, ms))));
        }
}

TEST_CASE ("the arc starts at the left end, or at the centre of a two-sided range")
{
    Fixture f;
    KnobUnderTest mix (f, Param::mix, ui::Knob::Style::big, layout::kMixCell);
    auto image = snapshot (mix.knob);
    CHECK (isNear (trackColour (image, mix.knob, 0.2f), theme::kEffect));
    CHECK (isNear (trackColour (image, mix.knob, 0.6f), theme::kKnobTrack));

    KnobUnderTest shape (f, Param::shape, ui::Knob::Style::big, layout::kShapeCell);
    CHECK (countPixels (snapshot (shape.knob), theme::kEffect) == 0);
    f.set.write (Param::shape, -60.0); // 0.2 of the range
    shape.knob.refresh();
    image = snapshot (shape.knob);
    CHECK (isNear (trackColour (image, shape.knob, 0.35f), theme::kEffect));
    CHECK (isNear (trackColour (image, shape.knob, 0.1f), theme::kKnobTrack));
    CHECK (isNear (trackColour (image, shape.knob, 0.65f), theme::kKnobTrack));

    KnobUnderTest output (f, Param::output, ui::Knob::Style::big, layout::kMixCell);
    CHECK (countPixels (snapshot (output.knob), theme::kEffect) == 0);
}

TEST_CASE ("big and small knobs have five distinct states")
{
    Fixture f;
    KnobUnderTest big (f, Param::density, ui::Knob::Style::big, layout::kDensityCell);
    checkFiveStates (f, big.knob, kBigDial, kBigDial.translated (0.0f, -40.0f));
    KnobUnderTest small (f, Param::width, ui::Knob::Style::small, layout::kWidthCell);
    checkFiveStates (f, small.knob, { 18.0f, 18.0f }, { 18.0f, -22.0f });
}

TEST_CASE ("Freeze and Sync have five distinct states, off and on")
{
    Fixture f;
    ui::ToggleButton freeze (f.context, Param::freeze);
    freeze.setBounds (layout::kFreezeCell);
    ui::SyncButton sync (f.context, Param::sizeSync);
    sync.setBounds (layout::kSizeSync);

    for (int pass = 0; pass < 2; ++pass)
    {
        const juce::Point<float> button (57.0f, 58.0f), pill (23.0f, 12.0f);
        checkFiveStates (f, freeze, button, button.translated (1.0f, 0.0f));
        checkFiveStates (f, sync, pill, pill.translated (1.0f, 0.0f));
        freeze.press();
        sync.press();
    }
}

TEST_CASE ("hover, keyboard focus and drag light the control; a mouse click does not keep it lit")
{
    Fixture f;
    KnobUnderTest k (f, Param::spread, ui::Knob::Style::big, layout::kSpreadCell);
    using Events = std::vector<std::pair<Param, bool>>;
    const Events once { { Param::spread, true }, { Param::spread, false } };
    const auto rest = snapshot (k.knob);

    k.knob.mouseEnter (mouse (k.knob, kBigDial));
    k.knob.mouseExit (mouse (k.knob, kBigDial));
    CHECK (k.highlights == once);

    k.highlights.clear();
    k.knob.focusGained (juce::Component::focusChangedByTabKey);
    k.knob.focusLost (juce::Component::focusChangedByTabKey);
    CHECK (k.highlights == once);

    k.highlights.clear();
    k.knob.focusGained (juce::Component::focusChangedByMouseClick);
    CHECK (k.highlights.empty());
    CHECK_FALSE (differ (rest, snapshot (k.knob)));
    k.knob.focusLost (juce::Component::focusChangedByMouseClick);

    k.knob.mouseEnter (mouse (k.knob, kBigDial));
    k.knob.mouseDown (mouse (k.knob, kBigDial));
    k.knob.mouseDrag (mouse (k.knob, kBigDial.translated (0.0f, -90.0f), kBigDial));
    k.knob.mouseExit (mouse (k.knob, { -10.0f, -10.0f }));
    CHECK (k.highlights == Events { { Param::spread, true } });
    k.knob.mouseUp (mouse (k.knob, { -10.0f, -10.0f }, kBigDial));
    CHECK (k.highlights == once);
}

TEST_CASE ("drag, wheel, arrows and double-click reach the gesture rules")
{
    Fixture f;
    KnobUnderTest k (f, Param::spread, ui::Knob::Style::big, layout::kSpreadCell);
    {
        HostSpy host (f.set);
        click (k.knob, kBigDial);
        CHECK (host.began.empty()); // a click alone is not an edit

        k.knob.mouseDown (mouse (k.knob, kBigDial));
        k.knob.mouseDrag (mouse (k.knob, kBigDial.translated (0.0f, -18.0f), kBigDial));
        k.knob.mouseUp (mouse (k.knob, kBigDial.translated (0.0f, -18.0f), kBigDial));
        CHECK (f.get (Param::spread) == Catch::Approx (72.0).margin (0.1)); // 18 of 180 px
        CHECK (host.only (Param::spread));
        CHECK (k.changes > 0);
        CHECK (k.knob.valueText() == "72 %");
    }

    const auto before = f.get (Param::spread);
    CHECK (k.knob.keyPressed (juce::KeyPress (juce::KeyPress::upKey)));
    CHECK (f.get (Param::spread) == Catch::Approx (before + 0.5).margin (0.01));
    CHECK (k.knob.keyPressed (juce::KeyPress (juce::KeyPress::leftKey)));
    CHECK (f.get (Param::spread) == Catch::Approx (before).margin (0.01));
    CHECK_FALSE (k.knob.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey))); // left to the host

    juce::MouseWheelDetails wheel {};
    wheel.deltaY = 0.1f;
    k.knob.mouseWheelMove (mouse (k.knob, kBigDial), wheel);
    CHECK (f.get (Param::spread) == Catch::Approx (before + 0.5).margin (0.01));

    k.knob.mouseDoubleClick (mouse (k.knob, kBigDial, kBigDial, 2));
    CHECK (f.get (Param::spread) == Catch::Approx (62.0));
    CHECK (k.knob.valueText() == "62 %");
}

TEST_CASE ("a disabled knob ignores mouse and keys")
{
    Fixture f;
    KnobUnderTest k (f, Param::spread, ui::Knob::Style::big, layout::kSpreadCell);
    k.knob.setEnabled (false);
    HostSpy host (f.set);
    k.knob.mouseDown (mouse (k.knob, kBigDial));
    k.knob.mouseDrag (mouse (k.knob, kBigDial.translated (0.0f, -90.0f), kBigDial));
    k.knob.mouseUp (mouse (k.knob, kBigDial.translated (0.0f, -90.0f), kBigDial));
    click (k.knob, kBigValue);
    k.knob.mouseDoubleClick (mouse (k.knob, kBigDial, kBigDial, 2));
    CHECK_FALSE (k.knob.keyPressed (juce::KeyPress (juce::KeyPress::upKey)));
    CHECK (host.began.empty());
    CHECK_FALSE (entryIsOpen (k.knob));
}

TEST_CASE ("a click on the value opens the entry field, a drag from it does not")
{
    Fixture f;
    KnobUnderTest k (f, Param::decay, ui::Knob::Style::big, layout::kDecayCell);
    click (k.knob, kBigDial);
    CHECK_FALSE (entryIsOpen (k.knob));
    k.knob.mouseDown (mouse (k.knob, kBigValue));
    k.knob.mouseDrag (mouse (k.knob, kBigValue.translated (0.0f, -30.0f), kBigValue));
    k.knob.mouseUp (mouse (k.knob, kBigValue.translated (0.0f, -30.0f), kBigValue));
    CHECK_FALSE (entryIsOpen (k.knob));
    click (k.knob, kBigValue);
    CHECK (entryIsOpen (k.knob));
}

TEST_CASE ("a click on the Mix name locks Mix and shows a padlock")
{
    Fixture f;
    KnobUnderTest k (f, Param::mix, ui::Knob::Style::big, layout::kMixCell);
    const auto unlocked = snapshot (k.knob);
    click (k.knob, kBigName);
    CHECK (f.session.isMixLocked());
    k.knob.refresh();
    CHECK (differ (unlocked, snapshot (k.knob)));
    click (k.knob, kBigName);
    CHECK_FALSE (f.session.isMixLocked());

    KnobUnderTest other (f, Param::decay, ui::Knob::Style::big, layout::kDecayCell);
    click (other.knob, kBigName);
    CHECK_FALSE (f.session.isMixLocked());
}

TEST_CASE ("Freeze is one gesture per press, by mouse, Space or Return")
{
    Fixture f;
    ui::ToggleButton freeze (f.context, Param::freeze);
    freeze.setBounds (layout::kFreezeCell);
    int changes = 0;
    freeze.onValueChanged = [&changes] { ++changes; };
    const juce::Point<float> button (57.0f, 58.0f), title (57.0f, 8.0f);
    CHECK (freeze.param() == Param::freeze);
    CHECK_FALSE (freeze.isEndless());
    CHECK (countPixels (snapshot (freeze), theme::kEndless) == 0);
    {
        HostSpy host (f.set);
        click (freeze, button);
        CHECK (f.get (Param::freeze) > 0.5);
        CHECK (host.only (Param::freeze));
    }
    CHECK (freeze.isEndless());
    CHECK (countPixels (snapshot (freeze), theme::kEndless) > 1000);
    CHECK (freeze.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)));
    CHECK (f.get (Param::freeze) < 0.5);
    CHECK (freeze.keyPressed (juce::KeyPress (juce::KeyPress::returnKey)));
    CHECK (f.get (Param::freeze) > 0.5);
    CHECK (changes == 3);
    CHECK_FALSE (freeze.keyPressed (juce::KeyPress (juce::KeyPress::upKey)));

    click (freeze, title);
    freeze.mouseDown (mouse (freeze, button));
    freeze.mouseUp (mouse (freeze, { -10.0f, -10.0f }, button));
    freeze.setEnabled (false);
    click (freeze, button);
    CHECK_FALSE (freeze.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)));
    CHECK (changes == 3);
}

TEST_CASE ("Sync writes only the note, keeps the time and comes back to the last note")
{
    Fixture f;
    ui::SyncButton sync (f.context, Param::sizeSync);
    sync.setBounds (layout::kSizeSync);
    int changes = 0;
    sync.onValueChanged = [&changes] { ++changes; };
    CHECK (sync.param() == Param::sizeSync);
    CHECK_FALSE (sync.isOn());
    {
        HostSpy host (f.set);
        click (sync, { 23.0f, 12.0f });
        CHECK (host.only (Param::sizeSync));
    }
    CHECK (sync.isOn());
    CHECK (f.get (Param::sizeSync) == Catch::Approx (8.0)); // 1/8. = 375 ms, nearest to 320 ms at 120 BPM
    CHECK (f.get (Param::size) == Catch::Approx (320.0));
    CHECK (changes == 1);
    sync.press();
    CHECK_FALSE (sync.isOn());
    CHECK (f.get (Param::size) == Catch::Approx (320.0));

    f.set.write (Param::sizeSync, 11.0); // chosen elsewhere: 1/2
    sync.refresh();
    sync.press();
    CHECK_FALSE (sync.isOn());
    CHECK (sync.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)));
    CHECK (f.get (Param::sizeSync) == Catch::Approx (11.0));
    CHECK (sync.keyPressed (juce::KeyPress (juce::KeyPress::returnKey)));
    CHECK_FALSE (sync.isOn());
}

TEST_CASE ("the first note of Sync is the nearest one that fits without halving")
{
    Fixture f;
    ui::SyncButton preDelay (f.context, Param::preDelaySync);
    f.set.write (Param::preDelay, 0.0);
    preDelay.press();
    CHECK (f.get (Param::preDelaySync) == Catch::Approx (1.0)); // 1/64

    ui::SyncButton size (f.context, Param::sizeSync);
    f.set.write (Param::size, 2000.0);
    size.press();
    CHECK (f.get (Param::sizeSync) == Catch::Approx (13.0)); // 1/1, not the halved 1/1. or a longer one
}

TEST_CASE ("Sync reports its own parameter")
{
    Fixture f;
    ui::SyncButton sync (f.context, Param::preDelaySync);
    std::vector<std::pair<Param, bool>> seen;
    sync.onHighlight = [&seen] (Param p, bool on) { seen.push_back ({ p, on }); };
    sync.mouseEnter (mouse (sync, { 5.0f, 5.0f }));
    sync.mouseExit (mouse (sync, { 5.0f, 5.0f }));
    sync.focusGained (juce::Component::focusChangedByTabKey);
    sync.focusLost (juce::Component::focusChangedByTabKey);
    CHECK (seen == std::vector<std::pair<Param, bool>> { { Param::preDelaySync, true }, { Param::preDelaySync, false },
                                                         { Param::preDelaySync, true }, { Param::preDelaySync, false } });
}

TEST_CASE ("typed text writes once, an untouched field writes nothing")
{
    Fixture f;
    KnobUnderTest k (f, Param::size, ui::Knob::Style::big, layout::kSizeCell);
    ui::ValueEntry* entry = nullptr;
    for (auto* child : k.knob.getChildren())
        if (auto* found = dynamic_cast<ui::ValueEntry*> (child))
            entry = found;
    REQUIRE (entry != nullptr);
    f.set.write (Param::size, 320.4); // shown rounded, as "320 ms"
    k.knob.refresh();
    {
        HostSpy host (f.set);
        click (k.knob, kBigValue);
        entry->onCommit ("320 ms");
        CHECK (host.began.empty());
        CHECK_FALSE (entryIsOpen (k.knob));
        click (k.knob, kBigValue);
        entry->onCommit ("1,5 s");
        CHECK (host.only (Param::size));
        CHECK (f.get (Param::size) == Catch::Approx (1500.0));
        CHECK (k.knob.valueText() == "1.50 s");
        CHECK (k.changes == 1);
    }
    click (k.knob, kBigValue);
    entry->onCommit ("1/4");
    CHECK (f.get (Param::sizeSync) == Catch::Approx (9.0));
    CHECK (f.get (Param::size) == Catch::Approx (1500.0));
}

TEST_CASE ("the dial of a synced time counts notes")
{
    Fixture f;
    KnobUnderTest k (f, Param::size, ui::Knob::Style::big, layout::kSizeCell);
    f.set.write (Param::sizeSync, 1.0); // 1/64: the left end
    k.knob.refresh();
    CHECK (countPixels (snapshot (k.knob), theme::kEffect) == 0);
    f.set.write (Param::sizeSync, 14.0); // 1/1.: the right end
    k.knob.refresh();
    CHECK (isNear (trackColour (snapshot (k.knob), k.knob, 0.97f), theme::kEffect));
}

TEST_CASE ("controls: a double click on the Mix name leaves the lock as it was")
{
    Fixture f;
    KnobUnderTest k (f, Param::mix, ui::Knob::Style::big, layout::kMixCell);
    const juce::Point<float> name (static_cast<float> (k.knob.getWidth()) * 0.5f,
                                   static_cast<float> (layout::bigKnob::kLabelY + layout::bigKnob::kLabelHeight / 2));
    click (k.knob, name);
    CHECK (f.session.isMixLocked());
    k.knob.mouseDown (mouse (k.knob, name, name, 2));
    k.knob.mouseDoubleClick (mouse (k.knob, name, name, 2));
    k.knob.mouseUp (mouse (k.knob, name, name, 2));
    CHECK_FALSE (f.session.isMixLocked());
}

TEST_CASE ("controls: Depth shows what is really obtained when it falls a cent short")
{
    Fixture f;
    KnobUnderTest k (f, Param::modDepth, ui::Knob::Style::small, layout::kDepthCell);
    f.set.write (Param::modRate, 0.5);
    f.set.write (Param::modDepth, 8.0);
    k.knob.refresh();
    CHECK (k.knob.valueText() == "8 cents");
    f.set.write (Param::modRate, 0.01);
    f.set.write (Param::modDepth, 50.0);
    k.knob.refresh();
    CHECK (k.knob.valueText().startsWith (juce::String::fromUTF8 ("50 \xe2\x86\x92 ")));
    CHECK (k.knob.valueText().endsWith (" ct"));
}

TEST_CASE ("controls: the Mix lock turns from the keyboard and from a screen reader")
{
    Fixture f;
    KnobUnderTest k (f, Param::mix, ui::Knob::Style::big, layout::kMixCell);
    CHECK (k.knob.keyPressed (juce::KeyPress ('L', juce::ModifierKeys(), 'l')));
    CHECK (f.session.isMixLocked());
    const auto handler = k.knob.createAccessibilityHandler();
    CHECK (handler->getActions().invoke (juce::AccessibilityActionType::toggle));
    CHECK_FALSE (f.session.isMixLocked());

    KnobUnderTest other (f, Param::width, ui::Knob::Style::small, layout::kWidthCell);
    CHECK_FALSE (other.knob.keyPressed (juce::KeyPress ('L', juce::ModifierKeys(), 'l')));
}

TEST_CASE ("controls: Depth opens its field with the set value and speaks the obtained one")
{
    Fixture f;
    f.set.write (Param::modRate, 0.01);
    f.set.write (Param::modDepth, 50.0);
    KnobUnderTest k (f, Param::modDepth, ui::Knob::Style::small, layout::kDepthCell);
    k.knob.refresh();
    click (k.knob, { static_cast<float> (layout::smallKnob::kTextX + 8),
                     static_cast<float> (layout::smallKnob::kLineHeight * 3 / 2) });
    juce::TextEditor* field = nullptr;
    for (auto* c : k.knob.getChildren())
        for (auto* inner : c->getChildren())
            if (auto* found = dynamic_cast<juce::TextEditor*> (inner))
                field = found;
    REQUIRE (field != nullptr);
    CHECK (field->getText() == "50 cents");
    CHECK (ui::spokenValue (Param::modDepth, f.set.read(), 120.0).contains ("obtained"));
}
