// SPDX-License-Identifier: AGPL-3.0-only
// One preset and its file format (CONF-36). The XML follows the session state of ADR 0002: real values
// by parameter id; a missing or unreadable value means the default, an unknown id is ignored.
#pragma once

#include <optional>

#include <juce_core/juce_core.h>

#include "ParameterSet.h"

namespace confine
{

struct Preset
{
    juce::String name;
    juce::String description; // factory presets only
    int category = 0;         // index in ui::strings::kCategoryNames
    ParameterValues values = defaultValues();
};

namespace presetfile
{
inline constexpr const char* kExtension = ".confinepreset";
inline constexpr const char* kRootTag = "ConfinePreset";
inline constexpr int kVersion = 1;
inline constexpr int kMaxFileBytes = 64 * 1024;
inline constexpr int kMaxNameLength = 64;
inline constexpr double kRoundTripTolerance = 1.0e-6; // relative
inline constexpr int kMaxTags = 256;                   // bounds the recursion of the XML parser

// Spaces at the ends and control characters removed: what a preset may be called, length aside.
juce::String cleanName (const juce::String&);

// The PARAM children shared by preset files and the session state. Bypass and Freeze are skipped.
void writeValues (juce::XmlElement&, const ParameterValues&);
ParameterValues readValues (const juce::XmlElement&);

// Bypass and Freeze are not written (plan J3, D4).
juce::String toText (const Preset&);

// Nullopt for anything that is not a preset of a known version, or longer than kMaxFileBytes.
std::optional<Preset> fromText (const juce::String&);
std::optional<Preset> fromFile (const juce::File&);
} // namespace presetfile

} // namespace confine
