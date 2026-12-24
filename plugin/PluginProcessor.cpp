// SPDX-License-Identifier: AGPL-3.0-only
#include "PluginProcessor.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <locale>
#include <sstream>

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
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        const auto id = confine::params::kAll[i].id;
        values[i] = apvts.getRawParameterValue (juce::String (id.data(), id.size()));
    }
}

void ConfineProcessor::updateEngine() noexcept
{
    for (std::size_t i = 0; i < values.size(); ++i)
        engine.setParameter (i, static_cast<double> (values[i]->load (std::memory_order_relaxed)));
}

double ConfineProcessor::getTailLengthSeconds() const
{
    const auto value = [this] (const char* id) { return static_cast<double> (apvts.getRawParameterValue (id)->load()); };
    const auto tempo = bpm.load (std::memory_order_relaxed);
    const auto preDelay = confine::Engine::preDelayDuration (value ("pre_delay"), value ("pre_delay_sync"), tempo);
    const auto size = confine::Engine::sizeDuration (value ("size"), value ("size_sync"), tempo);
    const double tail = confine::Engine::tailSeconds (value ("decay"), preDelay.ms, value ("shape"),
                                                      value ("freeze") >= 0.5, size.ms);
    if (! is_clap || std::isfinite (tail))
        return tail;
    // The CLAP wrapper turns seconds into samples, where an infinite time rounds to 0. CLAP reads
    // "endless" from INT32_MAX samples.
    const double rate = getSampleRate() > 0.0 ? getSampleRate() : engine.sampleRate();
    return static_cast<double> (std::numeric_limits<int>::max()) / rate;
}

// The playhead is only valid inside processBlock. Without a tempo, 120 BPM applies (SPEC.md).
void ConfineProcessor::readTempo() noexcept
{
    double hostBpm = confine::tempo::kDefaultBpm;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
            if (const auto given = position->getBpm())
                hostBpm = confine::tempo::sanitiseBpm (*given);
    const double held = bpm.load (std::memory_order_relaxed);
    if (std::abs (hostBpm - held) < confine::tempo::kIgnoredBpmRatio * held)
        hostBpm = held;
    bpm.store (hostBpm, std::memory_order_relaxed);
    engine.setTempo (hostBpm);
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
    const auto textVersion = xml->getStringAttribute ("stateVersion").trim().toStdString();
    const auto* end = textVersion.data() + textVersion.size();
    int version = 0;
    const auto parsed = std::from_chars (textVersion.data(), end, version);
    if (parsed.ec != std::errc {} || parsed.ptr != end || version < 1 || version > kStateVersion)
        return;

    for (auto* e : xml->getChildWithTagNameIterator (kParamTag))
    {
        auto* p = apvts.getParameter (e->getStringAttribute ("id"));
        const auto text = e->getStringAttribute ("value");
        if (p == nullptr || text.isEmpty())
            continue;
        std::istringstream input (text.trim().toStdString());
        input.imbue (std::locale::classic());
        double value = 0.0;
        if (! (input >> value) || ! input.eof() || ! std::isfinite (value))
            continue;
        const auto clamped = static_cast<float> (std::clamp<double> (value, p->convertFrom0to1 (0.0f), p->convertFrom0to1 (1.0f)));
        p->setValueNotifyingHost (p->convertTo0to1 (clamped));
    }
}

void ConfineProcessor::prepareToPlay (double sampleRate, int maxBlockSize)
{
    updateEngine();
    engine.prepare (sampleRate, maxBlockSize);
}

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

    // The buffer is processed in place. A mono input arrives on channel 0 and the host may leave anything
    // in channel 1: the engine then feeds both sides from channel 0.
    constexpr int kChannels = 2;
    if (buffer.getNumChannels() < kChannels)
        return;
    const int numIn = std::clamp (getTotalNumInputChannels(), 1, kChannels);
    const float* in[kChannels] = { buffer.getReadPointer (0), buffer.getReadPointer (1) };
    float* out[kChannels] = { buffer.getWritePointer (0), buffer.getWritePointer (1) };
    updateEngine();
    readTempo();
    engine.process (in, numIn, out, kChannels, buffer.getNumSamples());
}

juce::AudioProcessorEditor* ConfineProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor (*this);
}

