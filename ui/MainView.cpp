// SPDX-License-Identifier: AGPL-3.0-only
#include "MainView.h"

#include "Layout.h"
#include "Strings.h"
#include "Theme.h"

namespace confine::ui
{
namespace
{
constexpr int kRuleThicknessPx = 1;
constexpr int kGroupTitleWidthPx = 100; // room for the longest title; narrower groups are wider than it

template <std::size_t N>
void paintGroups (juce::Graphics& g, const std::array<layout::Group, N>& groups,
                  const std::array<const char*, N>& names, int ruleY, int titleY)
{
    for (std::size_t i = 0; i < N; ++i)
    {
        g.setColour (theme::kSeparator);
        g.fillRect (groups[i].x, ruleY, groups[i].width, kRuleThicknessPx);
        g.setColour (theme::kTextSecondary);
        g.drawText (text (names[i]), groups[i].x, titleY, kGroupTitleWidthPx, layout::kTitleHeight,
                    juce::Justification::centredLeft, false);
    }
}
} // namespace

MainView::MainView (const Context& c)
    : context_ (c), response_ (c), presetBar_ (c), compareBar_ (c), browser_ (c), duckMeter_ (c)
{
    setOpaque (true);
    // Groups the window for screen readers. The keyboard focus container is the editor, so that Tab also
    // reaches its resize handle.
    setFocusContainerType (FocusContainerType::focusContainer);

    presetBar_.setExplicitFocusOrder (focus::previousPreset);
    compareBar_.setExplicitFocusOrder (focus::undo);
    browser_.setExplicitFocusOrder (focus::presetBrowser);
    presetBar_.setBounds (layout::kPresetBar);
    compareBar_.setBounds (layout::kCompareBar);
    response_.setBounds (layout::kCurve);
    browser_.setBounds (layout::kCurve);
    helpBar_.setBounds (layout::kHelpBar);

    addAndMakeVisible (presetBar_);
    addAndMakeVisible (compareBar_);
    addAndMakeVisible (response_);
    addChildComponent (browser_);

    const auto knob = [this] (Param p, Knob::Style style, juce::Rectangle<int> bounds)
    {
        auto k = std::make_unique<Knob> (context_, p, style);
        k->setBounds (bounds);
        addControl (std::move (k));
    };
    // Added after its knob, so that the pill lies on top of it.
    const auto sync = [this] (Param p, juce::Rectangle<int> bounds)
    {
        auto b = std::make_unique<SyncButton> (context_, p);
        b->setBounds (bounds);
        addControl (std::move (b));
    };

    using Style = Knob::Style;
    knob (Param::preDelay, Style::big, layout::kPreDelayCell);
    sync (Param::preDelaySync, layout::kPreDelaySync);
    knob (Param::shape, Style::big, layout::kShapeCell);
    knob (Param::size, Style::big, layout::kSizeCell);
    sync (Param::sizeSync, layout::kSizeSync);
    knob (Param::spread, Style::big, layout::kSpreadCell);
    knob (Param::density, Style::big, layout::kDensityCell);
    knob (Param::decay, Style::big, layout::kDecayCell);
    auto freeze = std::make_unique<ToggleButton> (context_, Param::freeze);
    freeze->setBounds (layout::kFreezeCell);
    addControl (std::move (freeze));
    knob (Param::mix, Style::big, layout::kMixCell);
    knob (Param::modRate, Style::small, layout::kRateCell);
    knob (Param::modDepth, Style::small, layout::kDepthCell);
    knob (Param::lowDecay, Style::small, layout::kLowDecayCell);
    knob (Param::highDecay, Style::small, layout::kHighDecayCell);
    knob (Param::lowCut, Style::small, layout::kLowCutCell);
    knob (Param::highCut, Style::small, layout::kHighCutCell);
    knob (Param::width, Style::small, layout::kWidthCell);
    knob (Param::output, Style::small, layout::kOutputCell);
    knob (Param::swirl, Style::small, layout::kSwirlCell);
    knob (Param::shimmer, Style::small, layout::kShimmerCell);
    knob (Param::heat, Style::small, layout::kHeatCell);
    knob (Param::sweep, Style::small, layout::kSweepCell);
    knob (Param::sweepRate, Style::small, layout::kSweepRateCell);
    knob (Param::sweepRes, Style::small, layout::kResonanceCell);
    knob (Param::duck, Style::small, layout::kDuckCell);
    knob (Param::duckDry, Style::small, layout::kDuckDryCell);
    auto source = std::make_unique<SourceSwitch> (context_);
    source->setBounds (layout::kDuckSourceCell);
    addControl (std::move (source));
    knob (Param::duckThreshold, Style::small, layout::kDuckThresholdCell);
    knob (Param::duckRelease, Style::small, layout::kDuckReleaseCell);

    duckMeter_.setBounds (layout::kDuckMeterCell);
    addAndMakeVisible (duckMeter_);
    addAndMakeVisible (helpBar_);

    const auto finishEditing = [this]
    {
        for (auto& control : controls_)
            control->finishEditing();
    };
    compareBar_.onBeforeAction = finishEditing;
    presetBar_.onBeforeAction = finishEditing;
    presetBar_.onToggleBrowser = [this, finishEditing]
    {
        finishEditing();
        setBrowserShown (! browser_.isVisible());
    };
    browser_.onClose = [this] { setBrowserShown (false); };

    setSize (layout::kWidth, layout::kHeight);
    refresh();
    startTimerHz (kRefreshHz);
}

MainView::~MainView() = default;

void MainView::addControl (std::unique_ptr<Control> control)
{
    control->setExplicitFocusOrder (focusOrderOf (control->param()));
    control->onHighlight = [this] (Param p, bool entered) { highlight (p, entered); };
    control->onValueChanged = [this] { refreshAfterWrite(); };
    addAndMakeVisible (*control);
    controls_.push_back (std::move (control));
}

// The newest control wins. When it leaves, the one still lit (the focused one, under a passing mouse)
// gets its zone and sentence back.
void MainView::highlight (Param param, bool entered)
{
    std::erase (lit_, param);
    if (entered)
        lit_.push_back (param);
    const auto shown = lit_.empty() ? std::nullopt : std::optional<Param> (lit_.back());
    response_.setHighlight (shown);
    helpBar_.setHighlight (shown);
}

// One write can change what other controls show (Sync, Freeze) and the curve: no waiting for the timer.
void MainView::refreshAfterWrite()
{
    for (auto& control : controls_)
        control->refresh();
    response_.refresh();
}

void MainView::refresh()
{
    refreshAfterWrite();
    duckMeter_.refresh();
    presetBar_.refresh();
    compareBar_.refresh();
    if (browser_.isVisible())
        browser_.refresh();
}

void MainView::setBrowserShown (bool shown)
{
    const bool hadFocus = browser_.hasKeyboardFocus (true);
    browser_.setVisible (shown);
    response_.setVisible (! shown);
    if (shown)
    {
        browser_.open();
        return;
    }
    if (hadFocus) // give the keyboard back to the button that opens the browser
        for (auto* c : presetBar_.getChildren())
            if (c->getExplicitFocusOrder() == focus::presetName)
                c->grabKeyboardFocus();
}

void MainView::paint (juce::Graphics& g)
{
    g.fillAll (theme::kBackground);
    g.setColour (theme::kCurveBackground);
    g.fillRect (layout::kCurve);

    g.setColour (theme::kText);
    g.setFont (fonts_->semiBold (theme::kFontTitlePx));
    g.drawText (text (strings::kProductName), layout::kTitle, juce::Justification::centredLeft, false);

    g.setFont (fonts_->regular (theme::kFontBodyPx));
    paintGroups (g, layout::kBigGroups, strings::kBigGroupNames, layout::kBigRuleY, layout::kBigTitleY);
    paintGroups (g, layout::kSmallGroups, strings::kSmallGroupNames, layout::kSmallRuleY, layout::kSmallTitleY);
    paintGroups (g, layout::kCharacterGroups, strings::kCharacterGroupNames, layout::kCharacterRuleY,
                 layout::kCharacterTitleY);
    paintGroups (g, layout::kDuckGroups, strings::kDuckGroupNames, layout::kDuckRuleY, layout::kDuckTitleY);
}

void MainView::resized() {} // every child is at its Layout.h rectangle for good: Editor scales the view

void MainView::timerCallback() { refresh(); }

} // namespace confine::ui
