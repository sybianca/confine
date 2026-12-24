// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <clap-juce-extensions/clap-juce-extensions.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>

#include "Engine.h"

class ConfineProcessor final : public juce::AudioProcessor,
                               public clap_juce_extensions::clap_properties
{
public:
    ConfineProcessor();

    void prepareToPlay (double sampleRate, int maxBlockSize) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Confine"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;
    juce::AudioProcessorValueTreeState& getAPVTS() { return apvts; }

    static constexpr int kStateVersion = 1;

private:
    void resetToDefaults();
    void updateEngine() noexcept;
    void readTempo() noexcept;

    juce::AudioProcessorValueTreeState apvts;
    confine::Engine engine;
    std::atomic<double> bpm { confine::tempo::kDefaultBpm }; // of the last block, for the tail length
    static_assert (std::atomic<double>::is_always_lock_free);
    static_assert (std::atomic<float>::is_always_lock_free); // the parameter values processBlock reads
    std::array<std::atomic<float>*, confine::params::kAll.size()> values {}; // same order as kAll

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ConfineProcessor)
};
