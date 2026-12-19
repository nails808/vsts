#pragma once

#include "../../shared/DjddProcessor.h"

#include <array>
#include <atomic>
#include <cmath>

// Xone EQ -- 4-band DJ channel EQ modelled on the Allen & Heath
// Xone:92 music EQ (manual AP5345): LO shelving below the 250 Hz
// turning point, LO MID bell centred 350 Hz, HI MID bell centred
// 2 kHz, HI shelving above 2.5 kHz. Boost is +6 dB on every band;
// the mids cut to -30 dB; LO/HI cut to total kill, where the
// response becomes a 12 dB/oct high-pass (LO) / low-pass (HI)
// filter at the turning point. Mid Q is asymmetric like the
// hardware: narrow on boost, wide on cut ("wide Q for cut, narrow
// Q for boost" -- A&H), which stops accumulated gain when all
// bands are boosted together.
//
// Knob choice: -100..+100 % with 0 (centre) flat, recognisable
// from the M4L device family rather than a dB readout. The %
// travel maps to asymmetric dB curves like the hardware.
//
// DSP: RBJ biquad cascade (shelf / bell / bell / shelf) -- the
// hardware topology, not a crossover isolator. At centre every
// biquad is exactly identity, so centre is sample-identical to
// dry. On the LO/HI cut side the shelf deepens to about -21 dB
// by -75 % travel, then morphs (smoothstep crossfade over the
// last quarter of travel) into the 12 dB/oct TPT state-variable
// HP/LP the manual describes at full anticlockwise, so full kill
// is a true filter roll-off, not a muted crossover band: e.g. LO
// fully CCW is -12 dB at 125 Hz, -3 dB at 250 Hz and passes
// 500 Hz nearly intact, the hardware behaviour DJs use for
// bass swaps.
// See ~/workspace/vsts/docs/fidelity-mixers.md for the audit.

namespace djdd_xone_eq
{
// Biquad, transposed direct-form II. Coefficients are normalised
// (a0 = 1) and recomputed per sample from the smoothed knobs.
struct Biquad
{
    float s1 = 0.0f, s2 = 0.0f;
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;

    void reset() { s1 = s2 = 0.0f; }

    float process (float in)
    {
        const float out = b0 * in + s1;
        s1 = b1 * in - a1 * out + s2;
        s2 = b2 * in - a2 * out;
        return out;
    }

    // RBJ peaking bell. gainDb = 0 gives exact identity.
    void setBell (float freqHz, float gainDb, float q, double sampleRate)
    {
        const float a = std::pow (10.0f, gainDb / 40.0f);
        const float w = juce::MathConstants<float>::twoPi
                        * juce::jlimit (10.0f, (float) (sampleRate * 0.49), freqHz)
                        / (float) sampleRate;
        const float alpha = std::sin (w) / (2.0f * q);
        const float cosW = std::cos (w);
        const float a0 = 1.0f + alpha / a;
        b0 = (1.0f + alpha * a) / a0;
        b1 = (-2.0f * cosW) / a0;
        b2 = (1.0f - alpha * a) / a0;
        a1 = b1;
        a2 = (1.0f - alpha / a) / a0;
    }

