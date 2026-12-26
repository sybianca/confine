// SPDX-License-Identifier: AGPL-3.0-only
// Every rectangle of the 1000 x 752 window at 100 %, measured from docs/ui/. The window is scaled as a
// whole (one AffineTransform on MainView), so nothing here depends on the scale.
// "Window" rectangles are in MainView coordinates; "local" ones are relative to their component.
#pragma once

#include <array>

#include <juce_graphics/juce_graphics.h>

namespace confine::ui::layout
{
using Rect = juce::Rectangle<int>;

// Window
inline constexpr int kWidth = 1000;
inline constexpr int kHeight = 752;
inline constexpr int kMargin = 24;
inline constexpr int kMinScalePercent = 75;
inline constexpr int kMaxScalePercent = 200;
inline constexpr int kDefaultScalePercent = 100;

// Header (y 0..48)
inline constexpr int kHeaderHeight = 48;
inline const Rect kTitle { 24, 0, 200, 48 };
inline const Rect kPreviousPreset { 344, 8, 32, 32 };
inline const Rect kPresetName { 380, 8, 240, 32 };
inline const Rect kNextPreset { 624, 8, 32, 32 };
inline const Rect kPresetBar { 344, 8, 312, 32 }; // union of the three above
inline const Rect kUndo { 822, 8, 32, 32 };       // moved left to make room for Redo (plan J3, D3)
inline const Rect kRedo { 866, 8, 32, 32 };
inline const Rect kCompareAB { 910, 8, 66, 32 };
inline const Rect kCompareBar { 822, 8, 154, 32 }; // union of the three above
inline constexpr int kIconSize = 16;
inline constexpr float kIconStroke = 1.6f;
inline constexpr float kCornerRadius = 4.0f;       // header buttons, categories, preset tiles
inline constexpr int kAbButtonWidth = 32;

// Curve area, also covered by the preset browser (y 48..264)
inline const Rect kCurve { 0, 48, 1000, 216 };

// Curve, local to ResponseView
namespace curve
{
inline constexpr float kPlotLeft = 24.0f;
inline constexpr float kPlotRight = 976.0f;
inline constexpr float kPlotTop = 36.0f;
inline constexpr float kPlotBottom = 184.0f;
inline constexpr float kBaselineY = 184.5f;
inline constexpr float kTopTextBaseline = 24.0f;  // "Input", zone label, end label
inline constexpr float kTickTextBaseline = 204.0f;
inline constexpr float kDryLineX = 25.0f;
inline constexpr float kDryLineWidth = 2.5f;
inline constexpr float kFirstBarX = 25.5f;
inline constexpr float kBarStroke = 2.0f;
inline constexpr float kBarMaxHeight = 140.0f;    // 0 dB; -60 dB is the baseline
inline constexpr float kEndLineWidth = 1.5f;
inline constexpr std::array<float, 2> kEndLineDashes { 3.0f, 4.0f };
inline constexpr float kZoneMinWidth = 3.0f;
inline constexpr float kZoneLabelMinX = 150.0f;   // centre of the zone label stays in this range
inline constexpr float kZoneLabelMaxX = 740.0f;
inline constexpr float kTickMinGap = 52.0f;
inline constexpr float kTickMinX = 80.0f;
inline constexpr float kTickEndAnchorX = 950.0f;  // ticks right of this are right aligned
} // namespace curve

// Preset browser, local to PresetBrowser (which has the bounds of kCurve)
namespace browser
{
inline const Rect kCategories { 24, 16, 180, 184 };
inline const Rect kList { 228, 16, 748, 184 };
inline constexpr int kCategoryHeight = 32; // five categories must fit (plan J3, D1)
inline constexpr int kCategoryGap = 4;
inline constexpr int kColumns = 2;
inline constexpr int kColumnGap = 16;
inline constexpr int kRowGap = 4;
inline constexpr int kTileHeight = 56;
inline constexpr int kTilePaddingX = 12;
inline constexpr int kTilePaddingY = 8;
} // namespace browser

// Group rules and titles
struct Group
{
    int x, width;
};
inline constexpr int kBigRuleY = 276;
inline constexpr int kBigTitleY = 283;
inline constexpr int kSmallRuleY = 456;
inline constexpr int kSmallTitleY = 463;
inline constexpr int kTitleHeight = 17;
inline constexpr int kCharacterRuleY = 540;
inline constexpr int kCharacterTitleY = 547;
inline constexpr std::array<Group, 2> kCharacterGroups { { { 24, 468 }, { 508, 468 } } }; // Character, Sweep
inline constexpr std::array<Group, 4> kBigGroups { { { 24, 226 }, { 266, 347 }, { 629, 226 }, { 871, 105 } } };   // Start, Space, Time, Blend
inline constexpr std::array<Group, 3> kSmallGroups { { { 24, 226 }, { 266, 468 }, { 750, 226 } } };              // Motion, Tone, Level

inline constexpr int kDuckRuleY = 624;
inline constexpr int kDuckTitleY = 631;
inline constexpr std::array<Group, 1> kDuckGroups { { { 24, 952 } } };

// Big controls: one cell each, window coordinates
inline const Rect kPreDelayCell { 24, 308, 113, 148 };
inline const Rect kShapeCell { 137, 308, 113, 148 };
inline const Rect kSizeCell { 266, 308, 116, 148 };
inline const Rect kSpreadCell { 382, 308, 115, 148 };
inline const Rect kDensityCell { 497, 308, 116, 148 };
inline const Rect kDecayCell { 629, 308, 113, 148 };
inline const Rect kFreezeCell { 742, 308, 113, 148 };
inline const Rect kMixCell { 871, 308, 105, 148 };
// Sync pills lie on top of their knob cell
inline const Rect kPreDelaySync { 57, 425, 47, 24 };
inline const Rect kSizeSync { 300, 425, 47, 24 };

// Small knobs: one cell each, window coordinates
inline const Rect kRateCell { 24, 488, 113, 36 };
inline const Rect kDepthCell { 137, 488, 113, 36 };
inline const Rect kLowDecayCell { 266, 488, 117, 36 };
inline const Rect kHighDecayCell { 383, 488, 117, 36 };
inline const Rect kLowCutCell { 500, 488, 117, 36 };
inline const Rect kHighCutCell { 617, 488, 117, 36 };
inline const Rect kWidthCell { 750, 488, 113, 36 };
inline const Rect kOutputCell { 863, 488, 113, 36 };
inline const Rect kSwirlCell { 24, 572, 156, 36 };
inline const Rect kShimmerCell { 180, 572, 156, 36 };
inline const Rect kHeatCell { 336, 572, 156, 36 };
inline const Rect kSweepCell { 508, 572, 156, 36 };
inline const Rect kSweepRateCell { 664, 572, 156, 36 };
inline const Rect kResonanceCell { 820, 572, 156, 36 };

inline const Rect kDuckCell { 24, 656, 156, 36 };
inline const Rect kDuckDryCell { 180, 656, 156, 36 };
inline const Rect kDuckSourceCell { 336, 656, 156, 36 };
inline const Rect kDuckThresholdCell { 508, 656, 156, 36 };
inline const Rect kDuckReleaseCell { 664, 656, 156, 36 };
inline const Rect kDuckMeterCell { 820, 656, 156, 36 };

// Reduction meter, local to its cell
namespace duckMeter
{
inline const Rect kName { 0, 0, 156, 18 };
inline const Rect kBar { 0, 24, 96, 6 };
inline const Rect kValue { 104, 18, 52, 18 };
} // namespace duckMeter

// Source switch, local to its cell
namespace sourceSwitch
{
inline const Rect kName { 0, 0, 156, 18 };
inline const Rect kBox { 0, 18, 146, 18 };
inline const Rect kInput { 1, 19, 60, 16 };
inline const Rect kSidechain { 61, 19, 84, 16 };
} // namespace sourceSwitch

// Knob angles: 135 degrees (bottom left, clockwise from three o'clock) to 405.
inline constexpr float kKnobStartDegrees = 135.0f;
inline constexpr float kKnobSweepDegrees = 270.0f;

// Big knob, local to its cell
namespace bigKnob
{
inline constexpr int kLabelY = 0;
inline constexpr int kLabelHeight = 18;
inline constexpr int kDialY = 22;
inline constexpr int kDialSize = 72;
inline constexpr int kValueY = 94;
inline constexpr int kValueHeight = 19;
inline constexpr float kFaceRadius = 23.0f;
inline constexpr float kTrackRadius = 30.0f;
inline constexpr float kTrackWidth = 4.0f;
inline constexpr float kPointerInner = 9.0f;
inline constexpr float kPointerOuter = 19.0f;
inline constexpr float kPointerWidth = 2.5f;
} // namespace bigKnob

// Small knob, local to its cell
namespace smallKnob
{
inline constexpr int kDialSize = 36;
inline constexpr int kTextX = 42;
inline constexpr int kLineHeight = 18; // name on the first line, value on the second
inline constexpr float kFaceRadius = 11.0f;
inline constexpr float kTrackRadius = 15.0f;
inline constexpr float kTrackWidth = 3.5f;
inline constexpr float kPointerInner = 4.5f;
inline constexpr float kPointerOuter = 9.5f;
inline constexpr float kPointerWidth = 2.5f;
} // namespace smallKnob

// Freeze, local to its cell
namespace freeze
{
inline const Rect kButton { 17, 30, 80, 56 };
inline constexpr float kRadius = 6.0f;
} // namespace freeze

// Help bar
inline const Rect kHelpBar { 0, 710, 1000, 42 };
inline constexpr int kHelpNameGap = 12;

// Resize handle, bottom right (plan J3, B5)
inline constexpr int kResizeHandleSize = 16;

} // namespace confine::ui::layout
