// SPDX-License-Identifier: AGPL-3.0-only
// The shared foundation of J3: texts, colours, layout, embedded font and ParameterSet.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

#include "Fonts.h"
#include "Layout.h"
#include "ParameterSet.h"
#include "PluginProcessor.h"
#include "Strings.h"
#include "Theme.h"

using namespace confine;
namespace theme = confine::ui::theme;
namespace layout = confine::ui::layout;

namespace
{
double luminance (juce::Colour c)
{
    const auto linear = [] (float v)
    {
        const auto x = static_cast<double> (v);
        return x <= 0.04045 ? x / 12.92 : std::pow ((x + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear (c.getFloatRed()) + 0.7152 * linear (c.getFloatGreen()) + 0.0722 * linear (c.getFloatBlue());
}

double contrast (juce::Colour a, juce::Colour b)
{
    constexpr double kOffset = 0.05;
    const double x = luminance (a) + kOffset, y = luminance (b) + kOffset;
    return std::max (x, y) / std::min (x, y);
}

struct Listener final : ParameterSet::GestureListener
{
    int began = 0, ended = 0;
    void gestureBegan (const ParameterValues&) override { ++began; }
    void gestureEnded (const ParameterValues&) override { ++ended; }
};
} // namespace

TEST_CASE ("parameter names in Strings.h are those of the table")
{
    for (std::size_t i = 0; i < kNumParams; ++i)
        CHECK (juce::String (ui::strings::kParamNames[i]) == juce::String (params::kAll[i].name.data(), params::kAll[i].name.size()));
}

TEST_CASE ("every control has a help sentence")
{
    for (std::size_t i = 0; i < kNumParams; ++i)
        if (static_cast<Param> (i) != Param::bypass)
            CHECK (juce::String (ui::strings::kParamHelp[i]).isNotEmpty());
}

TEST_CASE ("text colours reach 4.5:1 on their surfaces, the focus ring 3:1")
{
    constexpr double kText = 4.5, kRing = 3.0;
    for (auto c : { theme::kText, theme::kTextSecondary, theme::kTextMuted, theme::kTextHot, theme::kEffect, theme::kEndless })
        CHECK (contrast (c, theme::kBackground) >= kText);
    for (auto c : { theme::kText, theme::kTickText, theme::kEffect, theme::kEndless, theme::kTextMuted })
        CHECK (contrast (c, theme::kCurveBackground) >= kText);
    CHECK (contrast (theme::kTextHelp, theme::kHelpBackground) >= kText);
    CHECK (contrast (theme::kText, theme::kHelpBackground) >= kText);
    CHECK (contrast (theme::kText, theme::kSelected) >= kText);
    CHECK (contrast (theme::kTextMuted, theme::kSelected) >= kText);
    CHECK (contrast (theme::kText, theme::kToggleOffFill) >= kText);
    CHECK (contrast (theme::kToggleOnText, theme::kEndless) >= kText);
    CHECK (contrast (theme::kPillOnText, theme::kPillOnFill) >= kText);
    CHECK (contrast (theme::kPillOnText, theme::kTextSecondary) >= kText); // the greyed source switch
    CHECK (contrast (theme::kFocusRing, theme::kBackground) >= kRing);
    CHECK (contrast (theme::kFocusRing, theme::kCurveBackground) >= kRing);
}

TEST_CASE ("control cells stay inside the window and do not overlap")
{
    const std::vector<layout::Rect> cells {
        layout::kPreDelayCell, layout::kShapeCell, layout::kSizeCell, layout::kSpreadCell, layout::kDensityCell,
        layout::kDecayCell, layout::kFreezeCell, layout::kMixCell, layout::kRateCell, layout::kDepthCell,
        layout::kLowDecayCell, layout::kHighDecayCell, layout::kLowCutCell, layout::kHighCutCell,
        layout::kWidthCell, layout::kOutputCell, layout::kSwirlCell, layout::kShimmerCell, layout::kHeatCell,
        layout::kSweepCell, layout::kSweepRateCell, layout::kResonanceCell, layout::kDuckCell, layout::kDuckDryCell, layout::kDuckSourceCell,
        layout::kDuckThresholdCell, layout::kDuckReleaseCell, layout::kDuckMeterCell, layout::kPresetBar, layout::kCompareBar, layout::kCurve, layout::kHelpBar };
    const layout::Rect window (0, 0, layout::kWidth, layout::kHeight);
    for (std::size_t i = 0; i < cells.size(); ++i)
    {
        CHECK (window.contains (cells[i]));
        for (std::size_t j = i + 1; j < cells.size(); ++j)
            CHECK_FALSE (cells[i].intersects (cells[j]));
    }
    CHECK (layout::kPreDelayCell.contains (layout::kPreDelaySync));
    CHECK (layout::kSizeCell.contains (layout::kSizeSync));
}

TEST_CASE ("the embedded font has the glyphs of the interface and equal width digits")
{
    const juce::SharedResourcePointer<ui::Fonts> fonts;
    for (const auto& font : { fonts->regular (theme::kFontBodyPx), fonts->semiBold (theme::kFontBodyPx) })
    {
        const auto face = font.getTypefacePtr();
        REQUIRE (face != nullptr);
        CHECK (face->getName().contains ("IBM Plex Sans"));
        for (const juce::juce_wchar c : { 0x221e, 0x2212, 0x00b7, 0x201c, 0x201d })
            CHECK (face->getNominalGlyphForCodepoint (c).has_value());
        const float zero = juce::GlyphArrangement::getStringWidth (font, "0000");
        for (const char* digits : { "1111", "4444", "7777", "8888" })
            CHECK (juce::GlyphArrangement::getStringWidth (font, digits) == Catch::Approx (zero).margin (0.01));
    }
}

TEST_CASE ("ParameterSet writes physical values as one action")
{
    ConfineProcessor processor;
    ParameterSet set (processor.getAPVTS());
    Listener listener;
    set.setListener (&listener);

    CHECK (set.read()[indexOf (Param::decay)] == Catch::Approx (8.0));
    set.write (Param::size, 500.0);
    CHECK (set.get (Param::size) == Catch::Approx (500.0));
    CHECK (listener.began == 1);
    CHECK (listener.ended == 1);
    {
        const ParameterSet::ScopedAction action (set);
        set.write (Param::mix, 60.0);
        set.write (Param::preDelaySync, 3.0);
    }
    CHECK (set.get (Param::preDelaySync) == Catch::Approx (3.0));
    CHECK (listener.began == 2);
    CHECK (listener.ended == 2);

    auto values = defaultValues();
    values[indexOf (Param::freeze)] = 1.0;
    values[indexOf (Param::bypass)] = 1.0;
    set.restore (values);
    CHECK (set.get (Param::size) == Catch::Approx (320.0));
    CHECK (set.get (Param::freeze) < 0.5);
    CHECK (set.get (Param::bypass) < 0.5);
    CHECK (listener.began == 2);
    set.setListener (nullptr);
}
