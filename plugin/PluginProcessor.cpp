// SPDX-License-Identifier: AGPL-3.0-only
#include "PluginProcessor.h"

#include <algorithm>
#include <cmath>

#include "ParamTable.h"
#include "Parameters.h"

namespace
{
constexpr auto kStateTag = "Confine";
constexpr auto kParamTag = "PARAM";
constexpr int kValueDigits = 9; // enough for a float to survive a text round trip
} // namespace

ConfineProcessor::ConfineProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Confine", confine::createParameterLayout())
{
}

juce::AudioProcessorParameter* ConfineProcessor::getBypassParameter() const
{
    return apvts.getParameter ("bypass");
}

void ConfineProcessor::resetToDefaults()
{
    for (const auto& info : confine::params::kAll)
        if (auto* p = apvts.getParameter (juce::String (info.id.data(), info.id.size())))
            p->setValueNotifyingHost (p->getDefaultValue());
}

void ConfineProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement root (kStateTag);
    root.setAttribute ("stateVersion", kStateVersion);
    for (const auto& info : confine::params::kAll)
        if (auto* p = apvts.getParameter (juce::String (info.id.data(), info.id.size())))
        {
            auto* e = root.createNewChildElement (kParamTag);
            e->setAttribute ("id", p->getParameterID());
            e->setAttribute ("value", juce::String::toDecimalStringWithSignificantFigures (static_cast<double> (p->convertFrom0to1 (p->getValue())), kValueDigits));
        }
    copyXmlToBinary (root, destData);
}

void ConfineProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    resetToDefaults();

    if (data == nullptr || sizeInBytes <= 0)
        return;
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (kStateTag))
        return;
    const int version = xml->getIntAttribute ("stateVersion", 0);
    if (version < 1 || version > kStateVersion)
        return;

    for (auto* e : xml->getChildWithTagNameIterator (kParamTag))
    {
        auto* p = apvts.getParameter (e->getStringAttribute ("id"));
        const auto text = e->getStringAttribute ("value");
        if (p == nullptr || text.isEmpty())
            continue;
        const double value = text.getDoubleValue();
        if (std::isnan (value))
            continue;
        const auto clamped = std::clamp (static_cast<float> (value), p->convertFrom0to1 (0.0f), p->convertFrom0to1 (1.0f));
        p->setValueNotifyingHost (p->convertTo0to1 (clamped));
    }
}

void ConfineProcessor::prepareToPlay (double, int) {}

bool ConfineProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo()
        && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void ConfineProcessor::processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) {}

juce::AudioProcessorEditor* ConfineProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor (*this);
}

