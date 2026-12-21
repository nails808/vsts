#pragma once

#include "../../shared/DjddProcessor.h"

#include <array>
#include <atomic>
#include <cstdint>

// DJDD-909 -- drum synth + 16-step sequencer, reinterpreted from
// the Roland TR-909 Rhythm Composer (1983).
//
// 11 voices: BD, SD, LT, MT, HT, RS, CP, CH, OH, Crash, Ride.
// The seven analogue voices (BD/SD/toms/RS/CP) are modelled as
// pitched decaying resonators + filtered noise; the four voices
// the hardware played from 6-bit samples (CH/OH/Crash/Ride) are
// synthesised from an inharmonic square-oscillator cluster plus
// noise -- no Roland samples anywhere. See
// docs/fidelity-djdd-909.md.
//
// Instrument: no audio input, stereo out, MIDI in. Pattern data
// (step masks, flam masks, 2-bit-per-step velocities) lives
// outside the APVTS parameters in atomics, so the audio thread
// reads steps lock-free while the editor edits them; it is saved
// into the plugin state alongside the APVTS tree.

class Djdd909Processor final : public DjddProcessor
{
public:
    static constexpr int numSteps = 16;
    static constexpr int numPatterns = 8;
    static constexpr int numVoices = 11;
    static constexpr int accentRow = numVoices; // total-accent row
    static constexpr int numRows = numVoices + 1;

    enum Voice
    {
        bd = 0, sd, lt, mt, ht, rs, cp, ch, oh, crash, ride
    };

    static const char* voiceShortName (int voice);
    static const char* voiceLongName (int voice);
    static const char* voiceId (int voice);
    /** Flam can be written to BD/SD/toms, as on the hardware. */
    static bool voiceCanFlam (int voice)
    {
        return voice >= bd && voice <= ht;
    }
    /** Per-step velocity levels (2-bit index 0..3). */
    static float stepVelocityLevel (int index)
    {
        static constexpr float levels[4] = { 0.40f, 0.65f, 0.85f, 1.0f };
        return levels[index < 0 ? 0 : index > 3 ? 3 : index];
    }

    struct Biquad
    {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        float x1 = 0.0f, x2 = 0.0f, y1 = 0.0f, y2 = 0.0f;
        void resetState() { x1 = x2 = y1 = y2 = 0.0f; }
        float process (float x)
        {
            const float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            return y;
        }
    };

    Djdd909Processor();

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //======================================================================
    // Pattern access (message thread writes, audio thread reads).
    // Row is a Voice index, or accentRow for total accent.
    bool getStep (int pattern, int row, int step) const;
    void setStep (int pattern, int row, int step, bool on);
    bool getFlam (int pattern, int voice, int step) const;
    void setFlam (int pattern, int voice, int step, bool on);
    int getStepVelocity (int pattern, int row, int step) const; // 0..3
    void setStepVelocity (int pattern, int row, int step, int index);
    int currentPattern() const;
    void randomisePattern (int pattern);
    void clearPattern (int pattern);

