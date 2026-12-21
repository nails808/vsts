#pragma once

#include "../../shared/DjddProcessor.h"

#include <array>
#include <atomic>
#include <cmath>
#include <vector>

// XONE FX -- Allen & Heath Xone:92 VCF filter, ported from the DJDD
// Max for Live device: combinable HPF / BPF / LPF responses (summed,
// like the hardware's illuminated switches -- HPF+LPF is a notch, all
// three together are all-pass), FREQ log sweep 30 Hz-20 kHz, RES
// 0-100 %. No type toggled = filter off (exact dry passthrough).
//
// Defaults follow the M4L: FREQ 50 %, RES 0, all toggles off. The M4L
// also reset FREQ/RES to per-type defaults whenever a type was
// toggled on; that is deliberately NOT ported -- in a DAW it would
// fight automation and preset recall. Toggling only crossfades the
// response in/out (smoothed gains).
//
// DSP: one TPT state-variable filter per channel (12 dB/oct, as
// the hardware) run at 2x oversampling (windowed-sinc polyphase
// up/down), so the analogue behaviour in the loop stays clean: as
// RES rises, the filter input is progressively tanh-saturated and
// the feedback damping increases with the bandpass state, which
// caps the resonance peak at a musical level (Q 0.71 mild to ~14
// wild; the hardware does not self-oscillate). Summed responses
// match the manual: HPF+LPF is a notch, all three are all-pass.
// A soft ceiling guards resonant peaks; with no type toggled
// the output is exact dry, delayed 15 samples to match the
// oversampler (reported as plugin latency) so the soft-switch
// crossfade -- the hardware switches are soft-switched against
// clicks -- is time-aligned with no level dip. The hardware's
// per-filter ON
// switch, LFO and channel assign are not modelled (no params for
// them); toggling a type on is the on switch.
// See ~/workspace/vsts/docs/fidelity-mixers.md.

namespace djdd_xone_fx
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

inline float softCeiling (float x)
{
    const float a = std::abs (x);
    if (a <= 0.95f)
        return x;
    const float y = 0.95f + 0.05f * std::tanh ((a - 0.95f) / 0.05f);
    return x < 0.0f ? -y : y;
}
} // namespace djdd_xone_fx

class DjddXoneFxProcessor final : public DjddProcessor
{
public:
    DjddXoneFxProcessor();

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

protected:
    void prepareAudio (double sampleRate, int maxBlockSize) override;
    void processAudio (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;

private:
    static ParameterLayout createParameterLayout();
    void updateTargets (bool snap);

    std::atomic<float>* freqParam = nullptr;
    std::atomic<float>* resParam = nullptr;
    std::atomic<float>* toggleParam[3] {}; // HPF, BPF, LPF

    // Smoothed in % (freq % maps log to Hz, so the sweep is even).
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> freqPct, resPct;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> typeGain[3];
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> wetGain;

    djdd_xone_fx::Oversampler oversampler;
    std::array<djdd_xone_fx::TptSvf, 2> svf;
    // Dry copy delayed by the oversampler's 15-sample group
    // delay, so off is exact dry at the reported latency and
    // the soft-switch crossfade is time-aligned.
    float dryDelay[2][15] {};
    int dryPos[2] {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddXoneFxProcessor)
};
