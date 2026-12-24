// SPDX-License-Identifier: AGPL-3.0-only
#include "PresetBrowser.h"
#include "ControlGesture.h"

#include "Accessibility.h"
#include "Control.h"
#include "Layout.h"
#include "Theme.h"

namespace confine::ui
{
namespace
{
namespace area = layout::browser;

constexpr int kNumCategories = static_cast<int> (strings::kCategoryNames.size());
constexpr int kUserCategory = kNumCategories - 1;
constexpr int kScrollBarWidth = 8;
constexpr int kLineHeight = 24;
const int kContentWidth = area::kList.getWidth() - kScrollBarWidth;
constexpr float kBorderPx = 1.0f;

// Icons of a user tile, from the tile's right edge
constexpr int kIconButtonPx = 28;
constexpr int kRenameIconFromRight = 72;
constexpr int kDeleteIconFromRight = 38;
constexpr int kIconsSpanPx = kRenameIconFromRight + 6; // the name stops before the icons
constexpr float kIconStrokePx = 1.4f;
constexpr const char* kPenPath = "M3 13l1-3.5L11 2.5l2.5 2.5L6.5 12z"; // in a box of layout::kIconSize
constexpr const char* kBinPath = "M3 4h10M6 4V2.5h4V4M4.5 4l.7 9.5h5.6L11.5 4";

// The save tile
constexpr float kDashPx = 4.0f;
constexpr float kDashGapPx = 3.0f;
constexpr float kPlusPx = 9.0f;
constexpr float kPlusGapPx = 6.0f;
constexpr float kPlusStrokePx = 1.4f;
constexpr float kHoverAlpha = 0.5f;

// The question inside a tile
constexpr int kFieldHeight = 24;
constexpr int kFieldIndentPx = 8;
constexpr int kFormInsetPx = 12;       // on a preset's tile; none in the save tile's place
constexpr int kRenameFieldY = 4;
constexpr int kRenameButtonsY = 30;
constexpr int kDeletePromptY = 3;
constexpr int kDeletePromptHeight = 22;
constexpr int kDeleteButtonsY = 28;
constexpr int kSaveFieldY = 2;
constexpr int kSaveButtonsY = 32;
constexpr int kCancelWidth = 72;
constexpr int kConfirmWidth = 64;
constexpr int kSaveCancelWidth = 68;
constexpr int kSaveConfirmWidth = 70;
constexpr int kButtonGap = 8;
constexpr int kSaveButtonGap = 6;
constexpr int kTextGap = 4;
constexpr juce::juce_wchar kEllipsis = 0x2026;

using Style = PresetButton::Style;

int columnWidth() { return (kContentWidth - area::kColumnGap) / area::kColumns; }

// Width of the replace question, left of its two buttons.
int replacePromptWidth() { return columnWidth() - kSaveConfirmWidth - kSaveButtonGap - kSaveCancelWidth - kTextGap; }

// `pattern` with `name` in place of "{0}", the name shortened until the sentence fits `width`.
juce::String fitted (const juce::String& pattern, const juce::String& name, const juce::Font& font, int width)
{
    auto sentence = pattern.replace ("{0}", name);
    for (int kept = name.length() - 1;
         kept > 0 && juce::GlyphArrangement::getStringWidthInt (font, sentence) > width; --kept)
        sentence = pattern.replace ("{0}", name.substring (0, kept).trimEnd() + juce::String::charToString (kEllipsis));
    return sentence;
}

// Rename or delete: painted only when its tile shows it, but always there for Tab and screen readers.
class IconButton final : public juce::Button
{
public:
    IconButton (const juce::String& title, const char* svgPath)
        : juce::Button (title), icon_ (juce::Drawable::parseSVGPath (svgPath))
    {
        setTitle (title);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    std::function<void()> onFocus;

    void setRevealed (bool revealed)
    {
        revealed_ = revealed;
        repaint();
    }

    void focusGained (FocusChangeType) override
    {
        if (onFocus)
            onFocus();
        repaint();
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        if (! revealed_ && ! hasKeyboardFocus (false))
            return;
        const auto face = paintFocusRing (g, *this, getLocalBounds().toFloat(), layout::kCornerRadius);
        if (highlighted || down)
        {
            g.setColour (theme::kKnobFaceHot);
            g.fillRoundedRectangle (face, layout::kCornerRadius);
        }
        g.setColour (theme::kToggleBorder);
        g.drawRoundedRectangle (face.reduced (kBorderPx * 0.5f), layout::kCornerRadius, kBorderPx);

        const auto centre = getLocalBounds().toFloat().getCentre();
        constexpr float kHalfBox = layout::kIconSize * 0.5f;
        g.setColour (theme::kText);
        g.strokePath (icon_, juce::PathStrokeType (kIconStrokePx),
                      juce::AffineTransform::translation (centre.x - kHalfBox, centre.y - kHalfBox));
    }

private:
    juce::Path icon_;
    bool revealed_ = false;
};

// A user preset: its tile with the two icons on top.
class UserTile final : public juce::Component
{
public:
    UserTile (std::unique_ptr<PresetButton> tile, std::unique_ptr<IconButton> rename,
              std::unique_ptr<IconButton> remove, bool current)
        : tile_ (std::move (tile)), rename_ (std::move (rename)), remove_ (std::move (remove)), current_ (current)
    {
        tile_->getProperties().set (kTrailingSpaceProperty, kIconsSpanPx);
        addAndMakeVisible (*tile_);
        for (auto* icon : { rename_.get(), remove_.get() })
        {
            icon->onFocus = [this]
            {
                focused_ = true;
                update();
            };
            addAndMakeVisible (*icon);
        }
        addMouseListener (this, true);
        update();
    }

