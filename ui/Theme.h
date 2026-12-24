// SPDX-License-Identifier: AGPL-3.0-only
// Colours, type sizes and state constants of the window (docs/SPEC.md and docs/ui/mockup.html).
#pragma once

#include <juce_graphics/juce_graphics.h>

namespace confine::ui::theme
{

// Surfaces
inline const juce::Colour kBackground { 0xff2a2d2f };
inline const juce::Colour kCurveBackground { 0xff191b1d };
inline const juce::Colour kHelpBackground { 0xff222527 }; // also the preset name box
inline const juce::Colour kSelected { 0xff3a3f42 };       // chosen category and preset

// Text
inline const juce::Colour kText { 0xffecedea };
inline const juce::Colour kTextSecondary { 0xffa9afb2 };  // group titles
inline const juce::Colour kTextMuted { 0xffb4b9bb };      // header icons, preset descriptions, Sync off
inline const juce::Colour kTextHelp { 0xffc3c7c8 };
inline const juce::Colour kTextHot { 0xffffffff };        // label of the hovered or dragged knob
inline const juce::Colour kTickText { 0xffa3a9ac };

// Meaning: white = dry sound, blue = effect, orange = endless state
inline const juce::Colour kDry { 0xffecedea };
inline const juce::Colour kEffect { 0xff93cbea };
inline const juce::Colour kEndless { 0xfff5a06a };

// Controls
inline const juce::Colour kKnobFace { 0xff3a3f42 };
inline const juce::Colour kKnobFaceHot { 0xff4a5054 };
inline const juce::Colour kKnobTrack { 0xff50565a };
inline const juce::Colour kKnobPointer { 0xffecedea };
inline const juce::Colour kSeparator { 0xff50565a };      // group rules and button outlines
inline const juce::Colour kToggleBorder { 0xff6a7276 };
inline const juce::Colour kToggleOffFill { 0xff3a3f42 };
inline const juce::Colour kToggleOnText { 0xff1e1410 };   // on kEndless
inline const juce::Colour kPillOnFill { 0xffecedea };     // Sync on, active A/B slot
inline const juce::Colour kPillOnText { 0xff222527 };

// Curve
inline const juce::Colour kGridLine { 0xff2e3235 };
inline const juce::Colour kBaseline { 0xff5a6165 };
inline const juce::Colour kZoneFill { 0xffecedea };
inline constexpr float kZoneAlpha = 0.13f;

// States absent from the mockup (plan J3, B5). The focus ring needs 3:1 against its surroundings.
inline const juce::Colour kFocusRing { 0xffecedea };
inline constexpr float kFocusRingWidthPx = 2.0f;
inline constexpr float kDisabledAlpha = 0.4f;

// Type sizes are em sizes in pixels at 100 %, as CSS font-size in the mockup (see Fonts.h).
inline constexpr float kFontTitlePx = 17.0f;   // wordmark
inline constexpr float kFontValuePx = 15.0f;   // big knob value, Freeze button
inline constexpr float kFontLargePx = 14.0f;   // big knob label, preset names, categories, help bar
inline constexpr float kFontBodyPx = 13.0f;    // everything else
inline constexpr float kFontSmallPx = 12.0f;   // axis ticks, Sync; the smallest size allowed

} // namespace confine::ui::theme
