// SPDX-License-Identifier: AGPL-3.0-only
// Tests of CONF-31: composition of the window, comparison with docs/ui/default.png, scaling, remembered
// size and synced durations. Set CONFINE_SNAPSHOT_DIR to also get PNG pictures of the window.
#include <algorithm>
#include <cmath>
#include <optional>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ControlGesture.h"
#include "DuckMeter.h"
#include "Editor.h"
#include "Knob.h"
#include "Layout.h"
#include "MainView.h"
#include "SourceSwitch.h"
#include "PluginProcessor.h"
#include "Strings.h"
#include "ValueEntry.h"
#include "Tempo.h"
#include "Theme.h"

using namespace confine;
using namespace confine::ui;

namespace
{
constexpr float kMockupScale = 2.0f;      // docs/ui/*.png are Retina captures
constexpr float kTolerancePx = 2.0f;      // at 100 %
constexpr int kInkThreshold = 24;         // summed RGB difference from the background
constexpr int kNotes = 14;

struct Fixture
{
    juce::TemporaryFile presets, settings;
    ConfineProcessor processor;
    ParameterSet parameters { processor.getAPVTS() };
    CompareSlots compare { parameters };
    PresetStore store { presets.getFile() };
    PresetSession session { store, parameters };
    std::atomic<double> bpm { 120.0 };
    std::atomic<int> scale { 0 }; // 0: the session holds no size
    Context context { parameters, compare, session, bpm, scale };

    std::unique_ptr<Editor> open() { return std::make_unique<Editor> (processor, context, settings.getFile()); }
};

template <typename T>
T* child (const juce::Component& parent)
{
    for (auto* c : parent.getChildren())
        if (auto* found = dynamic_cast<T*> (c))
            return found;
    return nullptr;
}

Control* control (const juce::Component& view, Param p)
{
    for (auto* c : view.getChildren())
        if (auto* found = dynamic_cast<Control*> (c))
            if (found->param() == p)
                return found;
    return nullptr;
}

juce::Image mockup()
{
    const auto root = juce::File (juce::String::fromUTF8 (__FILE__)).getParentDirectory()
                          .getParentDirectory().getParentDirectory();
    return juce::ImageFileFormat::loadFrom (root.getChildFile ("docs/ui/default.png"));
}

// Bounds of what is drawn in `area` (100 % coordinates), from an image captured at kMockupScale. The
// colour of the top-left pixel of the area is the background.
std::optional<juce::Rectangle<float>> ink (const juce::Image& image, juce::Rectangle<int> area)
{
    const auto pixels = (area.toFloat() * kMockupScale).toNearestInt();
    const auto background = image.getPixelAt (pixels.getX(), pixels.getY());
    juce::Rectangle<int> found;
    for (int y = pixels.getY(); y < pixels.getBottom(); ++y)
        for (int x = pixels.getX(); x < pixels.getRight(); ++x)
        {
            const auto c = image.getPixelAt (x, y);
            const int difference = std::abs (c.getRed() - background.getRed())
                                   + std::abs (c.getGreen() - background.getGreen())
                                   + std::abs (c.getBlue() - background.getBlue());
            if (difference > kInkThreshold)
                found = found.isEmpty() ? juce::Rectangle<int> (x, y, 1, 1) : found.getUnion ({ x, y, 1, 1 });
        }
    if (found.isEmpty())
        return std::nullopt;
    return found.toFloat() / kMockupScale;
}

void checkSameInk (const juce::Image& window, const juce::Image& reference, juce::Rectangle<int> area,
                   const juce::String& what)
{
    INFO (what.toStdString() << " in " << area.toString().toStdString());
    const auto got = ink (window, area);
    const auto expected = ink (reference, area);
    REQUIRE (expected.has_value());
    CHECK (got.has_value());
    if (! got)
        return;
    INFO ("got " << got->toString().toStdString() << ", mockup " << expected->toString().toStdString());
    CHECK (std::abs (got->getX() - expected->getX()) <= kTolerancePx);
    CHECK (std::abs (got->getY() - expected->getY()) <= kTolerancePx);
    CHECK (std::abs (got->getRight() - expected->getRight()) <= kTolerancePx);
    CHECK (std::abs (got->getBottom() - expected->getBottom()) <= kTolerancePx);
}

void savePicture (juce::Component& c, const juce::String& name)
{
    const auto directory = juce::SystemStats::getEnvironmentVariable ("CONFINE_SNAPSHOT_DIR", {});
    if (directory.isEmpty())
        return;
    const auto file = juce::File (directory).getChildFile (name);
    file.getParentDirectory().createDirectory();
    file.deleteFile();
    juce::FileOutputStream stream (file);
    juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, kMockupScale), stream);
}
} // namespace

