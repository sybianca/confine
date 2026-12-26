// SPDX-License-Identifier: AGPL-3.0-only
// Every text of the interface, in English. The bytes are UTF-8: build a juce::String with
// juce::String::fromUTF8 (or ui::text in Control.h), never with the const char* constructor.
// "{0}" and "{1}" are placeholders. No include of JUCE here: plugin/FactoryPresets.cpp uses it too.
// Parameter value texts ("Direct", "Off", "Bloom 40", units) come from engine/ParamTable.cpp.
#pragma once

#include <array>

namespace confine::ui::strings
{

inline constexpr const char* kProductName = "Confine";

// Group titles, in the order of layout::kBigGroups and kSmallGroups
inline constexpr std::array<const char*, 4> kBigGroupNames { "Start", "Space", "Time", "Blend" };
inline constexpr std::array<const char*, 3> kSmallGroupNames { "Motion", "Tone", "Level" };
inline constexpr std::array<const char*, 2> kCharacterGroupNames { "Character", "Sweep" };
// Under the "Sweep" title. Hosts and screen readers keep the full names below.
inline constexpr const char* kSweepAmountLabel = "Amount";
inline constexpr const char* kSweepRateLabel = "Rate";

inline constexpr std::array<const char*, 1> kDuckGroupNames { "Ducking" };
// Under the "Ducking" title. Hosts and screen readers keep the full names.
inline constexpr const char* kDuckEffectLabel = "Effect";
inline constexpr const char* kDuckDryLabel = "Dry";
inline constexpr const char* kDuckMeterLabel = "Reduction";
inline constexpr const char* kDuckMeterName = "Duck reduction";
inline constexpr const char* kDuckMeterHelp = "How much ducking lowers the sound right now.";
inline constexpr const char* kMinus = "\xe2\x88\x92";
inline constexpr const char* kDuckSourceLabel = "Source";

// Indexed as params::kAll (the names are those of the table, checked by a test)
inline constexpr std::array<const char*, 30> kParamNames {
    "Pre-delay", "Pre-delay sync", "Shape", "Size", "Size sync", "Spread", "Density", "Decay", "Freeze", "Rate",
    "Depth", "Low decay", "High decay", "Low cut", "High cut", "Width", "Mix", "Output", "Bypass",
    "Swirl", "Sweep", "Sweep rate", "Resonance", "Heat", "Shimmer",
    "Duck effect", "Duck source", "Threshold", "Release", "Duck dry"
};

// Help bar sentence, indexed as params::kAll. Bypass has no control in the window.
inline constexpr std::array<const char*, 30> kParamHelp {
    "Silence between your sound and the start of the effect.",
    "Locks Pre-delay to a note value at the host tempo.",
    "Left: swells, then stops. Centre: starts at once and fades. Right: swells, then fades.",
    "Longest gap between echoes. Short sounds like a room, long like separate repeats.",
    "Locks Size to a note value at the host tempo.",
    "0 % keeps all echoes in step, for a clear rhythm. Higher values scatter them into a wash.",
    "How much each echo multiplies. Low: you hear single repeats. High: a smooth tail.",
    "Time for the tail to fall by 60 dB. Fully right, it never ends and you can keep layering.",
    "Holds the current tail forever and stops listening to the input.",
    "Speed of the pitch movement inside the tail.",
    "Amount of pitch movement. A little softens ringing, a lot sounds detuned.",
    "How long the lows last, compared with Decay. Lower it to keep the bass clear.",
    "How long the highs last, compared with Decay. Lower it for a darker, more natural tail.",
    "Removes lows from the whole effect. Your dry sound is untouched.",
    "Removes highs from the whole effect. Your dry sound is untouched.",
    "Stereo width of the effect. 0 % is mono, 100 % is as generated.",
    "Balance between your sound and the effect. Use 100 % on a send track.",
    "Final level, dry sound included.",
    "",
    "Lets the movement pile up from echo to echo. 0 % keeps the tail in tune.",
    "A resonant filter that rises and falls across the effect. Your dry sound is untouched.",
    "Speed of the Sweep.",
    "How sharp the Sweep is. High values whistle.",
    "Saturates the echoes and lengthens the tail. At the very top, it never stops.",
    "Adds the octave above to the sound that enters the effect.",
    "Lowers the effect while the control signal plays.",
    "What commands Duck: this track, or the side-chain input.",
    "Level above which the sound steps back.",
    "Time the sound takes to come back.",
    "Lowers your dry sound too, for a pumping feel. 0 % leaves it untouched."
};
inline constexpr const char* kDefaultHelp = "Point at a control to see what it does. Double-click resets it, Shift makes fine moves.";

// Buttons on the controls
inline constexpr const char* kSync = "Sync";
inline constexpr const char* kFreezeOff = "Hold";
inline constexpr const char* kFreezeOn = "Held";
inline constexpr const char* kSyncedValue = "{0} \xc2\xb7 {1}"; // note, real duration: "1/4 . 500 ms"
inline constexpr const char* kDepthShort = "{0} \xe2\x86\x92 {1} ct"; // Depth set, Depth really obtained
inline constexpr const char* kDepthSpoken = "{0} cents, {1} obtained";
inline constexpr const char* kMixLock = "Keep Mix when changing presets";
inline constexpr const char* kMixUnlock = "Let presets change Mix";

// Response curve
inline constexpr const char* kCurveDescription = "Time response of the current settings";
inline constexpr const char* kInput = "Input";
inline constexpr const char* kDecayMark = "\xe2\x88\x92" "60 dB at {0}";
inline constexpr const char* kStopsAt = "Stops at {0}";
inline constexpr const char* kFrozen = "Frozen";
inline constexpr const char* kInfinity = "\xe2\x88\x9e";
inline constexpr const char* kAxisZero = "0";
inline constexpr const char* kAxisMilliseconds = "{0} ms";
inline constexpr const char* kAxisSeconds = "{0} s";

// Zone labels
inline constexpr const char* kZonePreDelay = "Pre-delay {0}";
inline constexpr const char* kZoneSwell = "Swell {0}";
inline constexpr const char* kZoneStartsAtOnce = "Starts at once";
inline constexpr const char* kZoneSize = "Longest echo {0}";
inline constexpr const char* kZoneSpreadNone = "All echoes land together";
inline constexpr const char* kZoneSpread = "First echoes, {0} to {1}";
inline constexpr const char* kZoneDensity = "Echo build-up";
inline constexpr const char* kZoneEndless = "Never ends";
inline constexpr const char* kZoneTail = "Tail {0}";
inline constexpr const char* kZoneFrozen = "Tail held, input closed";
inline constexpr const char* kZoneFreeze = "Holds the current tail";

// Preset bar and browser
inline constexpr const char* kPreviousPreset = "Previous preset";
inline constexpr const char* kNextPreset = "Next preset";
inline constexpr const char* kBrowsePresets = "Browse presets";
inline constexpr const char* kModifiedMark = "{0} *";
inline constexpr std::array<const char*, 5> kCategoryNames { "Spaces", "Echoes", "Swells", "Endless", "User" };
inline constexpr const char* kSaveCurrent = "Save current";
inline constexpr const char* kSave = "Save";
inline constexpr const char* kRename = "Rename";
inline constexpr const char* kDelete = "Delete";
inline constexpr const char* kCancel = "Cancel";
inline constexpr const char* kReplace = "Replace";
inline constexpr const char* kPresetNamePlaceholder = "Preset name";
inline constexpr const char* kConfirmDelete = "Delete \xe2\x80\x9c{0}\xe2\x80\x9d? This cannot be undone.";
inline constexpr const char* kConfirmReplace = "Replace the preset \xe2\x80\x9c{0}\xe2\x80\x9d?";
inline constexpr const char* kNoUserPresets = "No saved presets yet.";
inline constexpr const char* kErrorEmptyName = "Type a name first.";
inline constexpr const char* kErrorNameTaken = "That name is already used.";
inline constexpr const char* kErrorNameTooLong = "Use {0} characters at most.";
inline constexpr const char* kErrorWrite = "The preset could not be saved.";
inline constexpr const char* kErrorDelete = "The preset could not be deleted.";
inline constexpr const char* kErrorRead = "That preset file cannot be read.";

// Factory presets (CONF-41), in browser order
struct PresetText
{
    const char* name;
    const char* description;
};
inline constexpr std::array<PresetText, 24> kFactoryPresets { {
    { "Open field", "Long, smooth, natural" },
    { "Small lie", "Short room, slightly too wide" },
    { "Plaster hall", "Bright hall, dense and even" },
    { "Stairwell", "Hard walls, close by" },
    { "Tin roof", "Thin and metallic" },
    { "Deep cellar", "Dark, thick, slow to leave" },
    { "Loose steps", "Clusters that blur as they fade" },
    { "Straight line", "Single repeats, no blur" },
    { "Dotted road", "Dotted eighths that keep the tempo" },
    { "Quarter walls", "Wide quarter notes" },
    { "Worn tape", "Repeats that warm and wobble" },
    { "Wrong radio", "Echoes through a moving filter" },
    { "Before the hit", "Rises, then cuts" },
    { "Slow dawn", "Rises, then fades for a long time" },
    { "Rising tide", "A wide swell that turns" },
    { "Sharp intake", "A short breath backwards" },
    { "Paper lantern", "Swells and floats upwards" },
    { "Undertow", "A dark swell that pulls round" },
    { "No far wall", "Never ends, accepts new layers" },
    { "Held breath", "Play once, it stays" },
    { "Ladder of light", "An endless bed, an octave up" },
    { "Low furnace", "A saturated rumble" },
    { "Slow carousel", "A bed that keeps turning" },
    { "Searchlight", "A bed swept by a slow beam" },
} };

// Compare and history
inline constexpr const char* kUndo = "Undo";
inline constexpr const char* kRedo = "Redo";
inline constexpr const char* kSlotA = "A";
inline constexpr const char* kSlotB = "B";
inline constexpr const char* kCompareSlot = "Compare slot {0}";

// Screen readers and keyboard
inline constexpr const char* kValueEntryName = "New value for {0}";
inline constexpr const char* kResizeWindow = "Resize window";
inline constexpr const char* kSyncOn = "Synced to tempo";
inline constexpr const char* kSyncOff = "Free time";

} // namespace confine::ui::strings
