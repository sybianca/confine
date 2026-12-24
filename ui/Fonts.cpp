// SPDX-License-Identifier: AGPL-3.0-only
#include "Fonts.h"

#include "ConfineFontData.h"

namespace confine::ui
{
namespace
{
juce::Typeface::Ptr load (const char* data, int size)
{
    return juce::Typeface::createSystemTypefaceFor (data, static_cast<size_t> (size));
}

juce::Font withSize (const juce::Typeface::Ptr& face, float px)
{
    return juce::Font (juce::FontOptions (face).withPointHeight (px));
}
} // namespace

Fonts::Fonts()
    : regular_ (load (fontdata::IBMPlexSansRegular_ttf, fontdata::IBMPlexSansRegular_ttfSize)),
      semiBold_ (load (fontdata::IBMPlexSansSemiBold_ttf, fontdata::IBMPlexSansSemiBold_ttfSize))
{
}

juce::Font Fonts::regular (float px) const { return withSize (regular_, px); }
juce::Font Fonts::semiBold (float px) const { return withSize (semiBold_, px); }

} // namespace confine::ui
