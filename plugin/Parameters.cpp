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

std::unique_ptr<juce::RangedAudioParameter> makeFloat (const Info& info)
{
    const auto min = static_cast<float> (info.min);
    const auto max = static_cast<float> (info.max);
    const Info* p = &info; // entries of the constexpr table live for the whole program
    juce::NormalisableRange<float> range (
        min, max,
        [p] (float, float, float n) { return static_cast<float> (fromNormalized (*p, static_cast<double> (n))); },
        [p] (float, float, float v) { return static_cast<float> (toNormalized (*p, static_cast<double> (v))); });

    auto attributes = juce::AudioParameterFloatAttributes()
                          .withStringFromValueFunction ([p] (float v, int) { return utf8 (toText (*p, static_cast<double> (v))); })
                          .withValueFromStringFunction ([p] (const juce::String& t)
                                                      {
                                                          const auto parsed = fromText (*p, t.toStdString());
                                                          return static_cast<float> (parsed.value_or (p->def));
                                                      });
    return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { toJuce (info.id), kVersionHint }, toJuce (info.name), range,
                                                        static_cast<float> (info.def), attributes);
}

std::unique_ptr<juce::RangedAudioParameter> makeChoice (const Info& info)
{
    juce::StringArray names;
    for (const auto& n : kSyncNames)
        names.add (toJuce (n));
    return std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { toJuce (info.id), kVersionHint }, toJuce (info.name), names,
                                                         static_cast<int> (info.def));
}

std::unique_ptr<juce::RangedAudioParameter> makeToggle (const Info& info)
{
    auto attributes = juce::AudioParameterBoolAttributes()
                          .withStringFromValueFunction ([] (bool v, int) { return juce::String (v ? "Yes" : "No"); })
                          .withValueFromStringFunction ([p = &info] (const juce::String& t)
                                                        { return fromText (*p, t.toStdString()).value_or (p->def) >= 0.5; });
    return std::make_unique<juce::AudioParameterBool> (juce::ParameterID { toJuce (info.id), kVersionHint }, toJuce (info.name), info.def >= 0.5,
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
