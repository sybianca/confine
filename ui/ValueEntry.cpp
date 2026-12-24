// SPDX-License-Identifier: AGPL-3.0-only
#include "ValueEntry.h"

#include <cmath>
#include <cstdlib>
#include <limits>
#include <tuple>

#include "ControlGesture.h"
#include "Tempo.h"
#include "Theme.h"

namespace confine::ui
{

int nearestNote (Param timeParam, double ms, double bpm, int preferred) noexcept
{
    const auto& time = infoOf (timeParam);
    int best = 1;
    auto bestScore = std::tuple { std::numeric_limits<double>::max(), 0, 0 };
    for (int note = 1; note <= ControlGesture::kNotes; ++note)
    {
        const auto d = tempo::noteDuration (note, bpm, time.min, time.max);
        // Distances within the tempo tolerance are equal.
        const double distance = std::round (std::abs (d.ms - ms) / tempo::kToleranceMs);
        const auto score = std::tuple { distance, note == preferred ? 0 : 1, std::abs (d.halvings) };
        if (score < bestScore)
        {
            bestScore = score;
            best = note;
        }
    }
    return best;
}

std::optional<std::vector<ParameterWrite>> parseEntry (Param param, const juce::String& text,
                                                       const ParameterValues& current, double bpm)
{
    const auto input = text.trim().toStdString(); // UTF-8
    const bool isTime = param == Param::preDelay || param == Param::size;
    const auto sync = param == Param::preDelay ? Param::preDelaySync : Param::sizeSync;

    if (isTime)
        if (const auto note = params::fromText (infoOf (sync), input))
            return std::vector<ParameterWrite> { { sync, *note } };

    const auto value = params::fromText (infoOf (param), input);
    if (! value)
        return std::nullopt;

    if (isTime && current[indexOf (sync)] >= 0.5)
    {
        const int note = nearestNote (param, *value, bpm, juce::roundToInt (current[indexOf (sync)]));
        return std::vector<ParameterWrite> { { sync, static_cast<double> (note) } };
    }
    return std::vector<ParameterWrite> { { param, *value } };
}

ValueEntry::ValueEntry()
{
    editor_.setFont (fonts_->regular (theme::kFontBodyPx));
    editor_.setJustification (juce::Justification::centred);
    editor_.setColour (juce::TextEditor::backgroundColourId, theme::kHelpBackground);
    editor_.setColour (juce::TextEditor::textColourId, theme::kText);
    editor_.setColour (juce::TextEditor::highlightColourId, theme::kSelected);
    editor_.setColour (juce::TextEditor::highlightedTextColourId, theme::kTextHot);
    editor_.setColour (juce::TextEditor::outlineColourId, theme::kToggleBorder);
    editor_.setColour (juce::TextEditor::focusedOutlineColourId, theme::kFocusRing);
    editor_.setColour (juce::CaretComponent::caretColourId, theme::kText);
    editor_.setIndents (0, 0);
    editor_.onReturnKey = [this] { finish (true); };
    editor_.onEscapeKey = [this] { finish (false); };
    editor_.onFocusLost = [this]
    {
        // The message is posted: it may arrive after the field has been opened again.
        if (! editor_.hasKeyboardFocus (true))
            finish (true);
    };
    addAndMakeVisible (editor_);
    setVisible (false);
}

void ValueEntry::open (const juce::String& initialText, const juce::String& accessibleName)
{
    editor_.setTitle (accessibleName);
    editor_.setText (initialText, false);
    setVisible (true);
    toFront (false);
    editor_.grabKeyboardFocus();
    editor_.selectAll();
}

void ValueEntry::close() { setVisible (false); }

// Once per opening: hiding the field loses the focus, which must not commit again.
void ValueEntry::finish (bool commit)
{
    if (! isOpen())
        return;
    const auto typed = editor_.getText();
    close();
    if (commit)
    {
        if (onCommit)
            onCommit (typed);
    }
    else if (onCancel)
    {
        onCancel();
    }
}

void ValueEntry::resized() { editor_.setBounds (getLocalBounds()); }

} // namespace confine::ui
