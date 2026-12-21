#pragma once

#include "../../shared/DjddProcessor.h"

#include <array>
#include <atomic>
#include <cmath>
#include <vector>

// UREI 1620 -- Urei 1620 rotary channel + 3-band isolator, ported
// from the DJDD Max for Live device. Note: the isolator is the
// Bozak-style pairing (as at Paradise Garage, a Bozak ISO-X style
// isolator alongside the rotary mixer), not part of the 1620 itself.
//
// Controls (M4L ranges/defaults): LEVEL 0-100 % rotary taper
// (audio/log-style: default 75 % is the unity working level --
// the ~2 o'clock position rotary DJs mix at, since the 1620 has
// no channel trim -- 100 % pushes +6 dB into the warmth stage,
// 50 % is about -11 dB, 25 % about -29 dB, for long smooth
// blends), BASS/MID/TREBLE 0-100 % isolator, centre (50 %) unity,
// +6 dB at full clockwise, full kill at full anticlockwise
// (square-law below centre), per the Bozak ISO-X gain range.
//
// DSP: LEVEL -> gentle warmth saturation (tanh at 2x oversampling;
// the 1620 is a clean mixer, THD < 0.1 % even at +20 dBu, so this
// stays near-inaudible at working level and only rounds peaks
// when pushed) -> 3rd-order Butterworth isolator crossover tree
// at 400 Hz / 4 kHz, the ISO-X's published 18 dB/oct slopes
// (1st-order section + Q = 1 state-variable section per output,
// allpass phase compensation on the BASS band; LP+HP of a
// Butterworth-3 pair sums magnitude-flat, so bands sum flat at
// unity and kills are total) -> soft safety ceiling. The ISO-X
// 4-band mode (extra sub split at 80/100 Hz) is not modelled --
// no param for it. See ~/workspace/vsts/docs/fidelity-mixers.md.

namespace djdd_urei1620
{
struct TptSvf
{
    float ic1 = 0.0f, ic2 = 0.0f;

    void reset() { ic1 = ic2 = 0.0f; }

    // bp is normalised to unity peak gain (k * v1), so hp+bp+lp sums
    // to the input (all-pass) and hp+lp is a true notch at cutoff.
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
};

// Minimal polyphase windowed-sinc oversampler (no juce_dsp
// dependency). Buffers are allocated in prepare(); process() does
// no allocation. Group delay is 15 input samples (measured
// from the impulse response), reported via setLatencySamples.
struct Oversampler
{
    static constexpr int tapsPerPhase = 16;

    int factor = 2;
    std::vector<float> coeff; // length tapsPerPhase * factor, DC gain 1
    std::array<std::vector<float>, 2> upHist, downHist;
    std::array<int, 2> upPos { 0, 0 }, downPos { 0, 0 };

    void prepare (int newFactor)
    {
        factor = newFactor;
        const int length = tapsPerPhase * factor;
        coeff.assign ((size_t) length, 0.0f);
        const double pi = 3.141592653589793;
        double sum = 0.0;
        for (int i = 0; i < length; ++i)
        {
            const double t = ((double) i - (length - 1) / 2.0) / (double) factor;
            const double x = 0.92 * t; // cutoff just below input Nyquist
            const double sinc = (x == 0.0) ? 1.0 : std::sin (pi * x) / (pi * x);
            const double w = 0.42 - 0.5 * std::cos (2.0 * pi * i / (length - 1))
                           + 0.08 * std::cos (4.0 * pi * i / (length - 1)); // Blackman
            coeff[(size_t) i] = (float) (sinc * w);
            sum += coeff[(size_t) i];
        }
        for (auto& c : coeff)
            c = (float) (c / sum);
        for (int ch = 0; ch < 2; ++ch)
        {
            upHist[(size_t) ch].assign (tapsPerPhase, 0.0f);
            downHist[(size_t) ch].assign ((size_t) length, 0.0f);
            upPos[(size_t) ch] = 0;
            downPos[(size_t) ch] = 0;
        }
    }

