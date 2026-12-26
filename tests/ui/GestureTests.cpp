// SPDX-License-Identifier: AGPL-3.0-only
// Tests of CONF-34 and CONF-38.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "Accessibility.h"
#include "ControlGesture.h"
#include "PluginProcessor.h"
#include "Strings.h"
#include "Tempo.h"
#include "ValueEntry.h"

using namespace confine;
using ui::ControlGesture;
using ui::parseEntry;

namespace
{
constexpr double kBpm = 120.0;
constexpr double kTolerance = 1.0e-4; // parameters are stored as float
constexpr int kQuarter = 9;           // sync choice "1/4"
constexpr int kDottedQuarter = 10;

// What the host is told.
struct Host final : juce::AudioProcessorListener
{
    int begins = 0, ends = 0;
    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int) override { ++begins; }
    void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int) override { ++ends; }
};

// What history is told: one action is one undo point.
struct History final : ParameterSet::GestureListener
{
    int began = 0, ended = 0;
    void gestureBegan (const ParameterValues&) override { ++began; }
    void gestureEnded (const ParameterValues&) override { ++ended; }
};

struct Fixture
{
    Fixture()
    {
        processor.addListener (&host);
        parameters.setListener (&history);
    }

    ~Fixture()
    {
        parameters.setListener (nullptr);
        processor.removeListener (&host);
    }

    // Sets up a value without counting it.
    void preset (Param p, double value)
    {
        parameters.write (p, value);
        host.begins = host.ends = history.began = history.ended = 0;
    }

    double normalised (Param p) const { return static_cast<double> (parameters.parameter (p).getValue()); }
    bool oneAction() const { return host.begins == 1 && host.ends == 1 && history.began == 1 && history.ended == 1; }
    bool noAction() const { return host.begins == 0 && host.ends == 0 && history.began == 0 && history.ended == 0; }

    ConfineProcessor processor;
    ParameterSet parameters { processor.getAPVTS() };
    Host host;
    History history;
};

// No message loop runs here: due timers are called by hand until the run has closed.
void letTheRunExpire (const ControlGesture& gesture)
{
    constexpr int kPollMs = 20, kDeadlineMs = 5000;
    for (int waited = 0; gesture.isActive() && waited < kDeadlineMs; waited += kPollMs)
    {
        juce::Thread::sleep (kPollMs);
        juce::Timer::callPendingTimersSynchronously();
    }
}

juce::String utf8 (const char* s) { return juce::String::fromUTF8 (s); }
} // namespace

//==============================================================================
// Drag

TEST_CASE ("180 px of drag cover the whole range, 1200 px with Shift")
{
    Fixture f;
    f.preset (Param::spread, 0.0);
    ControlGesture g (f.parameters, Param::spread);

    g.beginDrag (500.0f);
    g.drag (500.0f - ControlGesture::kDragRangePx / 2, false);
    CHECK (f.parameters.get (Param::spread) == Catch::Approx (50.0).margin (kTolerance));
    g.drag (500.0f - ControlGesture::kDragRangePx, false);
    CHECK (f.parameters.get (Param::spread) == Catch::Approx (100.0).margin (kTolerance));
    g.endDrag();

    f.preset (Param::spread, 0.0);
    g.beginDrag (2000.0f);
    g.drag (2000.0f - ControlGesture::kFineDragRangePx / 4, true);
    CHECK (f.parameters.get (Param::spread) == Catch::Approx (25.0).margin (kTolerance));
    g.endDrag();
}

TEST_CASE ("a drag follows the curve of the parameter and turns back at once from an end")
{
    Fixture f;
    f.preset (Param::size, 10.0);
    ControlGesture g (f.parameters, Param::size);

    g.beginDrag (0.0f);
    g.drag (-90.0f, false);
    CHECK (f.parameters.get (Param::size) == Catch::Approx (params::fromNormalized (infoOf (Param::size), 0.5)).margin (0.01));
    g.drag (-1000.0f, false);
    CHECK (f.parameters.get (Param::size) == Catch::Approx (2000.0));
    g.drag (-1000.0f + 18.0f, false);
    CHECK (f.normalised (Param::size) == Catch::Approx (0.9).margin (kTolerance));
    g.endDrag();
}

