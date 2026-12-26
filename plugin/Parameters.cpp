// SPDX-License-Identifier: AGPL-3.0-only
#include "Parameters.h"

#include "ParamTable.h"

namespace confine
{
namespace
{
using namespace params;

juce::String toJuce (std::string_view s) { return { s.data(), s.size() }; }

juce::String utf8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str(), static_cast<int> (s.size())); }

// The pinned clap-juce-extensions passes the host's UTF-8 text to juce::String (const char*), which reads
// each byte as a Latin-1 character: the infinity sign arrives as three odd characters. Undo that when the
// bytes form valid UTF-8, so that every text we display can be parsed back (clap-validator param-conversions).
std::string utf8Input (const juce::String& t)
{
    std::string bytes;
    bool anyHigh = false;
    for (auto c : t)
    {
        if (static_cast<juce::juce_wchar> (c) > 0xFF)
            return t.toStdString();
        anyHigh = anyHigh || c >= 0x80;
        bytes.push_back (static_cast<char> (c));
    }
    if (anyHigh && juce::CharPointer_UTF8::isValidString (bytes.c_str(), static_cast<int> (bytes.size())))
        return bytes;
    return t.toStdString();
}

std::unique_ptr<juce::RangedAudioParameter> makeFloat (const Info& info)
{
    const auto min = static_cast<float> (info.min);
    const auto max = static_cast<float> (info.max);
    const Info* p = &info; // entries of the constexpr table live for the whole program
    const auto infinityStart = info.format == Format::Decay
                                   ? static_cast<float> (toNormalized (info, kDecayInfiniteFromS))
                                   : 0.0f;
    juce::NormalisableRange<float> range (
        min, max,
        [p, infinityStart] (float, float, float n)
        {
            // The nearest normalised float decodes just below the infinite-decay boundary.
            if (p->format == Format::Decay && n == infinityStart)
                return static_cast<float> (kDecayInfiniteFromS);
            return static_cast<float> (fromNormalized (*p, static_cast<double> (n)));
        },
        [p, min, max] (float, float, float v)
        {
            // The range ends are stored as floats; snap them so that min and max map exactly to 0 and 1.
            if (v <= min) return 0.0f;
            if (v >= max) return 1.0f;
            return static_cast<float> (toNormalized (*p, static_cast<double> (v)));
        });

    auto attributes = juce::AudioParameterFloatAttributes()
                          .withStringFromValueFunction ([p] (float v, int) { return utf8 (toText (*p, static_cast<double> (v))); })
                          .withValueFromStringFunction ([p] (const juce::String& t)
                                                      {
                                                          const auto parsed = fromText (*p, utf8Input (t));
                                                          return static_cast<float> (parsed.value_or (p->def));
                                                      });
    return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { toJuce (info.id), info.since }, toJuce (info.name), range,
                                                        static_cast<float> (info.def), attributes);
}

std::unique_ptr<juce::RangedAudioParameter> makeChoice (const Info& info)
{
    juce::StringArray names;
    if (info.format == Format::DuckSource)
        for (const auto& n : kDuckSourceNames)
            names.add (toJuce (n));
    else
        for (const auto& n : kSyncNames)
            names.add (toJuce (n));
    return std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { toJuce (info.id), info.since }, toJuce (info.name), names,
                                                         static_cast<int> (info.def));
}

std::unique_ptr<juce::RangedAudioParameter> makeToggle (const Info& info)
{
    auto attributes = juce::AudioParameterBoolAttributes()
                          .withStringFromValueFunction ([] (bool v, int) { return juce::String (v ? "Yes" : "No"); })
                          .withValueFromStringFunction ([p = &info] (const juce::String& t)
                                                        { return fromText (*p, t.toStdString()).value_or (p->def) >= 0.5; });
    return std::make_unique<juce::AudioParameterBool> (juce::ParameterID { toJuce (info.id), info.since }, toJuce (info.name), info.def >= 0.5,
                                                       attributes);
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& info : params::kAll)
    {
        switch (info.kind)
        {
            case Kind::Float:  layout.add (makeFloat (info)); break;
            case Kind::Choice: layout.add (makeChoice (info)); break;
            case Kind::Toggle: layout.add (makeToggle (info)); break;
        }
    }
    return layout;
}

} // namespace confine