    // RBJ shelf (Q-parameterised). gainDb = 0 gives exact identity.
    void setShelf (float freqHz, float gainDb, float q, bool lowShelf,
                   double sampleRate)
    {
        const float a = std::pow (10.0f, gainDb / 40.0f);
        const float w = juce::MathConstants<float>::twoPi
                        * juce::jlimit (10.0f, (float) (sampleRate * 0.49), freqHz)
                        / (float) sampleRate;
        const float alpha = std::sin (w) / (2.0f * q);
        const float cosW = std::cos (w);
        const float twoSqrtAAlpha = 2.0f * std::sqrt (a) * alpha;
        float a0;
        if (lowShelf)
        {
            b0 = a * ((a + 1.0f) - (a - 1.0f) * cosW + twoSqrtAAlpha);
            b1 = 2.0f * a * ((a - 1.0f) - (a + 1.0f) * cosW);
            b2 = a * ((a + 1.0f) - (a - 1.0f) * cosW - twoSqrtAAlpha);
            a0 = (a + 1.0f) + (a - 1.0f) * cosW + twoSqrtAAlpha;
            a1 = -2.0f * ((a - 1.0f) + (a + 1.0f) * cosW);
            a2 = (a + 1.0f) + (a - 1.0f) * cosW - twoSqrtAAlpha;
        }
        else
        {
            b0 = a * ((a + 1.0f) + (a - 1.0f) * cosW + twoSqrtAAlpha);
            b1 = -2.0f * a * ((a - 1.0f) + (a + 1.0f) * cosW);
            b2 = a * ((a + 1.0f) + (a - 1.0f) * cosW - twoSqrtAAlpha);
            a0 = (a + 1.0f) - (a - 1.0f) * cosW + twoSqrtAAlpha;
            a1 = 2.0f * ((a - 1.0f) - (a + 1.0f) * cosW);
            a2 = (a + 1.0f) - (a - 1.0f) * cosW - twoSqrtAAlpha;
        }
        b0 /= a0; b1 /= a0; b2 /= a0; a1 /= a0; a2 /= a0;
    }
};

// Topology-preserving-transform state-variable filter (Zavalishin),
// used for the 12 dB/oct LO-kill high-pass and HI-kill low-pass.
struct TptSvf
{
    float ic1 = 0.0f, ic2 = 0.0f;

    void reset() { ic1 = ic2 = 0.0f; }

    struct Out { float lp, bp, hp; };

    Out process (float in, float g, float k)
    {
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float a2 = g * a1;
        const float a3 = g * a2;
        const float v3 = in - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return { v2, k * v1, in - k * v1 - v2 };
    }

    static float gFor (float freqHz, double sampleRate)
    {
        const float f = juce::jlimit (10.0f, (float) (sampleRate * 0.49), freqHz);
        return std::tan (juce::MathConstants<float>::pi * f / (float) sampleRate);
    }
};

// Transparent safety ceiling (the M4L used a hard clip~ at +/-0.98):
// untouched below 0.95, soft-knee asymptote at 1.0 above it. This is
// a plugin safety net, not hardware behaviour (the 92 has ~+22 dB
// channel headroom); documented as a deviation.
inline float softCeiling (float x)
{
    const float a = std::abs (x);
    if (a <= 0.95f)
        return x;
    const float y = 0.95f + 0.05f * std::tanh ((a - 0.95f) / 0.05f);
    return x < 0.0f ? -y : y;
}
} // namespace djdd_xone_eq

class DjddXoneEqProcessor final : public DjddProcessor
{
public:
    DjddXoneEqProcessor();

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

protected:
    void prepareAudio (double sampleRate, int maxBlockSize) override;
    void processAudio (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;

private:
    static ParameterLayout createParameterLayout();
    void updateTargets (bool snap);

    // Band order, low to high: LO, LO MID, HI MID, HI.
    static constexpr int numBands = 4;
    static constexpr float bandHz[numBands] = { 250.0f, 350.0f, 2000.0f, 2500.0f };

    std::atomic<float>* param[numBands] {};
    // Smoothed in knob %; dB/Q/morph mappings applied per sample.
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> knob[numBands];

    struct ChannelState
    {
        djdd_xone_eq::Biquad eq[numBands]; // shelf, bell, bell, shelf
        djdd_xone_eq::TptSvf loKillHp;     // LO total-kill high-pass
        djdd_xone_eq::TptSvf hiKillLp;     // HI total-kill low-pass
        void reset()
        {
            for (auto& f : eq) f.reset();
            loKillHp.reset();
            hiKillLp.reset();
        }
    };
    std::array<ChannelState, 2> channels;
    float loKillG = 0.0f, hiKillG = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddXoneEqProcessor)
};