    std::function<void()> onTabbedTo;

    void resized() override
    {
        tile_->setBounds (getLocalBounds());
        const int y = (getHeight() - kIconButtonPx) / 2;
        rename_->setBounds (getWidth() - kRenameIconFromRight, y, kIconButtonPx, kIconButtonPx);
        remove_->setBounds (getWidth() - kDeleteIconFromRight, y, kIconButtonPx, kIconButtonPx);
    }

    void mouseEnter (const juce::MouseEvent&) override
    {
        hovered_ = true;
        update();
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        hovered_ = isMouseOver (true); // still true when moving from the tile to an icon
        update();
    }

    void focusOfChildComponentChanged (FocusChangeType cause) override
    {
        focused_ = hasKeyboardFocus (true);
        update();
        if (focused_ && cause == focusChangedByTabKey && onTabbedTo)
            onTabbedTo();
    }

private:
    void update()
    {
        tile_->getProperties().set (kLitProperty, hovered_);
        tile_->repaint();
        rename_->setRevealed (current_ || hovered_ || focused_);
        remove_->setRevealed (current_ || hovered_ || focused_);
    }

    std::unique_ptr<PresetButton> tile_;
    std::unique_ptr<IconButton> rename_, remove_;
    bool current_ = false, hovered_ = false, focused_ = false;
};

// "+ Save current", a dashed tile. The plus is drawn: it is not part of the text.
class SaveTile final : public juce::Button
{
public:
    explicit SaveTile (const juce::String& label) : juce::Button (label)
    {
        setButtonText (label);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    std::function<void()> onTabbedTo;

    void focusGained (FocusChangeType cause) override
    {
        if (cause == focusChangedByTabKey && onTabbedTo)
            onTabbedTo();
        repaint();
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto face = paintFocusRing (g, *this, getLocalBounds().toFloat(), layout::kCornerRadius);
        if (highlighted || down)
        {
            g.setColour (theme::kSelected.withMultipliedAlpha (kHoverAlpha));
            g.fillRoundedRectangle (face, layout::kCornerRadius);
        }

        juce::Path outline, dashed;
        outline.addRoundedRectangle (face.reduced (kBorderPx * 0.5f), layout::kCornerRadius);
        const float dashes[] { kDashPx, kDashGapPx };
        juce::PathStrokeType (kBorderPx).createDashedStroke (dashed, outline, dashes, juce::numElementsInArray (dashes));
        g.setColour (theme::kToggleBorder);
        g.fillPath (dashed);

        const auto font = fonts_->regular (theme::kFontLargePx);
        const auto textWidth = static_cast<float> (juce::GlyphArrangement::getStringWidthInt (font, getButtonText()));
        const auto centre = getLocalBounds().toFloat().getCentre();
        const float left = centre.x - (kPlusPx + kPlusGapPx + textWidth) * 0.5f;
        g.setColour (theme::kText);
        g.drawLine (left, centre.y, left + kPlusPx, centre.y, kPlusStrokePx);
        g.drawLine (left + kPlusPx * 0.5f, centre.y - kPlusPx * 0.5f, left + kPlusPx * 0.5f,
                    centre.y + kPlusPx * 0.5f, kPlusStrokePx);
        g.setFont (font);
        g.drawText (getButtonText(), getLocalBounds().withLeft (juce::roundToInt (left + kPlusPx + kPlusGapPx)),
                    juce::Justification::centredLeft, false);
    }

private:
    juce::SharedResourcePointer<Fonts> fonts_;
};

void styleLabel (juce::Label& label, const juce::Font& font, juce::Colour colour)
{
    label.setFont (font);
    label.setColour (juce::Label::textColourId, colour);
    label.setBorderSize ({});
    label.setMinimumHorizontalScale (1.0f);
}
} // namespace

PresetBrowser::PresetBrowser (const Context& c)
    : context_ (c), confirm_ (Style::action, {}), cancel_ (Style::action, text (strings::kCancel))
{
    setOpaque (true);
    setWantsKeyboardFocus (true);
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);
    setExplicitFocusOrder (focus::presetBrowser);
    setTitle (text (strings::kBrowsePresets));

