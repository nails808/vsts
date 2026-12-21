#pragma once

#include "../../shared/DjddProcessor.h"

#include <array>
#include <atomic>
#include <cstdint>

// DJDD-303 -- monophonic acid bass synth + 16-step sequencer,
// reinterpreted from the Roland TB-303 Bass Line (1981): single VCO
// (saw / square), tuning, cutoff, resonance, env mod, decay and
// accent knobs, a diode-ladder-style resonant low-pass, accent
// (filter + amp emphasis) and fixed-time slide (pitch glide with no
// envelope retrigger). See docs/fidelity-djdd-303.md for what is
// modelled, approximated and deliberately added (host sync, swing,
// pattern slots A-H, MIDI playing, randomise).
//
// This is the suite's first instrument: no audio input, stereo out,
// MIDI in. The sequencer pattern data lives outside the APVTS
// parameters (8 patterns x 16 steps) in packed atomics so the audio
// thread can read steps lock-free while the editor edits them; it is
// saved into the plugin state alongside the APVTS tree.

class Djdd303Processor final : public DjddProcessor
{
public:
    static constexpr int numSteps = 16;
    static constexpr int numPatterns = 8;

    struct Step
    {
        int note = 36; // MIDI note (36 = C2)
        bool gate = false;
        bool accent = false;
        bool slide = false;
    };

    Djdd303Processor();

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    // Instrument, not an effect.
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 1.0; }
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    // State: APVTS parameters + sequencer patterns.
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //======================================================================
    // Pattern access (message thread writes, audio thread reads).
    Step getStep (int pattern, int step) const;
    void setStep (int pattern, int step, Step value);
    int currentPattern() const;
    void randomisePattern (int pattern);
    void clearPattern (int pattern);

    /** Step currently sounding from the sequencer, or -1. */
    int currentStep() const { return currentStepAtomic.load (std::memory_order_relaxed); }
    bool sequencerPlaying() const { return seqPlayingAtomic.load (std::memory_order_relaxed); }

    /** Editor audition: play a note (ignored while the sequencer runs). */
    void previewNote (int midiNote) { previewAtomic.store (midiNote, std::memory_order_relaxed); }
    void previewNoteOff() { previewAtomic.store (-2, std::memory_order_relaxed); }

protected:
    void prepareAudio (double sampleRate, int maxBlockSize) override;
    void processAudio (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;

private:
    static ParameterLayout createParameterLayout();
    void loadPresetPatterns();

    static std::uint32_t packStep (Step s)
    {
        return (std::uint32_t) (s.note & 0x7f)
             | (s.gate   ? 1u << 8  : 0u)
             | (s.accent ? 1u << 9  : 0u)
             | (s.slide  ? 1u << 10 : 0u);
    }
    static Step unpackStep (std::uint32_t v)
    {
        return { (int) (v & 0x7f), (v & (1u << 8)) != 0,
                 (v & (1u << 9)) != 0, (v & (1u << 10)) != 0 };
    }

    // Parameters (raw pointers into the APVTS).
    std::atomic<float>* pTuning = nullptr;
    std::atomic<float>* pCutoff = nullptr;
    std::atomic<float>* pResonance = nullptr;
    std::atomic<float>* pEnvMod = nullptr;
    std::atomic<float>* pDecay = nullptr;
    std::atomic<float>* pAccent = nullptr;
    std::atomic<float>* pVolume = nullptr;
    std::atomic<float>* pWaveform = nullptr; // 0 = saw, 1 = square
    std::atomic<float>* pSeqOn = nullptr;
    std::atomic<float>* pPlay = nullptr;     // internal transport
    std::atomic<float>* pBpm = nullptr;
    std::atomic<float>* pSwing = nullptr;
    std::atomic<float>* pGate = nullptr;
    std::atomic<float>* pPattern = nullptr;

    // Pattern data: packed steps, lock-free both ways.
    std::array<std::array<std::atomic<std::uint32_t>, numSteps>, numPatterns> patterns;

    std::atomic<int> currentStepAtomic { -1 };
    std::atomic<bool> seqPlayingAtomic { false };
    std::atomic<int> previewAtomic { -1 };

    //======================================================================
    // Voice (audio thread only).
    struct Voice
    {
        double phase = 0.0;
        float currentNote = 36.0f; // gliding pitch, MIDI note units
        float targetNote = 36.0f;
        bool gateOn = false;
        bool attacking = false;
        float ampEnv = 0.0f;
        float filterEnv = 0.0f;
        float accentEnv = 0.0f;    // decaying accent emphasis
        float accentLatch = 0.0f;  // accent strength latched at trigger
                                   // (forces fixed MEG/VCA decay times)
        float accentMemory = 0.0f; // slow bloom across repeated accents
        float ladder[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        float feedbackHp = 0.0f;   // resonance-path high-pass state
        float ladderOut = 0.0f;    // last stage output (feedback tap)
        int soundingNote = -1;     // MIDI note holding the gate, if any

        void reset()
        {
            phase = 0.0;
            gateOn = attacking = false;
            ampEnv = filterEnv = accentEnv = accentLatch = accentMemory = 0.0f;
            for (auto& s : ladder) s = 0.0f;
            feedbackHp = 0.0f;
            ladderOut = 0.0f;
            soundingNote = -1;
        }
    } voice;

    void noteOn (int midiNote, float accent01, bool slide);
    void gateOff();

    // Held MIDI notes for legato playing (audio thread only).
    std::array<int, 16> heldNotes {};
    int numHeld = 0;
    float pitchBendSemis = 0.0f;
    float modWheel01 = 0.0f;

    //======================================================================
    // Sequencer scheduler (audio thread only).
    enum class SeqMode { none, host, internal };
    SeqMode seqMode = SeqMode::none;

    // Host sync.
    bool hostResync = true;
    double lastHostPpq = 0.0;
    std::int64_t nextHostStep = 0;   // absolute 16th index to trigger
    double hostGateOffPpq = 0.0;
    bool hostGateOffPending = false;

    // Internal transport.
    std::int64_t internalPos = 0;    // samples since transport start
    double nextInternalStepAt = 0.0; // in internalPos units
    double internalGateOffAt = 0.0;
    bool internalGateOffPending = false;
    int internalStep = 0;

    void triggerStep (int stepIndex, bool& gateOffNeeded);

    struct RenderParams
    {
        float cutoff01, resonance01, envMod01, accent01, volume01, tuningSemis;
        float decaySeconds;
        bool square;
    };
    float renderSample (const RenderParams& rp);

    // Smoothed knob values (audio thread).
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smCutoff, smResonance,
        smEnvMod, smAccent, smVolume, smTuning;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Djdd303Processor)
};
