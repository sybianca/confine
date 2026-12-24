// SPDX-License-Identifier: AGPL-3.0-only
// The embedded IBM Plex Sans (ui/fonts, OFL-1.1). Get it through juce::SharedResourcePointer<Fonts>:
// the typefaces are loaded once and released with the last editor, never kept in a plain static.
// MainView holds one for its whole life. Message thread only.
#pragma once

#include <juce_graphics/juce_graphics.h>

namespace confine::ui
{

class Fonts
{
public:
    Fonts();

    // `px` is the em size at 100 %, like CSS font-size (theme::kFont*). Digits have equal widths.
    juce::Font regular (float px) const;
    juce::Font semiBold (float px) const;

private:
    juce::Typeface::Ptr regular_, semiBold_;
};

} // namespace confine::ui
