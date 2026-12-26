// SPDX-License-Identifier: AGPL-3.0-only
#include "PluginProcessor.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <locale>
#include <sstream>

#include "Editor.h"
#include "ParamTable.h"
#include "Parameters.h"

namespace
{
constexpr auto kStateTag = "Confine";
constexpr auto kParamTag = "PARAM";
constexpr auto kWindowTag = "UI";
constexpr auto kScaleAttribute = "scale"; // percent
constexpr int kValueDigits = 9; // enough for a float to survive a text round trip
} // namespace

ConfineProcessor::ConfineProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)), // ADR 0019
      apvts (*this, nullptr, "Confine", confine::createParameterLayout())
{
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        const auto id = confine::params::kAll[i].id;
        values[i] = apvts.getRawParameterValue (juce::String (id.data(), id.size()));
    }

    const auto stateChanged = [this] { updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true)); };
    presets.onChanged = stateChanged;
    compare.onSwitched = [this] (int slot) { presets.showSlot (slot); };
    compare.onChanged = stateChanged;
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
                                                      value ("freeze") >= 0.5, size.ms,
                                                      value ("heat"), value ("spread"));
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
                if (std::isfinite (*given) && *given > 0.0)
                {
                    // Filter jitter only in valid host readings. Losing tempo always resets to 120.
                    hostBpm = confine::tempo::sanitiseBpm (*given);
                    const double held = bpm.load (std::memory_order_relaxed);
                    if (std::abs (hostBpm - held) < confine::tempo::kIgnoredBpmRatio * held)
                        hostBpm = held;
                }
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
    // Asked for in the middle of an A/B switch or an undo, the state is the one being written.
    const auto pending = compare.pending();
    for (const auto& info : confine::params::kAll)
        if (auto* p = apvts.getParameter (juce::String (info.id.data(), info.id.size())))
        {
            auto* e = root.createNewChildElement (kParamTag);
            e->setAttribute ("id", p->getParameterID());
            double value = static_cast<double> (p->convertFrom0to1 (p->getValue()));
            if (pending && info.id != "bypass" && info.id != "freeze") // an A/B switch leaves those two
                value = (*pending)[static_cast<std::size_t> (&info - confine::params::kAll.data())];
            e->setAttribute ("value", juce::String::toDecimalStringWithSignificantFigures (value, kValueDigits));
        }
    root.addChildElement (compare.save().release());
    root.addChildElement (presets.save().release());
    if (const int scale = windowScalePercent.load(); scale > 0)
        root.createNewChildElement (kWindowTag)->setAttribute (kScaleAttribute, scale);
    copyXmlToBinary (root, destData);
}

void ConfineProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    // What the session does not hold is forgotten, also when the state is rejected. Compare goes first:
    // it stops a switch that would go on writing over this state.
    compare.restore (nullptr);
    resetToDefaults();
    presets.restore (nullptr);
    windowScalePercent.store (0);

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

    compare.restore (xml->getChildByName (confine::CompareSlots::kStateTag));
    presets.restore (xml->getChildByName (confine::PresetSession::kStateTag),
                     compare.active() == confine::CompareSlots::Slot::b ? 1 : 0);
    if (const auto* window = xml->getChildByName (kWindowTag))
        windowScalePercent.store (std::max (0, window->getIntAttribute (kScaleAttribute)));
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
    const auto monoOrStereo = [] (const juce::AudioChannelSet& set)
    { return set == juce::AudioChannelSet::mono() || set == juce::AudioChannelSet::stereo(); };
    const auto side = layouts.getChannelSet (true, 1);
    return out == juce::AudioChannelSet::stereo() && monoOrStereo (in) && (side.isDisabled() || monoOrStereo (side));
}

void ConfineProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    // The buffer is processed in place. A mono input arrives on channel 0 and the host may leave anything
    // in channel 1: the engine then feeds both sides from channel 0.
    constexpr int kChannels = 2;
    if (buffer.getNumChannels() < kChannels)
        return;
    // The main bus only: the channels of the side-chain come after it, and with a mono input the first one
    // shares its place with the right output. The engine reads each sample before writing over it.
    const int numIn = std::clamp (getMainBusNumInputChannels(), 1, kChannels);
    const float* side[kChannels] = {};
    int numSide = 0;
    if (getBusCount (true) > 1)
        for (int c = 0; c < std::min (getChannelCountOfBus (true, 1), kChannels); ++c)
            if (const int index = getChannelIndexInProcessBlockBuffer (true, 1, c); index < buffer.getNumChannels())
                side[numSide++] = buffer.getReadPointer (index);
    const float* in[kChannels] = { buffer.getReadPointer (0), buffer.getReadPointer (1) };
    float* out[kChannels] = { buffer.getWritePointer (0), buffer.getWritePointer (1) };
    updateEngine();
    readTempo();
    engine.process (in, numIn, out, kChannels, buffer.getNumSamples(), side, numSide);
    // The window takes it back to 0. A reading lost between the two is replaced by the next block.
    if (const float deepest = engine.takeDuckReductionDb(); deepest > duckReductionDb.load (std::memory_order_relaxed))
        duckReductionDb.store (deepest, std::memory_order_relaxed);
}

juce::AudioProcessorEditor* ConfineProcessor::createEditor()
{
    return new confine::ui::Editor (*this, editorContext());
}