    int currentStep() const { return currentStepAtomic.load (std::memory_order_relaxed); }
    bool sequencerPlaying() const { return seqPlayingAtomic.load (std::memory_order_relaxed); }
    void previewVoice (int voice) { previewAtomic.store (voice, std::memory_order_relaxed); }

protected:
    void prepareAudio (double sampleRate, int maxBlockSize) override;
    void processAudio (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;

private:
    static ParameterLayout createParameterLayout();
    void loadPresetPatterns();

    std::atomic<float>* pSeqOn = nullptr;
    std::atomic<float>* pPlay = nullptr;
    std::atomic<float>* pBpm = nullptr;
    std::atomic<float>* pShuffle = nullptr;
    std::atomic<float>* pFlamMs = nullptr;
    std::atomic<float>* pPattern = nullptr;
    std::atomic<float>* pAccentLevel = nullptr; // TOTAL ACCENT
    std::atomic<float>* pMaster = nullptr;

    struct VoiceParams
    {
        std::atomic<float>* level = nullptr;
        std::atomic<float>* mute = nullptr;
        std::atomic<float>* solo = nullptr;
        // BD tune/attack/decay, SD tune/tone/snappy, tom tune/decay,
        // CH/OH decay, crash/ride tune/decay (null where none).
        std::atomic<float>* knobA = nullptr;
        std::atomic<float>* knobB = nullptr;
        std::atomic<float>* knobC = nullptr;
    };
    std::array<VoiceParams, numVoices> voiceParams;

    // Pattern data, lock-free both ways.
    std::array<std::array<std::atomic<std::uint32_t>, numRows>, numPatterns> patterns;
    std::array<std::array<std::atomic<std::uint32_t>, numVoices>, numPatterns> flamPatterns;
    // 2 bits per step, default 3 (full) = 0xFFFFFFFF.
    std::array<std::array<std::atomic<std::uint32_t>, numRows>, numPatterns> velocities;

    std::atomic<int> currentStepAtomic { -1 };
    std::atomic<bool> seqPlayingAtomic { false };
    std::atomic<int> previewAtomic { -1 };

    struct VoiceState
    {
        bool active = false;
        bool choked = false; // hat cut off by the other hat (shared channel)
        bool bypassMuteSolo = false; // editor preview
        double phase[6] = {};
        float env = 0.0f;
        float env2 = 0.0f;
        float pitchEnv = 0.0f;
        float pitchEnv2 = 0.0f;
        float gain = 0.0f;
        float accentAmt = 0.0f;
        float knobA = 0.5f, knobB = 0.5f, knobC = 0.5f;
        std::int64_t age = 0;
        float lpState = 0.0f;
        float hpState = 0.0f;
        Biquad filterA, filterB;

        void reset()
        {
            active = choked = bypassMuteSolo = false;
            for (auto& p : phase) p = 0.0;
            env = env2 = pitchEnv = pitchEnv2 = gain = accentAmt = 0.0f;
            age = 0;
            lpState = hpState = 0.0f;
            filterA.resetState();
            filterB.resetState();
        }
    };
    std::array<VoiceState, numVoices> voices;

    std::uint32_t noiseState = 0x909909u;
    float nextNoise();
    void triggerVoice (int voice, float accent01, float velocity01,
                       bool bypassMuteSolo = false);
    float renderVoice (int voice);
    bool voiceAudible (int voice) const;

    //======================================================================
    // Sequencer scheduler (audio thread only). Steps are scheduled
    // one flam-interval early when the pattern contains flams, so a
    // flam's grace hit lands before the step and its main hit lands
    // exactly on the (shuffled) grid. Pending events are a fixed
    // ring -- no allocation or locks on the audio thread.
    enum class SeqMode { none, host, internal };
    SeqMode seqMode = SeqMode::none;
    bool hostResync = true;
    double lastHostPpq = 0.0;
    std::int64_t nextHostStep = 0;
    std::int64_t internalPos = 0;
    double nextInternalStepAt = 0.0;
    int internalStep = 0;

    std::int64_t sampleClock = 0;
    struct PendingEvent
    {
        std::int64_t due = 0;
        int voice = -1;      // -1 = step-marker event
        int stepMarker = -1;
        float accent = 0.0f;
        float velocity = 1.0f;
        bool active = false;
    };
    std::array<PendingEvent, 128> pending;
    void enqueue (std::int64_t due, int voice, float accent,
                  float velocity, int stepMarker = -1);
    void processPending();
    void clearPending();
    bool patternHasFlam (int pattern) const;

    /** Schedule a step whose main hits land mainDelaySamples from
        now (the flam lookahead; 0 when the pattern has no flams). */
    void scheduleStep (int stepIndex, std::int64_t mainDelaySamples,
                       std::int64_t flamSamples);

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smMaster;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Djdd909Processor)
};
