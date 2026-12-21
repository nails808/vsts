#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "License.h"

#include <array>
#include <atomic>
#include <cstdint>

//==============================================================================
/**
    Base class for every DJDD effect.

    Subclasses supply their parameter layout, Gumroad product ID, product
    name and demo serial, then implement processAudio() (and optionally
    prepareAudio() and createEditor()).

    Licensing gate: paid licence only. Unlicensed = silence (no
    processing) and the splash stays up; Bobby's demo serials count
    as valid licences. See README.md.
*/
class DjddProcessor : public juce::AudioProcessor
{
public:
    using ParameterLayout = juce::AudioProcessorValueTreeState::ParameterLayout;

    DjddProcessor (BusesProperties buses, ParameterLayout layout,
                   const char* gumroadProductId, const char* productName,
                   const char* demoSerial);

    ~DjddProcessor() override;

    static BusesProperties stereoBuses()
    {
        return BusesProperties()
            .withInput ("Input", juce::AudioChannelSet::stereo(), true)
            .withOutput ("Output", juce::AudioChannelSet::stereo(), true);
    }

    //==========================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

    double getTailLengthSeconds() const override { return 4.0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return productName; }
    // createEditor() is left to each subclass.

    //==========================================================================
    juce::String productName;
    juce::AudioProcessorValueTreeState apvts;
    LicenseManager license;

    double currentSampleRate = 44100.0;

    /** Host tempo in BPM, or 120 if the host does not report one.
        Audio thread: reads the play head directly. */
    double hostBpm();

    /** True if the host transport is currently playing. */
    bool hostIsPlaying();

    /** Host PPQ position in quarter notes, or -1 if unavailable. */
    double hostPpq();

    /** Last BPM seen on the audio thread (120 until then).
        Safe to call from the editor/message thread, where some hosts
        do not provide a valid play head -- polling getPlayHead() from
        the UI returned the 120 fallback in those hosts, so the LCD
        showed 120 regardless of DAW tempo. */
    double displayBpm() const { return cachedHostBpm.load(); }

    std::atomic<double> cachedHostBpm { 120.0 };
    std::atomic<double> cachedHostPpq { -1.0 };
    std::atomic<bool> cachedHostPlaying { false };

protected:
    virtual void prepareAudio (double sampleRate, int samplesPerBlock)
    {
        juce::ignoreUnused (sampleRate, samplesPerBlock);
    }

    virtual void processAudio (juce::AudioBuffer<float>& buffer,
                               juce::MidiBuffer& midiMessages) = 0;

private:


    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddProcessor)
};