TEST_CASE ("Window: every component sits at its Layout.h rectangle")
{
    Fixture f;
    MainView view (f.context);
    CHECK (view.getWidth() == layout::kWidth);
    CHECK (view.getHeight() == layout::kHeight);

    const std::array<std::pair<Param, juce::Rectangle<int>>, 29> expected { {
        { Param::preDelay, layout::kPreDelayCell },   { Param::preDelaySync, layout::kPreDelaySync },
        { Param::shape, layout::kShapeCell },         { Param::size, layout::kSizeCell },
        { Param::sizeSync, layout::kSizeSync },       { Param::spread, layout::kSpreadCell },
        { Param::density, layout::kDensityCell },     { Param::decay, layout::kDecayCell },
        { Param::freeze, layout::kFreezeCell },       { Param::mix, layout::kMixCell },
        { Param::modRate, layout::kRateCell },        { Param::modDepth, layout::kDepthCell },
        { Param::lowDecay, layout::kLowDecayCell },   { Param::highDecay, layout::kHighDecayCell },
        { Param::lowCut, layout::kLowCutCell },       { Param::highCut, layout::kHighCutCell },
        { Param::width, layout::kWidthCell },         { Param::output, layout::kOutputCell },
        { Param::swirl, layout::kSwirlCell },         { Param::shimmer, layout::kShimmerCell },
        { Param::heat, layout::kHeatCell },           { Param::sweep, layout::kSweepCell },
        { Param::sweepRate, layout::kSweepRateCell }, { Param::sweepRes, layout::kResonanceCell },
        { Param::duck, layout::kDuckCell },           { Param::duckDry, layout::kDuckDryCell },
        { Param::duckSource, layout::kDuckSourceCell },
        { Param::duckThreshold, layout::kDuckThresholdCell }, { Param::duckRelease, layout::kDuckReleaseCell },
    } };
    for (const auto& [param, bounds] : expected)
    {
        INFO (infoOf (param).id);
        auto* c = control (view, param);
        REQUIRE (c != nullptr);
        CHECK (c->getBounds() == bounds);
        CHECK (c->isVisible());
    }
    CHECK (control (view, Param::bypass) == nullptr);

    // The Sync pills lie on top of their knob.
    CHECK (view.getIndexOfChildComponent (control (view, Param::preDelaySync))
           > view.getIndexOfChildComponent (control (view, Param::preDelay)));
    CHECK (view.getIndexOfChildComponent (control (view, Param::sizeSync))
           > view.getIndexOfChildComponent (control (view, Param::size)));

    REQUIRE (child<ResponseView> (view) != nullptr);
    REQUIRE (child<PresetBar> (view) != nullptr);
    REQUIRE (child<CompareBar> (view) != nullptr);
    REQUIRE (child<HelpBar> (view) != nullptr);
    REQUIRE (child<PresetBrowser> (view) != nullptr);
    CHECK (child<ResponseView> (view)->getBounds() == layout::kCurve);
    CHECK (child<PresetBar> (view)->getBounds() == layout::kPresetBar);
    CHECK (child<CompareBar> (view)->getBounds() == layout::kCompareBar);
    CHECK (child<HelpBar> (view)->getBounds() == layout::kHelpBar);
    CHECK (child<PresetBrowser> (view)->getBounds() == layout::kCurve);
    CHECK (child<ResponseView> (view)->isVisible());
    CHECK_FALSE (child<PresetBrowser> (view)->isVisible());
}