    for (int i = 0; i < kNumCategories; ++i)
    {
        auto button = std::make_unique<PresetButton> (Style::category,
                                                      text (strings::kCategoryNames[static_cast<std::size_t> (i)]));
        button->setComponentID ("category" + juce::String (i));
        button->onClick = [this, i] { showCategory (i); };
        addAndMakeVisible (*button);
        categories_.push_back (std::move (button));
    }

    list_.setViewedComponent (&content_, false);
    list_.setScrollBarsShown (true, false);
    list_.setScrollBarThickness (kScrollBarWidth);
    addAndMakeVisible (list_);

    styleLabel (prompt_, fonts_->regular (theme::kFontBodyPx), theme::kText);
    styleLabel (error_, fonts_->regular (theme::kFontSmallPx), theme::kTextMuted);
    styleLabel (note_, fonts_->regular (theme::kFontBodyPx), theme::kTextMuted);
    prompt_.setComponentID ("question");
    error_.setComponentID ("message");
    note_.setComponentID ("message"); // never shown together with error_

    editor_.setComponentID ("nameEditor");
    editor_.setFont (fonts_->regular (theme::kFontBodyPx));
    editor_.setIndents (kFieldIndentPx, 0);
    editor_.setJustification (juce::Justification::centredLeft);
    editor_.setInputRestrictions (presetfile::kMaxNameLength);
    editor_.setTextToShowWhenEmpty (text (strings::kPresetNamePlaceholder), theme::kTextMuted);
    editor_.setTitle (text (strings::kPresetNamePlaceholder));
    editor_.setColour (juce::TextEditor::backgroundColourId, theme::kHelpBackground);
    editor_.setColour (juce::TextEditor::textColourId, theme::kText);
    editor_.setColour (juce::TextEditor::outlineColourId, theme::kSeparator);
    editor_.setColour (juce::TextEditor::focusedOutlineColourId, theme::kFocusRing);
    editor_.onReturnKey = [this] { confirm(); };
    editor_.onEscapeKey = [this] { endQuestion(); };
    editor_.onTextChange = [this] { nameEdited(); };

    confirm_.setComponentID ("confirm");
    confirm_.setToggleState (true, juce::dontSendNotification); // the filled button
    confirm_.onClick = [this] { confirm(); };
    cancel_.setComponentID ("cancel");
    cancel_.onClick = [this] { endQuestion(); };

    for (auto* child : std::initializer_list<juce::Component*> { &prompt_, &editor_, &cancel_, &confirm_, &error_ })
        form_.addChildComponent (child);
    cancel_.setVisible (true);
    confirm_.setVisible (true);
    content_.addChildComponent (form_);
    addChildComponent (note_);
}

void PresetBrowser::Form::paint (juce::Graphics& g)
{
    if (! filled)
        return;
    g.setColour (theme::kSelected);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), layout::kCornerRadius);
}

void PresetBrowser::open()
{
    context_.presets.store().rescan(); // another instance may have saved
    const int current = context_.presets.currentIndex();
    category_ = current >= 0 ? context_.presets.store().get (current).category : 0;
    built_.clear();
    endQuestion();
    if (isShowing())
        grabKeyboardFocus();
}

