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

void ConfineProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    // J0: strict passthrough. Stereo is processed in place. A mono input arrives on channel 0 and the
    // host may leave anything in channel 1, so the input is copied there. Mix and Output are declared
    // but not applied until the engine exists (J1).
    if (getTotalNumInputChannels() == 1 && buffer.getNumChannels() >= 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());
}

juce::AudioProcessorEditor* ConfineProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor (*this);
}

