// SPDX-License-Identifier: AGPL-3.0-only
#include "Editor.h"

#include <algorithm>
#include <functional>

#include "Accessibility.h"
#include "Control.h"
#include "Layout.h"
#include "Strings.h"
#include "Theme.h"

namespace confine::ui
{
namespace
{
constexpr auto kScaleKey = "windowScalePercent";
constexpr int kSaveDelayMs = 500;        // one write of the settings file per resize, not per pixel
constexpr int kKeyStepPercent = 5;       // one arrow key on the resize handle
constexpr float kHandleLineInsetPx = 4.0f;
constexpr float kHandleLineStepPx = 4.0f;
constexpr int kHandleLines = 2;
constexpr float kHandleStrokePx = 1.0f;

int widthAt (int percent) noexcept { return juce::roundToInt (layout::kWidth * percent / 100.0); }
int heightAt (int percent) noexcept { return juce::roundToInt (layout::kHeight * percent / 100.0); }

int clampPercent (int percent) noexcept
{
    return std::clamp (percent, layout::kMinScalePercent, layout::kMaxScalePercent);
}

std::unique_ptr<juce::PropertiesFile> openSettings (const juce::File& file)
{
    juce::PropertiesFile::Options options;
    options.millisecondsBeforeSaving = kSaveDelayMs; // the destructor saves what is still pending
    return std::make_unique<juce::PropertiesFile> (file, options);
}
} // namespace

// The corner handle, not scaled with the window.
class Editor::ResizeHandle final : public juce::ResizableCornerComponent
{
public:
    ResizeHandle (juce::Component& editor, juce::ComponentBoundsConstrainer* limits)
        : juce::ResizableCornerComponent (&editor, limits)
    {
        setTitle (text (strings::kResizeWindow));
        setWantsKeyboardFocus (true);
        setExplicitFocusOrder (focus::resizeHandle);
        setAlwaysOnTop (true);
    }

    std::function<void (int)> onStep; // +1 larger, -1 smaller

    bool keyPressed (const juce::KeyPress& key) override
    {
        const int code = key.getKeyCode();
        const bool larger = code == juce::KeyPress::upKey || code == juce::KeyPress::rightKey;
        if (! larger && code != juce::KeyPress::downKey && code != juce::KeyPress::leftKey)
            return false;
        onStep (larger ? 1 : -1);
        return true;
    }

    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat().reduced (kHandleStrokePx);
        g.setColour (isMouseOverOrDragging() ? theme::kText : theme::kTextMuted);
        for (int i = 0; i < kHandleLines; ++i)
        {
            const float inset = kHandleLineInsetPx + static_cast<float> (i) * kHandleLineStepPx;
            g.drawLine (area.getX() + inset, area.getBottom(), area.getRight(), area.getY() + inset, kHandleStrokePx);
        }
        if (hasKeyboardFocus (false))
        {
            g.setColour (theme::kFocusRing);
            g.drawRect (getLocalBounds().toFloat(), theme::kFocusRingWidthPx);
        }
    }

    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override { repaint(); }
};

juce::File Editor::defaultSettingsFile()
{
    juce::PropertiesFile::Options options;
    options.applicationName = strings::kProductName;
    options.folderName = strings::kProductName;
    options.filenameSuffix = "settings";
    options.osxLibrarySubFolder = "Application Support";
    return options.getDefaultFile();
}

Editor::Editor (juce::AudioProcessor& p, const Context& c, const juce::File& settingsFile)
    : juce::AudioProcessorEditor (p), context_ (c), view_ (c), settings_ (openSettings (settingsFile))
{
    setOpaque (true);
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);
    view_.setExplicitFocusOrder (focus::previousPreset);
    addAndMakeVisible (view_);

    // The session's size, else the last one chosen in any instance.
    int percent = context_.windowScalePercent.load();
    if (percent <= 0)
        percent = settings_->getIntValue (kScaleKey, layout::kDefaultScalePercent);
    percent = clampPercent (percent);

    setResizable (true, false); // our own handle: 16 px, focusable
    setResizeLimits (widthAt (layout::kMinScalePercent), heightAt (layout::kMinScalePercent),
                     widthAt (layout::kMaxScalePercent), heightAt (layout::kMaxScalePercent));
    getConstrainer()->setFixedAspectRatio (static_cast<double> (layout::kWidth) / layout::kHeight);

    handle_ = std::make_unique<ResizeHandle> (*this, getConstrainer());
    handle_->onStep = [this] (int direction) { applyScale (percent_ + direction * kKeyStepPercent); };
    addAndMakeVisible (*handle_);

    applyScale (percent);
    percent_ = percent;
    context_.windowScalePercent.store (percent);
}

Editor::~Editor() = default;

void Editor::applyScale (int percent)
{
    const int clamped = clampPercent (percent);
    setSize (widthAt (clamped), heightAt (clamped));
    resized(); // also when the size did not change
}

void Editor::paint (juce::Graphics& g) { g.fillAll (theme::kBackground); }

void Editor::resized()
{
    // A host may ignore the fixed proportions: the whole window stays visible.
    const float scale = std::min (static_cast<float> (getWidth()) / layout::kWidth,
                                  static_cast<float> (getHeight()) / layout::kHeight);
    view_.setTransform (juce::AffineTransform::scale (scale));
    if (handle_ != nullptr)
        handle_->setBounds (getWidth() - layout::kResizeHandleSize, getHeight() - layout::kResizeHandleSize,
                            layout::kResizeHandleSize, layout::kResizeHandleSize);

    if (percent_ == 0) // still opening
        return;
    const int percent = clampPercent (juce::roundToInt (scale * 100.0f));
    if (percent == percent_)
        return;
    percent_ = percent;
    context_.windowScalePercent.store (percent);
    processor.updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged (true));
    settings_->setValue (kScaleKey, percent);
}

} // namespace confine::ui