TEST_CASE ("Window: wordmark, group rules and titles match the mockup within 2 px")
{
    Fixture f;
    MainView view (f.context);
    const auto window = view.createComponentSnapshot (view.getLocalBounds(), true, kMockupScale);
    const auto reference = mockup();
    REQUIRE (reference.getWidth() == static_cast<int> (layout::kWidth * kMockupScale));

    checkSameInk (window, reference, { 8, 4, 220, 40 }, strings::kProductName);
    const auto groups = [&] (const auto& list, const auto& names, int ruleY, int titleY)
    {
        for (std::size_t i = 0; i < list.size(); ++i)
        {
            // 4 px either side of the rule: it must neither run past its group nor stop short.
            checkSameInk (window, reference, { list[i].x - 4, ruleY - 4, list[i].width + 8, 8 }, names[i]);
            checkSameInk (window, reference, { list[i].x, titleY - 1, 90, layout::kTitleHeight + 4 }, names[i]);
        }
    };
    groups (layout::kBigGroups, strings::kBigGroupNames, layout::kBigRuleY, layout::kBigTitleY);
    groups (layout::kSmallGroups, strings::kSmallGroupNames, layout::kSmallRuleY, layout::kSmallTitleY);
    groups (layout::kCharacterGroups, strings::kCharacterGroupNames, layout::kCharacterRuleY, layout::kCharacterTitleY);
    groups (layout::kDuckGroups, strings::kDuckGroupNames, layout::kDuckRuleY, layout::kDuckTitleY);
}

TEST_CASE ("Window: controls and help bar draw where the mockup does, within 2 px")
{
    Fixture f;
    MainView view (f.context);
    view.refresh();
    savePicture (view, "window-100.png");
    const auto window = view.createComponentSnapshot (view.getLocalBounds(), true, kMockupScale);
    const auto reference = mockup();

    for (const auto& cell : { layout::kPreDelayCell, layout::kShapeCell, layout::kSizeCell, layout::kSpreadCell,
                              layout::kDensityCell, layout::kDecayCell, layout::kMixCell })
    {
        using namespace layout::bigKnob;
        checkSameInk (window, reference, cell.withHeight (kLabelHeight + 2), "label");
        checkSameInk (window, reference, cell.withTrimmedTop (kDialY + 4).withHeight (kDialSize - 4), "dial");
        checkSameInk (window, reference, cell.withTrimmedTop (kValueY).withHeight (kValueHeight + 2), "value");
    }
    for (const auto& cell : { layout::kRateCell, layout::kDepthCell, layout::kLowDecayCell, layout::kHighDecayCell,
                              layout::kLowCutCell, layout::kHighCutCell, layout::kWidthCell, layout::kOutputCell,
                              layout::kSwirlCell, layout::kShimmerCell, layout::kHeatCell, layout::kSweepCell,
                              layout::kSweepRateCell, layout::kResonanceCell, layout::kDuckCell, layout::kDuckDryCell, layout::kDuckSourceCell,
                              layout::kDuckThresholdCell, layout::kDuckReleaseCell, layout::kDuckMeterCell })
        checkSameInk (window, reference, cell.expanded (0, 2), "small knob");
    checkSameInk (window, reference, layout::kPreDelaySync.expanded (3, 2), "Pre-delay sync");
    checkSameInk (window, reference, layout::kSizeSync.expanded (3, 2), "Size sync");
    checkSameInk (window, reference, layout::kFreezeCell.withHeight (20), "Freeze title");
    checkSameInk (window, reference, layout::kFreezeCell.withTrimmedTop (24).withHeight (70), "Freeze button");
    checkSameInk (window, reference, layout::kHelpBar.reduced (8, 4), "help bar");
}

TEST_CASE ("Window: a highlighted control names itself in the help bar")
{
    Fixture f;
    MainView view (f.context);
    auto* help = child<HelpBar> (view);
    auto* size = control (view, Param::size);
    auto* spread = control (view, Param::spread);
    REQUIRE (help != nullptr);
    REQUIRE (size != nullptr);
    REQUIRE (spread != nullptr);
    for (auto* c : view.getChildren())
        if (auto* each = dynamic_cast<Control*> (c))
        {
            CHECK (each->onHighlight != nullptr);
            CHECK (each->onValueChanged != nullptr);
        }
    REQUIRE (size->onHighlight != nullptr);

    const auto name = [] (Param p) { return text (strings::kParamNames[indexOf (p)]); };
    size->onHighlight (Param::size, true);
    CHECK (help->name() == name (Param::size));
    spread->onHighlight (Param::spread, true);
    size->onHighlight (Param::size, false); // a late leave does not clear the newer highlight
    CHECK (help->name() == name (Param::spread));
    spread->onHighlight (Param::spread, false);
    CHECK (help->name().isEmpty());
}