TEST_CASE ("pressing or releasing Shift during a drag does not jump")
{
    Fixture f;
    f.preset (Param::spread, 0.0);
    ControlGesture g (f.parameters, Param::spread);

    g.beginDrag (0.0f);
    g.drag (-18.0f, false);
    g.drag (-30.0f, true);
    CHECK (f.parameters.get (Param::spread) == Catch::Approx (11.0).margin (kTolerance));
    g.drag (-48.0f, false);
    CHECK (f.parameters.get (Param::spread) == Catch::Approx (21.0).margin (kTolerance));
    g.endDrag();
}

TEST_CASE ("a whole drag is one host gesture and one undo point")
{
    Fixture f;
    ControlGesture g (f.parameters, Param::mix);

    g.beginDrag (100.0f);
    CHECK (f.noAction());
    for (int i = 1; i <= 20; ++i)
        g.drag (100.0f - static_cast<float> (i), false);
    CHECK (g.isActive());
    CHECK (f.host.begins == 1);
    CHECK (f.host.ends == 0);
    g.endDrag();
    CHECK_FALSE (g.isActive());
    CHECK (f.oneAction());
}

TEST_CASE ("a click or a drag that changes nothing leaves no undo point")
{
    Fixture f;
    f.preset (Param::mix, 100.0);
    ControlGesture g (f.parameters, Param::mix);

    g.beginDrag (10.0f);
    g.endDrag();
    g.beginDrag (10.0f);
    g.drag (10.0f, false);
    g.drag (-40.0f, false); // already at the top
    g.endDrag();
    g.drag (-80.0f, false); // no drag is open any more
    CHECK (f.noAction());
}

TEST_CASE ("an open gesture is closed by close and by destruction")
{
    Fixture f;
    {
        ControlGesture g (f.parameters, Param::mix);
        g.beginDrag (0.0f);
        g.drag (-10.0f, false);
        g.close();
        CHECK_FALSE (g.isActive());
        CHECK (f.oneAction());
        g.beginDrag (0.0f);
        g.drag (-10.0f, false);
    }
    CHECK (f.host.ends == 2);
    CHECK (f.history.ended == 2);
}

//==============================================================================
// Wheel and arrows

TEST_CASE ("a wheel notch or arrow key moves 0.5 %, 0.075 % with Shift")
{
    Fixture f;
    f.preset (Param::spread, 50.0);
    ControlGesture g (f.parameters, Param::spread);

    g.nudge (1.0, false);
    CHECK (f.parameters.get (Param::spread) == Catch::Approx (50.5).margin (kTolerance));
    g.nudge (-2.0, false);
    CHECK (f.parameters.get (Param::spread) == Catch::Approx (49.5).margin (kTolerance));
    g.nudge (1.0, true);
    CHECK (f.parameters.get (Param::spread) == Catch::Approx (49.575).margin (kTolerance));
}

TEST_CASE ("fractional trackpad steps add up")
{
    Fixture f;
    f.preset (Param::decay, 8.0);
    ControlGesture g (f.parameters, Param::decay);
    const double start = f.normalised (Param::decay);

    for (int i = 0; i < 100; ++i)
        g.nudge (0.01, true);
    CHECK (f.normalised (Param::decay) == Catch::Approx (start + ControlGesture::kFineStep).margin (1.0e-6));
}

TEST_CASE ("a wheel run is one gesture that closes after the pause")
{
    Fixture f;
    ControlGesture g (f.parameters, Param::mix);

    for (int i = 0; i < 10; ++i)
        g.nudge (1.0, false);
    juce::Timer::callPendingTimersSynchronously(); // not due yet
    CHECK (g.isActive());
    CHECK (f.host.ends == 0);
    letTheRunExpire (g);
    CHECK_FALSE (g.isActive());
    CHECK (f.oneAction());

    g.nudge (1.0, false);
    letTheRunExpire (g);
    CHECK (f.host.begins == 2);
    CHECK (f.history.ended == 2);
}

TEST_CASE ("a wheel run is closed before another control acts, so each has its undo point")
{
    Fixture f;
    ControlGesture mix (f.parameters, Param::mix), width (f.parameters, Param::width);

    mix.nudge (1.0, false);
    width.nudge (1.0, false);
    CHECK_FALSE (mix.isActive());
    mix.beginDrag (0.0f);
    CHECK_FALSE (width.isActive());
    mix.endDrag();
    width.nudge (1.0, false);
    mix.commit (10.0);
    width.nudge (1.0, false);
    ControlGesture::closeAll (f.parameters);
    CHECK_FALSE (width.isActive());
    CHECK (f.history.began == 5);
    CHECK (f.history.ended == 5);
    CHECK (f.host.begins == 5);
}