void PresetBrowser::refresh()
{
    if (question_ == Question::none && listSignature() != built_)
        rebuild();
}

// Everything the list shows, so that the 30 Hz refresh rebuilds only on a change.
juce::String PresetBrowser::listSignature() const
{
    const auto& store = context_.presets.store();
    juce::String signature;
    signature << category_ << '\n' << context_.presets.currentName() << '\n' << store.unreadableCount();
    for (int i = 0; i < store.size(); ++i)
        if (store.get (i).category == category_)
            signature << '\n' << store.get (i).name;
    return signature;
}

void PresetBrowser::showCategory (int category)
{
    category_ = category;
    endQuestion();
}

void PresetBrowser::rebuild()
{
    built_ = listSignature();
    const auto& store = context_.presets.store();
    const int current = context_.presets.currentIndex();

    for (int i = 0; i < kNumCategories; ++i)
        categories_[static_cast<std::size_t> (i)]->setToggleState (i == category_, juce::dontSendNotification);

    for (auto& item : items_)
        content_.removeChildComponent (item.get());
    retired_ = std::move (items_);
    items_.clear();

    int cell = 0;
    const auto nextCell = [&cell]
    {
        const int column = cell % area::kColumns, row = cell / area::kColumns;
        ++cell;
        return juce::Rectangle<int> (column * (columnWidth() + area::kColumnGap),
                                     row * (area::kTileHeight + area::kRowGap), columnWidth(), area::kTileHeight);
    };
    const auto add = [this] (std::unique_ptr<juce::Component> item, juce::Rectangle<int> bounds)
    {
        item->setBounds (bounds);
        content_.addAndMakeVisible (*item);
        items_.push_back (std::move (item));
    };

    const bool saving = question_ == Question::save || question_ == Question::replace;
    const bool onTile = question_ == Question::rename || question_ == Question::remove;

    bool any = false;
    for (int i = 0; i < store.size(); ++i)
    {
        const auto& preset = store.get (i);
        if (preset.category != category_)
            continue;
        any = true;
        const auto name = preset.name;
        const auto bounds = nextCell();
        if (onTile && name == subject_)
        {
            form_.setBounds (bounds);
            continue;
        }
        auto tile = std::make_unique<PresetButton> (Style::tile, name);
        tile->setComponentID ("tile:" + name);
        tile->onClick = [this, name] { choose (name); };
        tile->setDescriptionLine (preset.description);
        tile->setToggleState (i == current, juce::dontSendNotification);

        if (store.isFactory (i))
        {
            add (std::move (tile), bounds);
            continue;
        }
        const auto icon = [this, &name] (const char* label, const char* path, const char* id, Question question)
        {
            auto button = std::make_unique<IconButton> (text (label) + " " + name, path);
            button->setComponentID (id + name);
            button->onClick = [this, name, question] { ask (question, name); };
            return button;
        };
        auto row = std::make_unique<UserTile> (
            std::move (tile), icon (strings::kRename, kPenPath, "rename:", Question::rename),
            icon (strings::kDelete, kBinPath, "delete:", Question::remove), i == current);
        row->setComponentID ("row:" + name);
        row->onTabbedTo = [this, bounds] { scrollTo (bounds); };
        add (std::move (row), bounds);
    }

    if (category_ == kUserCategory)
    {
        const auto bounds = nextCell();
        if (saving)
        {
            form_.setBounds (bounds);
        }
        else
        {
            auto save = std::make_unique<SaveTile> (text (strings::kSaveCurrent));
            save->setComponentID ("save");
            save->onClick = [this] { ask (Question::save, {}); };
            save->onTabbedTo = [this, bounds] { scrollTo (bounds); };
            add (std::move (save), bounds);
        }
    }

    const int rows = (cell + area::kColumns - 1) / area::kColumns;
    content_.setSize (kContentWidth, rows * (area::kTileHeight + area::kRowGap));
    form_.filled = onTile;
    form_.setVisible (question_ != Question::none);
    form_.repaint();
    layoutForm();

    juce::String note;
    if (category_ == kUserCategory && question_ == Question::none)
    {
        if (store.unreadableCount() > 0)
            note = text (strings::kErrorRead);
        else if (! any)
            note = text (strings::kNoUserPresets);
    }
    note_.setText (note, juce::dontSendNotification);
    note_.setVisible (note.isNotEmpty());
    resized();
    if (question_ != Question::none)
        scrollTo (form_.getBounds());
}