TEST_CASE ("Window: the preset browser replaces the curve until it closes")
{
    Fixture f;
    MainView view (f.context);
    auto* bar = child<PresetBar> (view);
    auto* browser = child<PresetBrowser> (view);
    auto* response = child<ResponseView> (view);
    REQUIRE (bar != nullptr);
    REQUIRE (browser != nullptr);
    REQUIRE (response != nullptr);
    REQUIRE (bar->onToggleBrowser != nullptr);
    REQUIRE (browser->onClose != nullptr);

    bar->onToggleBrowser();
    CHECK (browser->isVisible());
    CHECK_FALSE (response->isVisible());
    bar->onToggleBrowser();
    CHECK_FALSE (browser->isVisible());
    CHECK (response->isVisible());
    bar->onToggleBrowser();
    browser->onClose();
    CHECK_FALSE (browser->isVisible());
    CHECK (response->isVisible());
}

TEST_CASE ("Window: synced Pre-delay and Size show their note and real duration, all 14 notes")
{
    Fixture f;
    MainView view (f.context);
    struct Synced
    {
        Param knob, sync;
    };
    for (const auto s : { Synced { Param::preDelay, Param::preDelaySync }, Synced { Param::size, Param::sizeSync } })
    {
        auto* knob = dynamic_cast<Knob*> (control (view, s.knob));
        REQUIRE (knob != nullptr);
        for (const double bpm : { 120.0, 60.0, 500.0 })
        {
            f.bpm = bpm; // the timer alone must pick a new tempo up
            for (int note = 1; note <= kNotes; ++note)
            {
                f.parameters.write (s.sync, note);
                view.refresh();
                const auto& info = infoOf (s.knob);
                const auto real = tempo::noteDuration (note, bpm, info.min, info.max);
                const auto expected = text (strings::kSyncedValue)
                                          .replace ("{0}", juce::String (params::kSyncNames[static_cast<std::size_t> (note)].data()))
                                          .replace ("{1}", juce::String::fromUTF8 (params::toText (info, real.ms).c_str()));
                INFO (info.id << " note " << note << " at " << bpm);
                CHECK (knob->valueText() == expected);
            }
        }
        f.parameters.write (s.sync, 0);
    }
}

TEST_CASE ("Editor: opens at 100 % and keeps fixed proportions from 75 to 200 %")
{
    Fixture f;
    const auto editor = f.open();
    CHECK (editor->getWidth() == 1000);
    CHECK (editor->getHeight() == 752);
    CHECK (f.scale.load() == 100);
    CHECK (editor->isResizable());
    auto* limits = editor->getConstrainer();
    REQUIRE (limits != nullptr);
    CHECK (limits->getMinimumWidth() == 750);
    CHECK (limits->getMinimumHeight() == 564);
    CHECK (limits->getMaximumWidth() == 2000);
    CHECK (limits->getMaximumHeight() == 1504);
    CHECK (limits->getFixedAspectRatio() == Catch::Approx (1000.0 / 752.0));

    auto* view = child<MainView> (*editor);
    REQUIRE (view != nullptr);
    for (const int percent : { 75, 125, 200 })
    {
        editor->setSize (layout::kWidth * percent / 100, layout::kHeight * percent / 100);
        const auto shown = view->getBoundsInParent();
        CHECK (std::abs (shown.getWidth() - editor->getWidth()) <= 1);
        CHECK (std::abs (shown.getHeight() - editor->getHeight()) <= 1);
        CHECK (shown.getPosition() == juce::Point<int>());
        CHECK (view->getWidth() == layout::kWidth); // the view itself is never resized
        CHECK (f.scale.load() == percent);
    }

    editor->setBoundsConstrained ({ 0, 0, 5000, 5000 });
    CHECK (editor->getWidth() == 2000);
    CHECK (editor->getHeight() == 1504);
    editor->setBoundsConstrained ({ 0, 0, 100, 100 });
    CHECK (editor->getWidth() == 750);
    CHECK (editor->getHeight() == 564);
}

TEST_CASE ("Editor: draws vectors at the final size, not a stretched picture")
{
    Fixture f;
    f.scale = 200;
    const auto editor = f.open();
    const auto picture = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    // The 1 px rule of the first group covers exactly two rows at 200 %, with sharp edges.
    const int x = 2 * (layout::kBigGroups[0].x + 100);
    const int y = 2 * layout::kBigRuleY;
    CHECK (picture.getPixelAt (x, y - 1) == theme::kBackground);
    CHECK (picture.getPixelAt (x, y) == theme::kSeparator);
    CHECK (picture.getPixelAt (x, y + 1) == theme::kSeparator);
    CHECK (picture.getPixelAt (x, y + 2) == theme::kBackground);
    savePicture (*editor, "window-200.png");
}

