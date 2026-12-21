#pragma once

#include "../../shared/DjddProcessor.h"

#include <array>
#include <atomic>
#include <cstdint>

// DJDD-808 -- analog-modelled drum synth + 16-step sequencer,
// reinterpreted from the Roland TR-808 Rhythm Composer (1980).
//
// The hardware makes 16 sounds on 11 tracks (five selector switches
// pick between paired sounds). DJDD-808 gives claves and maracas
// their own rows (13 voice rows + an accent row) and keeps the
// tom/conga selector switches, so all 16 sounds are reachable.
// Every voice is synthesised -- no samples: bridged-T-style pitched
// decays, filtered noise, and the six-square-oscillator metallic
// cluster shared by cowbell/cymbal/hats. See
// docs/fidelity-djdd-808.md for what is modelled, approximated and
// deliberately added (host sync, swing, mute/solo, MIDI triggers).
//
// Instrument: no audio input, stereo out, MIDI in. Pattern data
// lives outside the APVTS parameters as one 16-bit mask per row per
// pattern in atomics, so the audio thread reads steps lock-free
// while the editor edits them; it is saved into the plugin state
// alongside the APVTS tree.

class Djdd808Processor final : public DjddProcessor
{
public:
    static constexpr int numSteps = 16;
    static constexpr int numPatterns = 8;
    static constexpr int numVoices = 13;
    static constexpr int accentRow = numVoices; // row index of accent
    static constexpr int numRows = numVoices + 1;

    enum Voice
    {
        bd = 0, sd, lt, mt, ht, rs, cl, cp, ma, cb, cy, oh, ch
    };

    /** Short panel label ("BD", "SD", ...). Toms report their tom
        name; the editor swaps in LC/MC/HC when conga mode is on. */
    static const char* voiceShortName (int voice);
    static const char* voiceLongName (int voice);
    /** APVTS id prefix for a voice ("bd", "sd", ...). */
    static const char* voiceId (int voice);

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

    Djdd808Processor();

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    // Instrument, not an effect.
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    // State: APVTS parameters + sequencer patterns.
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //======================================================================
    // Pattern access (message thread writes, audio thread reads).
    // Row is a Voice index, or accentRow for the accent track.
    bool getStep (int pattern, int row, int step) const;
    void setStep (int pattern, int row, int step, bool on);
    int currentPattern() const;
    void randomisePattern (int pattern);
    void clearPattern (int pattern);

    /** Step currently sounding from the sequencer, or -1. */
    int currentStep() const { return currentStepAtomic.load (std::memory_order_relaxed); }
    bool sequencerPlaying() const { return seqPlayingAtomic.load (std::memory_order_relaxed); }

    /** Editor audition: trigger a voice now (bypasses mute/solo). */
    void previewVoice (int voice) { previewAtomic.store (voice, std::memory_order_relaxed); }

    /** True if a tom row is switched to its conga sound. */
    bool tomIsConga (int voice) const;

protected:
    void prepareAudio (double sampleRate, int maxBlockSize) override;
    void processAudio (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;

private:
    static ParameterLayout createParameterLayout();
    void loadPresetPatterns();

    // Parameters (raw pointers into the APVTS).
    std::atomic<float>* pSeqOn = nullptr;
    std::atomic<float>* pPlay = nullptr; // internal transport
    std::atomic<float>* pBpm = nullptr;
    std::atomic<float>* pSwing = nullptr;
    std::atomic<float>* pPattern = nullptr;
    std::atomic<float>* pAccentLevel = nullptr;
    std::atomic<float>* pMaster = nullptr;

    struct VoiceParams
    {
        std::atomic<float>* level = nullptr;
        std::atomic<float>* mute = nullptr;
        std::atomic<float>* solo = nullptr;
        // Voice-specific knobs (null where the hardware has none):
        // BD tone/decay, SD tone/snappy, tom tuning + tom/conga
        // switch, CY tone/decay, OH decay.
        std::atomic<float>* knobA = nullptr;
        std::atomic<float>* knobB = nullptr;
        std::atomic<float>* mode = nullptr; // toms only: 0 tom, 1 conga
    };
    std::array<VoiceParams, numVoices> voiceParams;

    // Pattern data: one 16-bit step mask per row, lock-free both ways.
    std::array<std::array<std::atomic<std::uint32_t>, numRows>, numPatterns> patterns;

    std::atomic<int> currentStepAtomic { -1 };
    std::atomic<bool> seqPlayingAtomic { false };
    std::atomic<int> previewAtomic { -1 };

    //======================================================================
    // Voice DSP state (audio thread only). One generic state block;
    // each voice's render function uses the fields it needs.
    struct VoiceState
    {
        bool active = false;
        bool choked = false;      // cut off by its shared-circuit pair
        float chokeGain = 1.0f;   // ~4 ms choke fade
        bool bypassMuteSolo = false; // editor preview
        bool conga = false;       // tom row playing its conga sound
        double phase[6] = {};     // oscillator phases (metallic cluster)
        float env = 0.0f;         // main amplitude envelope
        float env2 = 0.0f;        // secondary envelope (noise / high band)
        float pitchEnv = 0.0f;    // fast pitch-drop envelope
        float pitchEnv2 = 0.0f;   // slow pitch "sigh" envelope
        float gain = 0.0f;        // level x velocity/accent, set at trigger
        float knobA = 0.5f;       // voice knob snapshot at trigger (0..1)
        float knobB = 0.5f;
        std::int64_t age = 0;     // samples since trigger (clap bursts)
        float lpState = 0.0f;     // one-pole low-pass state
        float hpState = 0.0f;     // one-pole high-pass state
        Biquad filterA, filterB;  // band/high-pass voicing

        void reset()
        {
            active = choked = conga = bypassMuteSolo = false;
            chokeGain = 1.0f;
            for (auto& p : phase) p = 0.0;
            env = env2 = pitchEnv = pitchEnv2 = gain = 0.0f;
            age = 0;
            lpState = hpState = 0.0f;
            filterA.resetState();
            filterB.resetState();
        }
    };
    std::array<VoiceState, numVoices> voices;

    std::uint32_t noiseState = 0x808808u;
    float nextNoise(); // white noise, -1..1 (xorshift32)

    /** Trigger a voice. accent01: 0 = plain hit, 1 = full accent.
        velocity01 scales level (MIDI); sequencer hits pass 1.
        forceConga: -1 = follow the row's switch, 0/1 = force. */
    void triggerVoice (int voice, float accent01, float velocity01,
                       int forceConga = -1, bool bypassMuteSolo = false);
    float renderVoice (int voice);
    bool voiceAudible (int voice) const; // mute/solo

    //======================================================================
    // Sequencer scheduler (audio thread only).
    enum class SeqMode { none, host, internal };
    SeqMode seqMode = SeqMode::none;

    // Host sync.
    bool hostResync = true;
    double lastHostPpq = 0.0;
    std::int64_t nextHostStep = 0; // absolute 16th index to trigger

    // Internal transport.
    std::int64_t internalPos = 0;    // samples since transport start
    double nextInternalStepAt = 0.0; // in internalPos units
    int internalStep = 0;

    void triggerStep (int stepIndex);

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smMaster;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Djdd808Processor)
};