void PresetBrowser::scrollTo (juce::Rectangle<int> cell)
{
    int y = list_.getViewPositionY();
    y = juce::jmax (y, cell.getBottom() - list_.getViewHeight());
    y = juce::jmin (y, cell.getY());
    list_.setViewPosition (0, y);
}

void PresetBrowser::layoutForm()
{
    const bool saving = question_ == Question::save || question_ == Question::replace;
    const bool removing = question_ == Question::remove;
    const int width = columnWidth();
    const int inset = saving ? 0 : kFormInsetPx;
    const int buttonsY = saving ? kSaveButtonsY : (removing ? kDeleteButtonsY : kRenameButtonsY);
    const int confirmWidth = saving ? kSaveConfirmWidth : kConfirmWidth;
    const int cancelWidth = saving ? kSaveCancelWidth : kCancelWidth;

    // A second click must not confirm what destroys: "Delete" stays clear of the bin that asked for
    // it, and "Replace" changes places with Cancel, where "Save" was.
    const int rightInset = removing ? kRenameIconFromRight + kButtonGap : inset;
    const int gap = saving ? kSaveButtonGap : kButtonGap;
    const bool cancelLast = question_ == Question::replace;
    auto buttons = juce::Rectangle<int> (0, buttonsY, width - rightInset, kFieldHeight);
    auto& last = cancelLast ? cancel_ : confirm_;
    auto& first = cancelLast ? confirm_ : cancel_;
    last.setBounds (buttons.removeFromRight (cancelLast ? cancelWidth : confirmWidth));
    buttons.removeFromRight (gap);
    first.setBounds (buttons.removeFromRight (cancelLast ? confirmWidth : cancelWidth));
    buttons.removeFromRight (kTextGap);
    const auto besideButtons = buttons.withTrimmedLeft (inset);

    editor_.setBounds (inset, saving ? kSaveFieldY : kRenameFieldY, width - 2 * inset, kFieldHeight);
    // The error line, and the replace question, lie left of the buttons; the delete question above them.
    error_.setBounds (besideButtons);
    prompt_.setBounds (removing ? juce::Rectangle<int> (inset, kDeletePromptY, width - 2 * inset, kDeletePromptHeight)
                                : besideButtons);
}

void PresetBrowser::choose (const juce::String& name)
{
    ControlGesture::closeAll (context_.parameters);
    context_.presets.load (context_.presets.store().indexOfName (name));
    question_ = Question::none;
    rebuild();
    if (onClose != nullptr)
        onClose();
}

void PresetBrowser::ask (Question question, const juce::String& presetName)
{
    question_ = question;
    subject_ = presetName;

    const bool typing = question != Question::remove;
    const char* action = strings::kSave;
    const char* pattern = nullptr; // the question, if it has a text
    int promptWidth = 0;
    auto size = theme::kFontSmallPx;
    if (question == Question::replace)
    {
        action = strings::kReplace;
        pattern = strings::kConfirmReplace;
        promptWidth = replacePromptWidth();
    }
    else if (question == Question::rename)
    {
        action = strings::kRename;
    }
    else if (question == Question::remove)
    {
        action = strings::kDelete;
        pattern = strings::kConfirmDelete;
        promptWidth = columnWidth() - 2 * kFormInsetPx;
        size = theme::kFontBodyPx;
    }

    // A long name is cut on screen only: screen readers hear the whole question on the buttons.
    const auto font = fonts_->regular (size);
    juce::String shown, whole;
    if (pattern != nullptr)
    {
        shown = fitted (text (pattern), subject_, font, promptWidth);
        whole = text (pattern).replace ("{0}", subject_);
    }
    prompt_.setFont (font);
    prompt_.setText (shown, juce::dontSendNotification);
    prompt_.setVisible (shown.isNotEmpty());
    confirm_.setButtonText (text (action));
    confirm_.setTitle (text (action));
    confirm_.setDescription (whole);
    cancel_.setDescription (whole);

    editor_.setVisible (typing);
    if (typing)
    {
        editor_.setText (subject_, false);
        editor_.setTitle (question == Question::rename ? text (strings::kRename) + " " + subject_
                                                       : text (strings::kPresetNamePlaceholder));
    }
    error_.setText ({}, juce::dontSendNotification);
    error_.setVisible (false);
    rebuild();

    if (isShowing())
    {
        if (typing && question != Question::replace)
        {
            editor_.grabKeyboardFocus();
            editor_.selectAll();
        }
        else
        {
            cancel_.grabKeyboardFocus(); // the safe answer
        }
    }
}