TEST_CASE ("Editor: the size is found again on reopening, then taken by new instances")
{
    Fixture f;
    {
        const auto editor = f.open();
        CHECK_FALSE (f.settings.getFile().exists());
    }
    CHECK_FALSE (f.settings.getFile().exists()); // only a size the user chose is written

    f.open()->setSize (1500, 1128);
    CHECK (f.scale.load() == 150);
    CHECK (f.settings.getFile().existsAsFile());
    CHECK (f.open()->getWidth() == 1500); // same session

    f.scale = 0; // another instance, nothing in its session
    CHECK (f.open()->getWidth() == 1500);
    CHECK (f.scale.load() == 150);

    f.scale = 80; // a session that holds its own size wins
    CHECK (f.open()->getWidth() == 800);

    f.scale = 0;
    CHECK (f.open()->getWidth() == 1500); // opening at 80 % did not overwrite the global choice
}

TEST_CASE ("Editor: sizes out of range or unreadable settings are tolerated")
{
    Fixture f;
    f.scale = 500;
    CHECK (f.open()->getWidth() == 2000);
    f.scale = 10;
    CHECK (f.open()->getWidth() == 750);
    f.scale = 0;
    REQUIRE (f.settings.getFile().replaceWithText ("not a settings file"));
    CHECK (f.open()->getWidth() == 1000);
}

TEST_CASE ("Editor: the corner handle resizes, by keyboard too")
{
    Fixture f;
    const auto editor = f.open();
    auto* handle = child<juce::ResizableCornerComponent> (*editor);
    REQUIRE (handle != nullptr);
    CHECK (handle->getBounds() == juce::Rectangle<int> (1000 - 16, 752 - 16, 16, 16));
    CHECK (handle->getTitle() == text (strings::kResizeWindow));
    CHECK (handle->getWantsKeyboardFocus());
    CHECK (handle->getExplicitFocusOrder() == focus::resizeHandle);

    CHECK (handle->keyPressed (juce::KeyPress (juce::KeyPress::upKey)));
    CHECK (editor->getWidth() == 1050);
    CHECK (handle->getPosition() == juce::Point<int> (1050 - 16, editor->getHeight() - 16));
    CHECK (handle->keyPressed (juce::KeyPress (juce::KeyPress::leftKey)));
    CHECK (editor->getWidth() == 1000);
    CHECK_FALSE (handle->keyPressed (juce::KeyPress (juce::KeyPress::tabKey)));
}

TEST_CASE ("Editor: keyboard order follows the reading order up to the handle")
{
    Fixture f;
    const auto editor = f.open();
    auto* view = child<MainView> (*editor);
    REQUIRE (view != nullptr);

    CHECK (editor->isKeyboardFocusContainer());
    CHECK_FALSE (view->isKeyboardFocusContainer()); // Tab must be able to leave it for the handle
    CHECK (child<PresetBar> (*view)->getExplicitFocusOrder() == focus::previousPreset);
    CHECK (child<CompareBar> (*view)->getExplicitFocusOrder() == focus::undo);
    CHECK (child<PresetBrowser> (*view)->getExplicitFocusOrder() == focus::presetBrowser);
    const std::array<std::pair<Param, int>, 29> order { {
        { Param::preDelay, focus::preDelay },   { Param::preDelaySync, focus::preDelaySync },
        { Param::shape, focus::shape },         { Param::size, focus::size },
        { Param::sizeSync, focus::sizeSync },   { Param::spread, focus::spread },
        { Param::density, focus::density },     { Param::decay, focus::decay },
        { Param::freeze, focus::freeze },       { Param::mix, focus::mix },
        { Param::modRate, focus::rate },        { Param::modDepth, focus::depth },
        { Param::lowDecay, focus::lowDecay },   { Param::highDecay, focus::highDecay },
        { Param::lowCut, focus::lowCut },       { Param::highCut, focus::highCut },
        { Param::width, focus::width },         { Param::output, focus::output },
        { Param::swirl, focus::swirl },         { Param::shimmer, focus::shimmer },
        { Param::heat, focus::heat },           { Param::sweep, focus::sweep },
        { Param::sweepRate, focus::sweepRate }, { Param::sweepRes, focus::resonance },
        { Param::duck, focus::duck },           { Param::duckDry, focus::duckDry },
        { Param::duckSource, focus::duckSource },
        { Param::duckThreshold, focus::duckThreshold }, { Param::duckRelease, focus::duckRelease },
    } };
    for (const auto& [param, expected] : order)
    {
        INFO (infoOf (param).id);
        CHECK (control (*view, param)->getExplicitFocusOrder() == expected);
    }

    // Tab goes through the header first and can leave the window for the handle, which comes last.
    const auto reachable = editor->createKeyboardFocusTraverser()->getAllComponents (editor.get());
    REQUIRE_FALSE (reachable.empty());
    CHECK (child<PresetBar> (*view)->isParentOf (reachable.front()));
    CHECK (reachable.back() == child<juce::ResizableCornerComponent> (*editor));
}

