// SPDX-License-Identifier: AGPL-3.0-only
// The preset list shown over the curve (CONF-36), bounds = layout::kCurve: five categories and a scrolling
// two-column list. Everything is on the tiles (plan J3, D1, D2): rename and delete icons on the current,
// hovered or focused user tile, "Save current" as a dashed tile after the user presets, and every question
// inside the tile it is about.
// Escape or a choice calls onClose; the owner hides the browser, and calls open() each time it shows it.
#pragma once

#include <functional>
#include <memory>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "Context.h"
#include "Fonts.h"
#include "PresetBar.h"
#include "Strings.h"

namespace confine::ui
{

// Component properties that PresetButton::paintButton reads on a tile.
inline constexpr const char* kTrailingSpaceProperty = "trailingSpace"; // px kept free at the right end
inline constexpr const char* kLitProperty = "lit";                     // pointer on the icons of the tile

// Draws the focus ring on the edge of a focused button and returns the face, set apart from it; `area`
// unchanged otherwise. Used by every button of the bar and of the browser (defined in PresetBar.cpp).
juce::Rectangle<float> paintFocusRing (juce::Graphics&, const juce::Button&, juce::Rectangle<float> area,
                                       float radius);

class PresetBrowser final : public juce::Component
{
public:
    explicit PresetBrowser (const Context&);

    std::function<void()> onClose;

    void open(); // shows the category of the current preset and takes the keyboard
    void refresh();

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    enum class Question { none, save, replace, rename, remove };

    // The open question, in the place of a tile.
    struct Form final : juce::Component
    {
        bool filled = false; // on a preset's tile, not on the save tile
        void paint (juce::Graphics&) override;
    };

    void showCategory (int);
    void rebuild();
    void choose (const juce::String& name);
    void ask (Question, const juce::String& presetName);
    void confirm();
    void endQuestion();
    void showError (PresetStore::Error);
    void nameEdited();
    void layoutForm();
    void scrollTo (juce::Rectangle<int>);
    juce::String listSignature() const;

    Context context_;
    int category_ = 0;
    Question question_ = Question::none;
    juce::String subject_; // the preset being renamed, replaced or deleted
    juce::String built_;   // listSignature() of the tiles on screen

    std::vector<std::unique_ptr<PresetButton>> categories_;
    juce::Component content_; // the scrolled page
    juce::Viewport list_;
    std::vector<std::unique_ptr<juce::Component>> items_;
    std::vector<std::unique_ptr<juce::Component>> retired_; // the previous ones: one may be running its onClick

    Form form_; // one question at a time
    juce::Label prompt_, error_;
    juce::Label note_; // under the list: nothing saved yet, or a file that could not be read
    juce::TextEditor editor_;
    PresetButton confirm_, cancel_;
    juce::SharedResourcePointer<Fonts> fonts_;
};

} // namespace confine::ui
