#pragma once

#include "../../shared/DjddProcessor.h"
#include <juce_audio_formats/juce_audio_formats.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

// DJDD-SEQ -- 16-step sample sequencer. Ten user-loaded sample tracks
// (no factory kits/samples), eight pattern slots A-H that chain in
// click order or loop one, a 66-pattern factory library (House /
// Garage / Techno), host-synced tempo with an internal transport for
// Standalone, swing, humanize, per-step accent + probability, and a
// per-track chain: Playback (Rev, Choke) -> Sample (Tone, Decay, Sat)
// -> Destroy (Drive, Crush, Filter) -> FX sends (Echo, Delay,
// Reverb) -> Compressor -> Level (Vol, Pan). Paid licence only via
// the shared DjddProcessor gate (unlicensed = silence + Acid Flyer
// splash); US$20, Gumroad ID placeholder until the listing exists.

class DjddSeqProcessor final : public DjddProcessor
{
public:
    static constexpr int numTracks = 10;
    static constexpr int numSteps = 16;
    static constexpr int numPatterns = 8; // A-H

    static const char* trackName (int track);
    static const char* trackId (int track);
    /** General MIDI note used for MIDI trigger / export per track. */
    static int trackMidiNote (int track);

    DjddSeqProcessor();

    juce::AudioProcessorEditor* createEditor() override;
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //======================================================================
    // Pattern data. Step value 0 off / 1 on / 2 accent, probability
    // 0-100. Packed into atomics so the audio thread reads lock-free.
    int getStepValue (int pattern, int track, int step) const;
    int getStepProbability (int pattern, int track, int step) const;
    void setStep (int pattern, int track, int step, int value, int probability = 100);
    void clearPattern (int pattern);
    void randomizePattern (int pattern, float density01, float humanize01);
    /** Loads a factory pattern (index into djdd_seq_factory) into a
        slot; also sets tempo/swing parameters. Returns its name. */
    juce::String loadFactoryPattern (int factoryIndex, int slot);
    juce::String currentPatternName() const { return patternName; }
    void setPatternName (const juce::String& n) { patternName = n; }

    // Chain: pattern slots in playback order. Empty = loop edit slot.
    std::vector<int> getChain() const;
    void setChain (const std::vector<int>& chain);
    int getEditPattern() const { return editPattern.load(); }
    void setEditPattern (int p) { editPattern.store (juce::jlimit (0, numPatterns - 1, p)); }
    int playingPattern() const { return playingPatternAtomic.load(); }
    int currentStep() const { return currentStepAtomic.load(); }
    bool sequencerPlaying() const { return seqPlayingAtomic.load(); }
    double displayBpm() const { return displayBpmAtomic.load(); }
    bool hostTransportPlaying() const { return hostPlayingAtomic.load(); }

    //======================================================================
    // Samples (message thread loads, audio thread plays).
    bool loadSampleFile (int track, const juce::File& file);
    void clearSample (int track);
    juce::String sampleDisplayName (int track) const;
    juce::String samplePath (int track) const;
    bool hasSample (int track) const;
    /** Min/max peaks of the loaded sample in numBins columns, for the
        editor's Tab 2 waveforms. Returns false when no sample is
        loaded (mins/maxs then hold numBins zeroes). */
    bool getWaveformPeaks (int track, int numBins,
                           std::vector<float>& mins,
                           std::vector<float>& maxs,
                           double& lengthSeconds) const;
    void previewTrack (int track) { previewAtomic.store (track); }

    //======================================================================
    // Pattern serialisation for user-pattern files and MIDI.
    std::unique_ptr<juce::XmlElement> patternToXml (int pattern,
                                                    const juce::String& name) const;
    bool patternFromXml (int pattern, const juce::XmlElement& xml);
    /** Writes a pattern (track < 0) or one track's sequence as SMF. */
    bool exportMidi (const juce::File& file, int pattern, int track) const;
    /** Quantises a MIDI file into a pattern slot by GM note. */
    bool importMidi (const juce::File& file, int pattern);
    static juce::File userPatternsFolder();