TEST_CASE ("window: a wheel run still open does not swallow a preset change")
{
    Fixture f;
    MainView view (f.context);
    ControlGesture wheel (f.parameters, Param::mix);
    wheel.nudge (4.0, false);
    const double nudged = f.parameters.get (Param::mix);
    auto* bar = child<PresetBar> (view);
    REQUIRE (bar != nullptr);
    juce::Button* next = nullptr;
    for (auto* c : bar->getChildren())
        if (c->getExplicitFocusOrder() == focus::nextPreset)
            next = dynamic_cast<juce::Button*> (c);
    REQUIRE (next != nullptr);
    next->onClick();
    wheel.close();
    f.compare.undo();
    CHECK (f.parameters.get (Param::mix) == Catch::Approx (nudged));
}

TEST_CASE ("window: it can show the tooltip of the Mix lock")
{
    Fixture f;
    MainView view (f.context);
    CHECK (child<juce::TooltipWindow> (view) != nullptr);
}

TEST_CASE ("window: undo and A/B close an open wheel run first")
{
    Fixture f;
    MainView view (f.context);
    auto* bar = child<CompareBar> (view);
    REQUIRE (bar != nullptr);
    const auto press = [bar] (int order)
    {
        for (auto* c : bar->getChildren())
            if (c->getExplicitFocusOrder() == order)
                if (auto* b = dynamic_cast<juce::Button*> (c))
                    return b->onClick();
        FAIL ("no button " << order);
    };
    ControlGesture wheel (f.parameters, Param::mix);

    f.parameters.write (Param::mix, 90.0);
    f.compare.select (CompareSlots::Slot::b);
    f.compare.select (CompareSlots::Slot::a);
    wheel.nudge (2.0, false); // A goes to 91
    press (focus::slotB);
    wheel.nudge (-2.0, false); // from what B shows, 90
    CHECK (f.parameters.get (Param::mix) == Catch::Approx (89.0));
    wheel.close();

    press (focus::slotA);
    wheel.nudge (2.0, false);
    press (focus::undo);
    const double undone = f.parameters.get (Param::mix);
    wheel.nudge (2.0, false);
    wheel.close();
    CHECK (f.parameters.get (Param::mix) == Catch::Approx (undone + 1.0));
    CHECK (f.compare.canUndo());
    CHECK_FALSE (f.compare.canRedo());
}

TEST_CASE ("window: the mouse leaving a control gives the help bar back to the focused one")
{
    Fixture f;
    MainView view (f.context);
    auto* help = child<HelpBar> (view);
    auto* decay = control (view, Param::decay);
    auto* size = control (view, Param::size);
    REQUIRE (help != nullptr);
    REQUIRE (decay != nullptr);
    REQUIRE (size != nullptr);
    decay->onHighlight (Param::decay, true); // keyboard focus
    size->onHighlight (Param::size, true);   // the mouse passes by
    size->onHighlight (Param::size, false);
    CHECK (help->name() == text (strings::kParamNames[indexOf (Param::decay)]));
    decay->onHighlight (Param::decay, false);
    CHECK (help->name().isEmpty());
}