TEST_CASE ("a wheel over another control does not break a drag")
{
    Fixture f;
    f.preset (Param::mix, 0.0);
    ControlGesture mix (f.parameters, Param::mix), width (f.parameters, Param::width);

    mix.beginDrag (0.0f);
    mix.drag (-18.0f, false);
    width.nudge (1.0, false);
    mix.drag (-36.0f, false);
    CHECK (mix.isActive());
    CHECK (f.parameters.get (Param::mix) == Catch::Approx (20.0).margin (kTolerance));
    CHECK (f.parameters.get (Param::width) == Catch::Approx (100.0));
}

//==============================================================================
// Double-click and typed value

TEST_CASE ("double-click goes back to the default, as one gesture")
{
    Fixture f;
    f.preset (Param::decay, 20.0);
    ControlGesture g (f.parameters, Param::decay);

    g.reset();
    CHECK (f.parameters.get (Param::decay) == Catch::Approx (8.0));
    CHECK (f.oneAction());
    g.reset();
    CHECK (f.oneAction()); // already there: no second undo point
}

TEST_CASE ("double-click on a synced time turns Sync off and keeps the milliseconds")
{
    Fixture f;
    f.preset (Param::size, 500.0);
    f.preset (Param::sizeSync, kQuarter);
    ControlGesture g (f.parameters, Param::size);

    g.reset();
    CHECK (f.parameters.get (Param::sizeSync) == Catch::Approx (0.0));
    CHECK (f.parameters.get (Param::size) == Catch::Approx (500.0));
    CHECK (f.oneAction());
}

TEST_CASE ("commit writes one whole gesture")
{
    Fixture f;
    ControlGesture g (f.parameters, Param::mix);
    g.commit (60.0);
    CHECK (f.parameters.get (Param::mix) == Catch::Approx (60.0));
    CHECK (f.oneAction());
}

//==============================================================================
// Synced times

TEST_CASE ("a synced knob turns through 14 notes of equal travel")
{
    Fixture f;
    f.preset (Param::preDelaySync, 1.0);
    ControlGesture g (f.parameters, Param::preDelay);
    constexpr float kPxPerNote = ControlGesture::kDragRangePx / ControlGesture::kNotes;

    CHECK (g.position() == Catch::Approx (0.0));
    g.beginDrag (0.0f);
    for (int note = 2; note <= ControlGesture::kNotes; ++note)
    {
        g.drag (-kPxPerNote * static_cast<float> (note - 1), false);
        CHECK (juce::roundToInt (f.parameters.get (Param::preDelaySync)) == note);
    }
    CHECK (g.position() == Catch::Approx (1.0));
    g.drag (-1000.0f, false);
    CHECK (juce::roundToInt (f.parameters.get (Param::preDelaySync)) == ControlGesture::kNotes);
    g.drag (1000.0f, false);
    CHECK (juce::roundToInt (f.parameters.get (Param::preDelaySync)) == 1); // never Off
    g.endDrag();
    CHECK (f.parameters.get (Param::preDelay) == Catch::Approx (40.0));
    CHECK (f.oneAction());
}

TEST_CASE ("one notch or arrow key moves a synced knob by one note, fractions add up")
{
    Fixture f;
    f.preset (Param::sizeSync, kQuarter);
    ControlGesture g (f.parameters, Param::size);

    g.nudge (1.0, false);
    CHECK (juce::roundToInt (f.parameters.get (Param::sizeSync)) == kDottedQuarter);
    g.nudge (-1.0, true);
    CHECK (juce::roundToInt (f.parameters.get (Param::sizeSync)) == kQuarter);
    g.close();
    for (int i = 0; i < 4; ++i)
        g.nudge (0.25, false);
    CHECK (juce::roundToInt (f.parameters.get (Param::sizeSync)) == kDottedQuarter);
}

TEST_CASE ("Sync changed during a drag: the gesture moves to the right parameter")
{
    Fixture f;
    ControlGesture g (f.parameters, Param::size);
    g.beginDrag (0.0f);
    g.drag (-10.0f, false);
    const double ms = f.parameters.get (Param::size);
    f.parameters.parameter (Param::sizeSync).setValueNotifyingHost (
        f.parameters.parameter (Param::sizeSync).convertTo0to1 (static_cast<float> (kQuarter)));
    g.drag (-10.0f - ControlGesture::kDragRangePx / ControlGesture::kNotes, false);
    g.endDrag();
    CHECK (juce::roundToInt (f.parameters.get (Param::sizeSync)) == kDottedQuarter);
    CHECK (f.parameters.get (Param::size) == Catch::Approx (ms));
    CHECK (f.host.begins == 2);
    CHECK (f.host.ends == 2);
}