    void reset()
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            std::fill (upHist[(size_t) ch].begin(), upHist[(size_t) ch].end(), 0.0f);
            std::fill (downHist[(size_t) ch].begin(), downHist[(size_t) ch].end(), 0.0f);
            upPos[(size_t) ch] = 0;
            downPos[(size_t) ch] = 0;
        }
    }

    // fn is called once per oversampled sample.
    template <typename Fn>
    float process (int channel, float in, Fn&& fn)
    {
        if (coeff.empty())
            return fn (in);

        const int length = tapsPerPhase * factor;
        auto& uh = upHist[(size_t) channel];
        auto& dh = downHist[(size_t) channel];
        int& up = upPos[(size_t) channel];
        int& down = downPos[(size_t) channel];

        uh[(size_t) up] = in;
        for (int m = 0; m < factor; ++m)
        {
            float upSample = 0.0f;
            for (int k = 0; k < tapsPerPhase; ++k)
            {
                const int idx = (up - k + tapsPerPhase) % tapsPerPhase;
                upSample += uh[(size_t) idx] * coeff[(size_t) (m + k * factor)];
            }
            dh[(size_t) down] = fn (upSample * (float) factor);
            down = (down + 1) % length;
        }
        up = (up + 1) % tapsPerPhase;

        float out = 0.0f;
        for (int j = 0; j < length; ++j)
        {
            const int idx = (down - 1 - j + length) % length;
            out += dh[(size_t) idx] * coeff[(size_t) j];
        }
        return out;
    }
};

// One-pole TPT section (bilinear), the real pole of the
// Butterworth-3 pair. hp = in - lp.
struct OnePole
{
    float ic = 0.0f;

    void reset() { ic = 0.0f; }

    float processLp (float in, float g)
    {
        const float v = (in - ic) * g / (1.0f + g);
        const float lp = v + ic;
        ic = lp + v;
        return lp;
    }

    float processHp (float in, float g)
    {
        return in - processLp (in, g);
    }
};

// 3rd-order Butterworth crossover pair (18 dB/oct, the Bozak
// ISO-X slope): a Q = 1 state-variable section cascaded with a
// one-pole section per output, both at the crossover frequency.
// lp + hp sums to an allpass (magnitude-flat, -3 dB per output
// at crossover), which is also how the compensation allpasses
// below are built.
struct Bw3
{
    TptSvf lpSvf, hpSvf;
    OnePole lpPole, hpPole;

    void reset()
    {
        lpSvf.reset(); hpSvf.reset();
        lpPole.reset(); hpPole.reset();
    }

    void process (float in, float g, float& lpOut, float& hpOut)
    {
        constexpr float k = 1.0f; // Q = 1 section of Butterworth-3
        lpOut = lpPole.processLp (lpSvf.process (in, g, k).lp, g);
        hpOut = hpPole.processHp (hpSvf.process (in, g, k).hp, g);
    }

    float processAllpass (float in, float g)
    {
        float lp, hp;
        process (in, g, lp, hp);
        return lp + hp;
    }
};

inline float softCeiling (float x)
{
    const float a = std::abs (x);
    if (a <= 0.95f)
        return x;
    const float y = 0.95f + 0.05f * std::tanh ((a - 0.95f) / 0.05f);
    return x < 0.0f ? -y : y;
}
} // namespace djdd_urei1620

class DjddUrei1620Processor final : public DjddProcessor
{
public:
    DjddUrei1620Processor();

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

protected:
    void prepareAudio (double sampleRate, int maxBlockSize) override;
    void processAudio (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;

private:
    static ParameterLayout createParameterLayout();
    void updateTargets (bool snap);

    // Band order, low to high: BASS, MID, TREBLE.
    static constexpr int numBands = 3;
    static constexpr int numSplits = numBands - 1;
    static constexpr float splitHz[numSplits] = { 400.0f, 4000.0f };

    std::atomic<float>* levelParam = nullptr;
    std::atomic<float>* bandParam[numBands] {};

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> levelGain;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> bandGain[numBands];

    djdd_urei1620::Oversampler oversampler; // 2x, for warmth

    struct ChannelState
    {
        // Butterworth-3 crossover tree, plus allpass phase
        // compensation for
        // earlier bands at each later split (comp[band][split] is
        // only used where split > band), so the bands sum
        // magnitude-flat at unity and kills are true kills.
        djdd_urei1620::Bw3 xover[numSplits];
        djdd_urei1620::Bw3 comp[numBands][numSplits];
        void reset()
        {
            for (auto& f : xover) f.reset();
            for (auto& row : comp)
                for (auto& f : row) f.reset();
        }
    };
    std::array<ChannelState, 2> channels;
    float splitG[numSplits] {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddUrei1620Processor)
};