TEST_CASE ("window: a value still being typed goes to the slot it was typed in")
{
    Fixture f;
    MainView view (f.context);
    auto* mix = control (view, Param::mix);
    auto* bar = child<CompareBar> (view);
    REQUIRE (mix != nullptr);
    REQUIRE (bar != nullptr);
    const juce::Point<float> value (static_cast<float> (mix->getWidth()) * 0.5f,
                                    static_cast<float> (layout::bigKnob::kValueY + layout::bigKnob::kValueHeight / 2));
    const auto now = juce::Time::getCurrentTime();
    const juce::MouseEvent click (juce::Desktop::getInstance().getMainMouseSource(), value,
                                  juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                                  juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
                                  juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX,
                                  juce::MouseInputSource::defaultTiltY, mix, mix, now, value, now, 1, false);
    mix->mouseDown (click);
    mix->mouseUp (click);
    auto* entry = child<ValueEntry> (*mix);
    REQUIRE (entry != nullptr);
    REQUIRE (entry->isOpen());
    child<juce::TextEditor> (*entry)->setText ("80", false);
    for (auto* c : bar->getChildren())
        if (c->getExplicitFocusOrder() == focus::slotB)
            dynamic_cast<juce::Button*> (c)->onClick();
    CHECK_FALSE (entry->isOpen());
    f.compare.select (CompareSlots::Slot::a);
    CHECK (f.parameters.get (Param::mix) == Catch::Approx (80.0));
}

TEST_CASE ("window: the Sweep group names its knobs, and greys what Sweep leaves silent")
{
    Fixture f;
    MainView view (f.context);
    auto* amount = dynamic_cast<Knob*> (control (view, Param::sweep));
    auto* rate = dynamic_cast<Knob*> (control (view, Param::sweepRate));
    auto* resonance = dynamic_cast<Knob*> (control (view, Param::sweepRes));
    REQUIRE (amount != nullptr);
    REQUIRE (rate != nullptr);
    REQUIRE (resonance != nullptr);
    CHECK (amount->label() == "Amount");
    CHECK (rate->label() == "Rate");
    CHECK (resonance->label() == "Resonance");

    view.refresh();
    CHECK_FALSE (amount->isDimmed());
    CHECK (rate->isDimmed());
    CHECK (resonance->isDimmed());
    CHECK (rate->isEnabled()); // grey, but it can be set ahead of time

    f.parameters.write (Param::sweep, 50.0);
    view.refresh();
    CHECK_FALSE (rate->isDimmed());
    CHECK_FALSE (resonance->isDimmed());
}

// CONF-62: the ducking row. Source is a two-way switch, greyed with Threshold and Release while Duck is 0.
TEST_CASE ("Window: the ducking controls write their parameters and grey out at Duck 0")
{
    Fixture f;
    MainView view (f.context);
    auto* source = dynamic_cast<SourceSwitch*> (control (view, Param::duckSource));
    auto* threshold = dynamic_cast<Knob*> (control (view, Param::duckThreshold));
    REQUIRE (source != nullptr);
    REQUIRE (threshold != nullptr);
    CHECK (source->isDimmed());
    CHECK_FALSE (source->isSidechain());

    // Greyed, and still usable.
    CHECK (source->keyPressed (juce::KeyPress (juce::KeyPress::rightKey)));
    CHECK (f.parameters.get (Param::duckSource) == 1.0);
    CHECK (source->keyPressed (juce::KeyPress (juce::KeyPress::leftKey)));
    CHECK (f.parameters.get (Param::duckSource) == 0.0);
    CHECK (source->keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)));
    CHECK (source->isSidechain());

    f.parameters.write (Param::duck, 60.0);
    view.refresh();
    CHECK_FALSE (source->isDimmed());
}

// CONF-65: the meter rises at once, falls steadily and leaves the shared value at 0.
TEST_CASE ("Window: the reduction meter follows what the audio thread leaves")
{
    Fixture f;
    std::atomic<float> reduction { 0.0f };
    auto context = f.context;
    context.duckReductionDb = &reduction;
    DuckMeter meter (context);
    CHECK (meter.valueText() == "0 dB");

    reduction = 12.0f;
    meter.refresh();
    CHECK (meter.valueText() == text (strings::kMinus) + "12 dB");
    CHECK (reduction.load() == 0.0f);

    meter.refresh(); // nothing new: on the way down, not gone
    CHECK (meter.shownDb() > 8.0f);
    CHECK (meter.shownDb() < 12.0f);
    for (int tick = 0; tick < kRefreshHz; ++tick)
        meter.refresh();
    CHECK (meter.valueText() == "0 dB");
}
