// SPDX-License-Identifier: AGPL-3.0-only
// The plug-in editor (CONF-31): hosts MainView, scales it from 75 to 200 % with fixed proportions (corner
// handle, plan J3, B5) and remembers the scale in the session and, for new instances, in a global
// settings file (B7). Context::windowScalePercent is 0 when the session holds no size yet. The handle also
// takes the arrow keys.
#pragma once

#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>

#include "Context.h"
#include "MainView.h"

namespace confine::ui
{

class Editor final : public juce::AudioProcessorEditor
{
public:
    // `settingsFile` holds the size new instances take; tests give a temporary one.
    Editor (juce::AudioProcessor&, const Context&, const juce::File& settingsFile = defaultSettingsFile());
    static juce::File defaultSettingsFile();
    ~Editor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class ResizeHandle;

    void applyScale (int percent);

    Context context_;
    MainView view_;
    std::unique_ptr<juce::PropertiesFile> settings_;
    std::unique_ptr<ResizeHandle> handle_;
    int percent_ = 0; // 0 until the first size is set: that one is not a choice of the user
};

} // namespace confine::ui