TEST_CASE ("the dial position is read and written as one gesture")
{
    Fixture f;
    ControlGesture g (f.parameters, Param::size);

    CHECK (g.position() == Catch::Approx (f.normalised (Param::size)).margin (kTolerance));
    g.commitPosition (1.0);
    CHECK (f.parameters.get (Param::size) == Catch::Approx (2000.0));
    CHECK (f.oneAction());

    f.preset (Param::sizeSync, 1.0);
    g.commitPosition (1.0 / (ControlGesture::kNotes - 1));
    CHECK (juce::roundToInt (f.parameters.get (Param::sizeSync)) == 2);
    CHECK (f.oneAction());
}

//==============================================================================
// Typed values

TEST_CASE ("typed values: unit optional, comma or point")
{
    const struct
    {
        Param param;
        const char* text;
        double value;
    } cases[] {
        { Param::size, "1.2 s", 1200.0 },      { Param::size, "1,2s", 1200.0 },      { Param::size, "450", 450.0 },
        { Param::preDelay, " 80 MS ", 80.0 },  { Param::decay, "2,5", 2.5 },         { Param::decay, "\xe2\x88\x9e", 60.0 },
        { Param::decay, "inf", 60.0 },         { Param::modRate, "0,25 Hz", 0.25 },  { Param::highCut, "1,5 kHz", 1500.0 },
        { Param::highCut, "off", 20000.0 },    { Param::lowCut, "Off", 20.0 },       { Param::mix, "50%", 50.0 },
        { Param::modDepth, "12 cents", 12.0 }, { Param::output, "+3 dB", 3.0 },      { Param::output, "-6,5", -6.5 },
        { Param::shape, "Reverse 40", -40.0 }, { Param::size, "5000 ms", 2000.0 },
    };

    for (const auto& c : cases)
    {
        INFO (c.text);
        const auto writes = parseEntry (c.param, utf8 (c.text), defaultValues(), kBpm);
        REQUIRE (writes.has_value());
        REQUIRE (writes->size() == 1);
        CHECK (writes->front().param == c.param);
        CHECK (writes->front().value == Catch::Approx (c.value));
    }
}

TEST_CASE ("invalid text means nothing, so the old value is kept")
{
    for (const char* text : { "", "   ", "abc", "1.2 kg", "12 34", "ms", "nan", "1/65", "1/4 \xc2\xb7 500 ms" })
        for (const auto p : { Param::size, Param::preDelay, Param::mix, Param::decay })
        {
            INFO (text);
            CHECK_FALSE (parseEntry (p, utf8 (text), defaultValues(), kBpm).has_value());
        }
}

TEST_CASE ("a note typed on Pre-delay or Size chooses the note and so turns Sync on")
{
    for (const auto& [time, sync] : { std::pair { Param::preDelay, Param::preDelaySync }, std::pair { Param::size, Param::sizeSync } })
    {
        const auto writes = parseEntry (time, "1/4.", defaultValues(), kBpm);
        REQUIRE (writes.has_value());
        REQUIRE (writes->size() == 1);
        CHECK (writes->front().param == sync);
        CHECK (writes->front().value == Catch::Approx (kDottedQuarter));
    }
    CHECK_FALSE (parseEntry (Param::mix, "1/4", defaultValues(), kBpm).has_value());
}

TEST_CASE ("milliseconds typed on a synced knob pick the nearest note")
{
    auto current = defaultValues();
    current[indexOf (Param::sizeSync)] = 1.0;

    const auto at = [&current] (const char* text, double bpm)
    {
        const auto writes = parseEntry (Param::size, text, current, bpm);
        REQUIRE (writes.has_value());
        REQUIRE (writes->size() == 1);
        CHECK (writes->front().param == Param::sizeSync);
        return juce::roundToInt (writes->front().value);
    };

    CHECK (at ("500", kBpm) == kQuarter);
    CHECK (at ("0,74 s", kBpm) == kDottedQuarter);
    CHECK (at ("500 ms", 60.0) == 7); // 1/8 is 500 ms at 60 BPM
    CHECK_FALSE (parseEntry (Param::size, "abc", current, kBpm).has_value());
}