// Another name is another question: it must not replace the preset that was asked about.
void PresetBrowser::nameEdited()
{
    // The editor reports a change late: only a different name ends the replace question.
    if (question_ != Question::replace || presetfile::cleanName (editor_.getText()).equalsIgnoreCase (subject_))
        return;
    question_ = Question::save;
    subject_.clear();
    prompt_.setText ({}, juce::dontSendNotification);
    prompt_.setVisible (false);
    confirm_.setButtonText (text (strings::kSave));
    confirm_.setTitle (text (strings::kSave));
    confirm_.setDescription ({});
    cancel_.setDescription ({});
    layoutForm();
}

void PresetBrowser::confirm()
{
    auto& store = context_.presets.store();
    auto& session = context_.presets;
    using Error = PresetStore::Error;

    if (question_ == Question::save || question_ == Question::replace)
    {
        const bool replacing = question_ == Question::replace;
        const auto name = presetfile::cleanName (replacing ? subject_ : editor_.getText());
        const auto error = store.saveUser (name, context_.parameters.read(), replacing);
        if (error == Error::nameTaken)
        {
            ask (Question::replace, store.get (store.indexOfName (name)).name);
            return;
        }
        if (error != Error::none)
        {
            showError (error);
            return;
        }
        if (replacing)
            session.replaced (name, context_.parameters.read());
        session.setCurrent (store.indexOfName (name));
        category_ = kUserCategory;
    }
    else if (question_ == Question::rename)
    {
        const auto name = presetfile::cleanName (editor_.getText());
        const auto error = store.rename (store.indexOfName (subject_), name);
        if (error != Error::none)
        {
            showError (error);
            return;
        }
        session.renameCurrent (subject_, name);
    }
    else if (question_ == Question::remove)
    {
        const auto error = store.remove (store.indexOfName (subject_));
        if (error != Error::none)
        {
            showError (error);
            return;
        }
        session.forget (subject_);
    }
    endQuestion();
}

void PresetBrowser::showError (PresetStore::Error error)
{
    using Error = PresetStore::Error;
    const char* message = strings::kErrorWrite;
    if (error == Error::emptyName)
        message = strings::kErrorEmptyName;
    else if (error == Error::nameTaken || error == Error::readOnly)
        message = strings::kErrorNameTaken;
    else if (error == Error::nameTooLong)
        message = strings::kErrorNameTooLong;
    else if (error == Error::cannotDelete)
        message = strings::kErrorDelete;
    error_.setText (text (message).replace ("{0}", juce::String (presetfile::kMaxNameLength)),
                    juce::dontSendNotification);
    error_.setVisible (true);
    if (question_ != Question::remove)
        prompt_.setVisible (false); // the same place
}

void PresetBrowser::endQuestion()
{
    const bool wasAsking = question_ != Question::none;
    question_ = Question::none;
    rebuild();
    if (wasAsking && isShowing())
        grabKeyboardFocus();
}

void PresetBrowser::paint (juce::Graphics& g) { g.fillAll (theme::kCurveBackground); }

void PresetBrowser::resized()
{
    auto column = area::kCategories;
    for (auto& button : categories_)
    {
        button->setBounds (column.removeFromTop (area::kCategoryHeight));
        column.removeFromTop (area::kCategoryGap);
    }

    auto list = area::kList;
    note_.setBounds (list.withTop (list.getBottom() - kLineHeight));
    if (note_.isVisible())
        list.removeFromBottom (kLineHeight);
    list_.setBounds (list);
}

bool PresetBrowser::keyPressed (const juce::KeyPress& key)
{
    if (key != juce::KeyPress::escapeKey)
        return false;
    if (question_ != Question::none)
        endQuestion();
    else if (onClose != nullptr)
        onClose();
    return true;
}

} // namespace confine::ui