    void setParameterValue (const juce::String& id, float value);

protected:
    void prepareAudio (double sampleRate, int maxBlockSize) override;
    void processAudio (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;

private:
    static ParameterLayout createParameterLayout();

    struct TrackParams
    {
        std::atomic<float>* mute = nullptr;
        std::atomic<float>* solo = nullptr;
        std::atomic<float>* rev = nullptr;
        std::atomic<float>* choke = nullptr;   // choice 0=off, 1-4 group
        std::atomic<float>* tone = nullptr;
        std::atomic<float>* decay = nullptr;
        std::atomic<float>* sat = nullptr;
        std::atomic<float>* drive = nullptr;
        std::atomic<float>* crush = nullptr;
        std::atomic<float>* filter = nullptr;
        std::atomic<float>* echo = nullptr;
        std::atomic<float>* delay = nullptr;
        std::atomic<float>* reverb = nullptr;
        std::atomic<float>* thresh = nullptr;
        std::atomic<float>* ratio = nullptr;
        std::atomic<float>* attack = nullptr;
        std::atomic<float>* release = nullptr;
        std::atomic<float>* vol = nullptr;
        std::atomic<float>* pan = nullptr;
    };
    std::array<TrackParams, numTracks> trackParams;

    std::atomic<float>* pPlay = nullptr;
    std::atomic<float>* pBpm = nullptr;
    std::atomic<float>* pSwing = nullptr;
    std::atomic<float>* pMaster = nullptr;
    std::atomic<float>* pLength = nullptr;     // choice index
    std::atomic<float>* pResolution = nullptr; // choice index
    std::atomic<float>* pDensity = nullptr;
    std::atomic<float>* pHumanize = nullptr;

    std::array<std::array<std::array<std::atomic<std::uint32_t>, numSteps>, numTracks>, numPatterns> steps;
    std::array<std::atomic<int>, numPatterns> chainOrder;
    std::atomic<int> chainCount { 0 };
    std::atomic<int> editPattern { 1 }; // B, as in the approved mockup
    std::atomic<int> playingPatternAtomic { 1 };
    std::atomic<int> currentStepAtomic { 4 }; // parked on step 5
    std::atomic<bool> seqPlayingAtomic { false };
    std::atomic<bool> hostPlayingAtomic { false };
    std::atomic<double> displayBpmAtomic { 128.0 };
    std::atomic<int> previewAtomic { -1 };
    juce::String patternName { "TECHNO - WAREHOUSE 03" };

    //======================================================================
    struct SampleData
    {
        juce::AudioBuffer<float> buffer;
        double sampleRate = 44100.0;
        juce::String name;
        juce::String path;
    };
    mutable juce::SpinLock sampleLock;
    std::array<std::shared_ptr<const SampleData>, numTracks> samples;
    juce::AudioFormatManager formatManager;

    struct Voice
    {
        std::shared_ptr<const SampleData> sample;
        bool active = false;
        double position = 0.0;
        double increment = 1.0;
        float velocity = 1.0f;
        float env = 1.0f;
        float envCoeff = 1.0f;
        float toneStateL = 0.0f, toneStateR = 0.0f;
        float filterStateL = 0.0f, filterStateR = 0.0f;
        float crushHoldL = 0.0f, crushHoldR = 0.0f;
        int crushCounter = 0;
        float compEnv = 0.0f;
        float compGain = 1.0f;
        bool choking = false;      // choke-group fade in progress
        float chokeGain = 1.0f;
        bool bypassMuteSolo = false; // editor preview
    };
    std::array<Voice, numTracks> voices;

    // Tempo-synced send FX (audio thread only).
    struct DelayLine
    {
        std::vector<float> bufL, bufR;
        int writePos = 0;
        void prepare (int maxSamples)
        {
            bufL.assign ((size_t) juce::jmax (1, maxSamples), 0.0f);
            bufR.assign ((size_t) juce::jmax (1, maxSamples), 0.0f);
            writePos = 0;
        }
        void clear()
        {
            std::fill (bufL.begin(), bufL.end(), 0.0f);
            std::fill (bufR.begin(), bufR.end(), 0.0f);
        }
    };
    DelayLine echoLine, delayLine;
    // Schroeder reverb: 4 combs + 2 allpasses per channel.
    struct Comb { std::vector<float> buf; int pos = 0; float lp = 0.0f; };
    struct Allpass { std::vector<float> buf; int pos = 0; };
    std::array<std::array<Comb, 4>, 2> reverbCombs;
    std::array<std::array<Allpass, 2>, 2> reverbAllpasses;

    // Scheduler (audio thread only).
    bool wasPlaying = false;
    bool hostResync = true;
    double lastHostPpq = 0.0;
    std::int64_t nextHostStep = 0;
    double internalNextStepAt = 0.0; // samples since internal start
    std::int64_t internalAbsStep = 0;
    std::int64_t internalPos = 0;
    std::uint32_t rngState = 0x5e91234u;
    float nextRandom01();

    int patternLength() const;
    int stepsPerQuarter() const;
    bool trackAudible (int track) const;
    void triggerTrack (int track, float velocity, bool bypassMuteSolo);
    void triggerStep (std::int64_t absStep);
    float param (const std::atomic<float>* p, float fallback = 0.0f) const
    {
        return p != nullptr ? p->load (std::memory_order_relaxed) : fallback;
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddSeqProcessor)
};
