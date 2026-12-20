#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "AuditionPlayer.h"
#include "NoiseLibrary.h"
#include "NoiseLicence.h"

#include <atomic>
#include <memory>

//==============================================================================
/**
    noise — sample browser plugin for the noise desktop app.

    Effect slot, stereo pass-through; audition is mixed into the output.
    Browses the desktop library read-only, drags original files into the
    DAW. DAW state holds only search/filters/selection/window size and
    loop/sync/volume — no audio is embedded in the project.
*/
class NoiseProcessor final : public juce::AudioProcessor
{
public:
    NoiseProcessor();
    ~NoiseProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "noise"; }

    double getTailLengthSeconds() const override { return 0.0; }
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

    //==========================================================================
    noise::Library library;
    std::shared_ptr<noise::Licence> licence;
    noise::AuditionPlayer audition;

    /** Host tempo from the playhead (0 = host does not report one). */
    std::atomic<double> hostBpm { 0.0 };

    /** Persisted UI state (editor keeps this current). */
    struct UiState
    {
        noise::Filters filters;
        juce::String selectedSampleId;
        int width = 960, height = 600;
        bool loop = false, sync = false;
        float volume = 0.8f;
    } ui;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NoiseProcessor)
};