TEST_CASE ("among notes of equal duration, the current one wins, else the least halved")
{
    // At 60 BPM a 1/1 lasts 4 s: halved to 2 s, like 1/2.
    const double ms = tempo::noteDuration (11, 60.0, 10.0, 2000.0).ms;
    CHECK (ui::nearestNote (Param::size, ms, 60.0) == 11);
    CHECK (ui::nearestNote (Param::size, ms, 60.0, 13) == 13);
}

//==============================================================================
// The text field

TEST_CASE ("the entry field commits on Return or focus lost, once, and cancels on Escape")
{
    ui::ValueEntry entry;
    entry.setSize (80, 20);
    std::vector<juce::String> committed;
    int cancelled = 0;
    entry.onCommit = [&committed] (const juce::String& t) { committed.push_back (t); };
    entry.onCancel = [&cancelled] { ++cancelled; };
    auto* editor = dynamic_cast<juce::TextEditor*> (entry.getChildComponent (0));
    REQUIRE (editor != nullptr);
    CHECK_FALSE (entry.isOpen());

    entry.open ("320 ms", "New value for Size");
    CHECK (entry.isOpen());
    CHECK (editor->getText() == "320 ms");
    CHECK (editor->getHighlightedText() == "320 ms");
    CHECK (editor->getTitle() == "New value for Size");
    CHECK (editor->getBounds() == entry.getLocalBounds());

    editor->setText ("1.2 s");
    REQUIRE (editor->onReturnKey);
    editor->onReturnKey();
    CHECK_FALSE (entry.isOpen());
    REQUIRE (editor->onFocusLost);
    editor->onFocusLost();
    CHECK (committed == std::vector<juce::String> { "1.2 s" });

    entry.open ("1", "x");
    editor->onFocusLost();
    CHECK (committed.size() == 2);

    entry.open ("2", "x");
    REQUIRE (editor->onEscapeKey);
    editor->onEscapeKey();
    editor->onFocusLost();
    CHECK_FALSE (entry.isOpen());
    CHECK (cancelled == 1);
    CHECK (committed.size() == 2);

    entry.open ("3", "x");
    entry.close();
    editor->onFocusLost();
    CHECK (committed.size() == 2);
    CHECK (cancelled == 1);
}

//==============================================================================
// Screen readers and keyboard order (CONF-38)

TEST_CASE ("the focus order is the reading order, one place per control")
{
    const std::vector<Param> reading {
        Param::preDelay, Param::preDelaySync, Param::shape, Param::size, Param::sizeSync, Param::spread,
        Param::density, Param::decay, Param::freeze, Param::mix, Param::modRate, Param::modDepth,
        Param::lowDecay, Param::highDecay, Param::lowCut, Param::highCut, Param::width, Param::output,
        Param::swirl, Param::shimmer, Param::heat, Param::sweep, Param::sweepRate, Param::sweepRes
    };
    // No control for Bypass, nor yet for the ducking settings (CONF-62 puts them in the window).
    const std::vector<Param> hidden { Param::bypass, Param::duck, Param::duckSource, Param::duckThreshold, Param::duckRelease };
    REQUIRE (reading.size() + hidden.size() == kNumParams);
    int previous = ui::focus::presetBrowser;
    for (const auto p : reading)
    {
        INFO (infoOf (p).name);
        CHECK (ui::focusOrderOf (p) > previous);
        previous = ui::focusOrderOf (p);
    }
    CHECK (previous < ui::focus::resizeHandle);
    for (const auto p : hidden)
        CHECK (ui::focusOrderOf (p) == 0);
}

TEST_CASE ("the spoken value carries its unit, and the note of a synced time")
{
    auto v = defaultValues();
    CHECK (ui::spokenValue (Param::decay, v, kBpm) == "8.0 s");
    CHECK (ui::spokenValue (Param::size, v, kBpm) == "320 ms");
    CHECK (ui::spokenValue (Param::mix, v, kBpm) == "35 %");
    CHECK (ui::spokenValue (Param::output, v, kBpm) == "0.0 dB");
    v[indexOf (Param::decay)] = 60.0;
    CHECK (ui::spokenValue (Param::decay, v, kBpm) == utf8 (ui::strings::kInfinity));
    v[indexOf (Param::sizeSync)] = kDottedQuarter;
    CHECK (ui::spokenValue (Param::size, v, kBpm) == "1/4., 750 ms");
    CHECK (ui::spokenValue (Param::sizeSync, v, kBpm) == "1/4.");
    v[indexOf (Param::preDelaySync)] = 13.0; // 1/1 at 60 BPM: 4 s, halved to 2 s
    CHECK (ui::spokenValue (Param::preDelay, v, 60.0) == "1/1, 2.00 s");
}

