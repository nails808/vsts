#pragma once

#include "../../shared/DjddProcessor.h"

#include <array>
#include <atomic>
#include <cmath>

// DJM EQ -- 3-band DJ channel EQ / isolator modelled on the
// Pioneer DJ DJM-A9: +6 dB boost, EQ CURVE switch selecting
// -26 dB EQ cut or full-kill ISO (isolator) cut, centre flat.
//
// The two curves are different topologies on the hardware, and
// here too:
//   EQ  -- shelving LOW/HI + bell MID biquad cascade at the
//          documented DJM band frequencies (70 Hz / 1 kHz /
//          13 kHz). Centre is exact identity. (The A9 manual
//          quotes the -26/+6 dB characteristic at 20 Hz / 1 kHz /
//          20 kHz -- the frequencies where full gain is reached;
//          Pioneer do not publish the shelf corners or the
//          isolator crossovers, and say the A9 isolator response
//          was "optimised" over the DJM-900NXS2 without figures.)
//   ISO -- Linkwitz-Riley 4th-order crossover isolator split at
//          265 / 3606 Hz (geometric means of the band frequencies,
//          as in the M4L), TPT state-variable filters
//          (Q = 1/sqrt(2) per stage) with allpass phase
//          compensation on the LOW band. Bands sum magnitude-flat
//          at unity (centre flat, phase-rotated like a hardware
//          isolator) and full anticlockwise is a true kill.
//
// Both paths run continuously and the EQ CURVE switch crossfades
// between them (~20 ms), so switching with the knobs turned down
// glides instead of clicking; boosts are +6 dB in both curves,
// like the hardware. Knobs are -100..+100 % with 0 (centre) flat,
// as on Xone EQ. See ~/workspace/vsts/docs/fidelity-mixers.md.

namespace djdd_djm_eq
{
// Biquad, transposed direct-form II, normalised coefficients.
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

// Linkwitz-Riley 4th-order crossover pair: two cascaded TPT SVFs
// per output. lp + hp sums to an allpass (magnitude-flat), which is
// also how the compensation allpasses below are built.
struct Lr4
{
    TptSvf lpStage[2], hpStage[2];

    void reset()
    {
        for (auto& f : lpStage) f.reset();
        for (auto& f : hpStage) f.reset();
    }

    void process (float in, float g, float k, float& lpOut, float& hpOut)
    {
        lpOut = lpStage[1].process (lpStage[0].process (in, g, k).lp, g, k).lp;
        hpOut = hpStage[1].process (hpStage[0].process (in, g, k).hp, g, k).hp;
    }

    float processAllpass (float in, float g, float k)
    {
        float lp, hp;
        process (in, g, k, lp, hp);
        return lp + hp;
    }
};

// Transparent safety ceiling: untouched below 0.95, soft-knee
// asymptote at 1.0 above it. Plugin safety net, not hardware
// behaviour; documented as a deviation.
inline float softCeiling (float x)
{
    const float a = std::abs (x);
    if (a <= 0.95f)
        return x;
    const float y = 0.95f + 0.05f * std::tanh ((a - 0.95f) / 0.05f);
    return x < 0.0f ? -y : y;
}
} // namespace djdd_djm_eq

class DjddDjmEqProcessor final : public DjddProcessor
{
public:
    DjddDjmEqProcessor();

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

protected:
    void prepareAudio (double sampleRate, int maxBlockSize) override;
    void processAudio (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;

private:
    static ParameterLayout createParameterLayout();
    void updateTargets (bool snap);

    // Band order, low to high: LOW, MID, HI.
    static constexpr int numBands = 3;
    static constexpr int numSplits = numBands - 1;
    static constexpr float bandHz[numBands] = { 70.0f, 1000.0f, 13000.0f };
    static constexpr float splitHz[numSplits] = { 265.0f, 3606.0f };

    std::atomic<float>* param[numBands] {};
    std::atomic<float>* curveParam = nullptr; // 0 = EQ, 1 = ISO
    // Smoothed in knob %; EQ dB and ISO band gains derived per sample.
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> knob[numBands];
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> isoMix;

    struct ChannelState
    {
        djdd_djm_eq::Biquad eq[numBands]; // EQ path: shelf, bell, shelf
        // ISO path: LR4 crossover tree plus allpass phase
        // compensation for earlier bands at each later split.
        djdd_djm_eq::Lr4 xover[numSplits];
        djdd_djm_eq::Lr4 comp[numBands][numSplits];
        void reset()
        {
            for (auto& f : eq) f.reset();
            for (auto& f : xover) f.reset();
            for (auto& row : comp)
                for (auto& f : row) f.reset();
        }
    };
    std::array<ChannelState, 2> channels;
    float splitG[numSplits] {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddDjmEqProcessor)
};