TEST_CASE ("a knob is a slider with a name, a spoken value and steps")
{
    Fixture f;
    juce::Component knob;
    ControlGesture g (f.parameters, Param::size);
    std::atomic<double> bpm { kBpm };
    const auto handler = ui::makeKnobHandler (knob, Param::size, f.parameters, bpm,
                                              [&g] (double position) { g.commitPosition (position); });
    REQUIRE (handler != nullptr);
    CHECK (handler->getRole() == juce::AccessibilityRole::slider);
    CHECK (handler->getTitle() == "Size");

    auto* value = handler->getValueInterface();
    REQUIRE (value != nullptr);
    CHECK_FALSE (value->isReadOnly());
    CHECK (value->getCurrentValueAsString() == "320 ms");
    REQUIRE (value->getRange().isValid());
    CHECK (value->getRange().getMinimumValue() == Catch::Approx (0.0));
    CHECK (value->getRange().getMaximumValue() == Catch::Approx (1.0));
    CHECK (value->getRange().getInterval() == Catch::Approx (ControlGesture::kStep));
    CHECK (value->getCurrentValue() == Catch::Approx (f.normalised (Param::size)).margin (kTolerance));

    value->setValue (value->getCurrentValue() + value->getRange().getInterval()); // VoiceOver increment
    CHECK (f.oneAction());
    CHECK (value->getCurrentValue() == Catch::Approx (params::toNormalized (infoOf (Param::size), 320.0) + 0.005).margin (kTolerance));

    value->setValueAsString ("1,2 s");
    CHECK (f.parameters.get (Param::size) == Catch::Approx (1200.0));
    value->setValueAsString ("abc");
    CHECK (f.parameters.get (Param::size) == Catch::Approx (1200.0));

    f.preset (Param::sizeSync, kQuarter);
    bpm = 60.0;
    CHECK (value->getCurrentValueAsString() == "1/4, 1.00 s");
    CHECK (value->getRange().getInterval() == Catch::Approx (1.0 / (ControlGesture::kNotes - 1)));
    value->setValue (value->getCurrentValue() + value->getRange().getInterval());
    CHECK (juce::roundToInt (f.parameters.get (Param::sizeSync)) == kDottedQuarter);
    value->setValueAsString ("500");
    CHECK (juce::roundToInt (f.parameters.get (Param::sizeSync)) == 7);
}

TEST_CASE ("every knob has its parameter name as accessible name")
{
    Fixture f;
    std::atomic<double> bpm { kBpm };
    std::set<std::string> names;
    for (std::size_t i = 0; i < kNumParams; ++i)
    {
        juce::Component knob;
        const auto handler = ui::makeKnobHandler (knob, static_cast<Param> (i), f.parameters, bpm, [] (double) {});
        REQUIRE (handler != nullptr);
        CHECK (handler->getTitle() == utf8 (ui::strings::kParamNames[i]));
        CHECK (handler->getValueInterface()->getCurrentValueAsString().isNotEmpty());
        names.insert (handler->getTitle().toStdString());
    }
    CHECK (names.size() == kNumParams);
}

TEST_CASE ("a button is a toggle with a name and a state")
{
    juce::Component button;
    bool on = false;
    const auto handler = ui::makeToggleHandler (button, "Freeze", [&on] { return on; }, [&on] { on = ! on; });
    REQUIRE (handler != nullptr);
    CHECK (handler->getRole() == juce::AccessibilityRole::toggleButton);
    CHECK (handler->getTitle() == "Freeze");
    CHECK (handler->getCurrentState().isCheckable());
    CHECK_FALSE (handler->getCurrentState().isChecked());
    CHECK (handler->getCurrentState().isFocusable());

    CHECK (handler->getActions().invoke (juce::AccessibilityActionType::toggle));
    CHECK (on);
    CHECK (handler->getCurrentState().isChecked());
    CHECK (handler->getActions().invoke (juce::AccessibilityActionType::press));
    CHECK_FALSE (on);
}

TEST_CASE ("synced arrows reverse immediately after hitting a limit", "[j3-regression]")
{
    Fixture f;
    for (const int direction : { 1, -1 })
    {
        const int edge = direction > 0 ? ControlGesture::kNotes : 1;
        f.preset (Param::sizeSync, edge);
        ControlGesture g (f.parameters, Param::size);
        g.nudge (direction, false);
        g.nudge (-direction, false);
        CHECK (juce::roundToInt (f.parameters.get (Param::sizeSync)) == edge - direction);
    }
}
