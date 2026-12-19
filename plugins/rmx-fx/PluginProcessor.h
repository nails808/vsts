#pragma once

// RMX FX -- DJDD VST port of the Pioneer RMX-1000 Scene FX + Isolate FX
// sections (Max for Live spec: ~/workspace/rmx1000-device/README.md).
// No sampler / X-Pad / Release FX, matching the M4L device.
// Signal chain: Input -> Scene FX -> Isolate FX -> Output.
//
// Scene FX (10): BPF Echo, Echo, Noise, Spiral Up, Reverb Up,
//   HPF Echo, LPF Echo, Crush Echo, Spiral Down, Reverb Down.
//   Per the RMX-1000 manual the big Scene knob is NOT a generic
//   wet/dry: it sets BPF/HPF/LPF cutoff, Echo balance, Noise filter
//   cutoff, Spiral delay time, Reverb degree, Crush degree.
//   Fully CCW = original sound only. Sub 1 is echo delay time on
//   most effects -- here the Beat param takes that role, so Sub 1
//   is reassigned (feedback trim / noise volume / reverb degree);
//   Sub 2 keeps its manual roles (modulation, filter cutoff, pitch
//   amount, reverb HP/LP cutoff). See docs/fidelity-djm-rmx.md.
// Isolate FX modes: None / Isolator / Cut-Add / Trans-Roll / Gate-Drive,
//   Low/Mid/Hi bipolar knobs, centre neutral, bands split 200 Hz / 2 kHz
//   with a Linkwitz-Riley crossover (crossover freqs unpublished).

#include "../../shared/DjddProcessor.h"
#if __has_include(<JuceHeader.h>)
 #include <JuceHeader.h>
#endif

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace djdd::dsp
{
//==============================================================================
inline float clampf (float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float lerpf  (float a, float b, float t)   { return a + (b - a) * t; }
// Exponential sweep lo->hi for t in [0,1] (filter cutoffs etc.)
inline float expMap (float lo, float hi, float t) { return lo * std::pow (hi / lo, clampf (t, 0.0f, 1.0f)); }
inline float softClip (float x) { return std::tanh (x); }
// Smooth 0..1 fade between edges (engage crossfades near knob centre)
inline float smoothstep (float e0, float e1, float x)
{
    const float t = clampf ((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

//==============================================================================
/** RBJ biquad, transposed direct form II. Used for Linkwitz-Riley
    crossovers (two cascaded Butterworth sections, Q = 1/sqrt(2)). */
struct Biquad
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float s1 = 0.0f, s2 = 0.0f;

    void reset() { s1 = s2 = 0.0f; }

    void setLowpass  (double sr, float freq, float q) { set (sr, freq, q, 0); }
    void setHighpass (double sr, float freq, float q) { set (sr, freq, q, 1); }

    void set (double sr, float freq, float q, int type)
    {
        freq = clampf (freq, 10.0f, (float) sr * 0.49f);
        const float w  = 2.0f * 3.14159265358979f * freq / (float) sr;
        const float cw = std::cos (w), sw = std::sin (w);
        const float alpha = sw / (2.0f * q);
        float nb0, nb1, nb2;
        if (type == 0)      { nb0 = (1.0f - cw) * 0.5f; nb1 = 1.0f - cw;  nb2 = (1.0f - cw) * 0.5f; }
        else                { nb0 = (1.0f + cw) * 0.5f; nb1 = -(1.0f + cw); nb2 = (1.0f + cw) * 0.5f; }
        const float a0 = 1.0f + alpha;
        b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0;
        a1 = -2.0f * cw / a0; a2 = (1.0f - alpha) / a0;
    }

    float process (float x)
    {
        const float y = b0 * x + s1;
        s1 = b1 * x - a1 * y + s2;
        s2 = b2 * x - a2 * y;
        return y;
    }
};

/** 3-band Linkwitz-Riley (LR4) crossover, one channel.
    low = LP(f1), rest = HP(f1), mid = LP(f2, rest), high = HP(f2, rest).
    Bands sum (near-)flat, so unselected bands can stay dry. */
struct Crossover3
{
    Biquad lp1a, lp1b, hp1a, hp1b, lp2a, lp2b, hp2a, hp2b;

    void prepare (double sr, float fLow, float fHigh)
    {
        constexpr float q = 0.70710678f; // Butterworth; cascaded pair = LR4
        lp1a.setLowpass (sr, fLow, q);  lp1b.setLowpass (sr, fLow, q);
        hp1a.setHighpass (sr, fLow, q); hp1b.setHighpass (sr, fLow, q);
        lp2a.setLowpass (sr, fHigh, q); lp2b.setLowpass (sr, fHigh, q);
        hp2a.setHighpass (sr, fHigh, q); hp2b.setHighpass (sr, fHigh, q);
        reset();
    }
    void reset()
    {
        lp1a.reset(); lp1b.reset(); hp1a.reset(); hp1b.reset();
        lp2a.reset(); lp2b.reset(); hp2a.reset(); hp2b.reset();
    }
    void process (float x, float& low, float& mid, float& high)
    {
        low = lp1b.process (lp1a.process (x));
        const float rest = hp1b.process (hp1a.process (x));
        mid  = lp2b.process (lp2a.process (rest));
        high = hp2b.process (hp2a.process (rest));
    }
};

//==============================================================================
/** TPT state-variable filter (Zavalishin). Stable under fast cutoff
    modulation; gives LP/BP/HP/notch from one core. */
struct Svf
{
    float ic1 = 0.0f, ic2 = 0.0f;
    float g = 0.0f, k = 1.4142f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
    double sr = 48000.0;

    void prepare (double sampleRate) { sr = sampleRate; reset(); set (1000.0f, 0.7071f); }
    void reset() { ic1 = ic2 = 0.0f; }

    void set (float cutoffHz, float q)
    {
        cutoffHz = clampf (cutoffHz, 10.0f, (float) sr * 0.49f);
        g = std::tan (3.14159265358979f * cutoffHz / (float) sr);
        k = 1.0f / clampf (q, 0.3f, 20.0f);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    struct Out { float lp, bp, hp, notch; };
    Out process (float x)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return { v2, v1, x - k * v1 - v2, x - k * v1 };
    }
};

/** One-pole lowpass (damping in feedback paths, envelope smoothing). */
struct OnePole
{
    float z = 0.0f, coeff = 0.0f; // coeff = pole position 0..1
    void reset() { z = 0.0f; }
    void setCutoff (double sr, float freq)
    {
        coeff = std::exp (-2.0f * 3.14159265358979f * clampf (freq, 10.0f, (float) sr * 0.5f) / (float) sr);
    }
    float process (float x) { z = (1.0f - coeff) * x + coeff * z; return z; }
};

//==============================================================================
/** Fractional delay line, cubic (Catmull-Rom) interpolation.
    Preallocated in prepare(); no allocation while processing. */
struct DelayLine
{
    std::vector<float> buf;
    int writePos = 0;
    int size = 0;

    void prepare (double sr, double maxSeconds)
    {
        size = (int) std::ceil (sr * maxSeconds) + 8;
        buf.assign ((size_t) size, 0.0f);
        writePos = 0;
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
    void write (float x)
    {
        buf[(size_t) writePos] = x;
        if (++writePos >= size) writePos = 0;
    }
    // Read `delaySamples` behind the most recent write.
    float read (float delaySamples) const
    {
        delaySamples = clampf (delaySamples, 0.0f, (float) (size - 4));
        float pos = (float) writePos - 1.0f - delaySamples;
        while (pos < 0.0f) pos += (float) size;
        const int i1 = (int) pos;
        const float frac = pos - (float) i1;
        auto at = [this] (int i) { return buf[(size_t) ((i % size + size) % size)]; };
        const float y0 = at (i1 - 1), y1 = at (i1), y2 = at (i1 + 1), y3 = at (i1 + 2);
        // Catmull-Rom
        return y1 + 0.5f * frac * (y2 - y0
               + frac * (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3
               + frac * (3.0f * (y1 - y2) + y3 - y0)));
    }
};

/** Dual crossfaded delay-tap pitch shifter (as in the M4L devices).
    Hann-complementary tap gains; window ~45 ms by default. */
struct PitchShifter
{
    DelayLine delay;
    float phase = 0.0f;       // 0..1 across the window
    float windowSamples = 2048.0f;

    void prepare (double sr, float windowSeconds = 0.045f)
    {
        windowSamples = (float) (sr * windowSeconds);
        delay.prepare (sr, windowSeconds + 0.05);
        phase = 0.0f;
    }
    void clear() { delay.clear(); }
    void setWindowSamples (float w) { windowSamples = clampf (w, 64.0f, (float) delay.size - 16.0f); }

    float process (float x, float ratio)
    {
        delay.write (x);
        const float p2 = phase < 0.5f ? phase + 0.5f : phase - 0.5f;
        const float g1 = 0.5f - 0.5f * std::cos (6.28318530718f * phase);
        const float g2 = 1.0f - g1;
        const float y = g1 * delay.read (4.0f + phase * windowSamples)
                      + g2 * delay.read (4.0f + p2 * windowSamples);
        phase += (1.0f - ratio) / windowSamples;
        phase -= std::floor (phase);
        return y;
    }
};

//==============================================================================
/** Freeverb-style algorithmic reverb: 8 damped combs + 4 allpasses
    per channel, stereo spread. Size/damping set per block. */
struct Freeverb
{
    struct Comb
    {
        std::vector<float> buf; int pos = 0; float lpState = 0.0f;
        void prepare (int len) { buf.assign ((size_t) len, 0.0f); pos = 0; lpState = 0.0f; }
        void clear() { std::fill (buf.begin(), buf.end(), 0.0f); lpState = 0.0f; }
        float process (float x, float feedback, float damp)
        {
            const float y = buf[(size_t) pos];
            lpState = y * (1.0f - damp) + lpState * damp;
            buf[(size_t) pos] = x + lpState * feedback;
            if (++pos >= (int) buf.size()) pos = 0;
            return y;
        }
    };
    struct Allpass
    {
        std::vector<float> buf; int pos = 0;
        void prepare (int len) { buf.assign ((size_t) len, 0.0f); pos = 0; }
        void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
        float process (float x, float gain = 0.5f)
        {
            const float buffered = buf[(size_t) pos];
            const float y = buffered - x;
            buf[(size_t) pos] = x + buffered * gain;
            if (++pos >= (int) buf.size()) pos = 0;
            return y;
        }
    };

    std::array<std::array<Comb, 8>, 2> combs;
    std::array<std::array<Allpass, 4>, 2> allpasses;
    float roomSize = 0.7f;  // 0..1 -> feedback 0.70..0.98
    float damping  = 0.4f;  // 0 bright .. 1 dark

    void prepare (double sr)
    {
        static constexpr int combTunings[8]    = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
        static constexpr int allpassTunings[4] = { 556, 441, 341, 225 };
        const double scale = sr / 44100.0;
        constexpr int stereoSpread = 23;
        for (int ch = 0; ch < 2; ++ch)
        {
            for (int i = 0; i < 8; ++i)
                combs[(size_t) ch][(size_t) i].prepare ((int) ((combTunings[i] + ch * stereoSpread) * scale) + 1);
            for (int i = 0; i < 4; ++i)
                allpasses[(size_t) ch][(size_t) i].prepare ((int) ((allpassTunings[i] + ch * stereoSpread) * scale) + 1);
        }
    }
    void clear()
    {
        for (auto& ch : combs) for (auto& c : ch) c.clear();
        for (auto& ch : allpasses) for (auto& a : ch) a.clear();
    }
    // Returns wet only.
    void process (float inL, float inR, float& outL, float& outR)
    {
        const float feedback = 0.70f + roomSize * 0.28f;
        const float damp = damping * 0.6f;
        const float input = (inL + inR) * 0.015f; // Freeverb input scaling
        float acc[2] = { 0.0f, 0.0f };
        for (int ch = 0; ch < 2; ++ch)
        {
            for (auto& c : combs[(size_t) ch]) acc[ch] += c.process (input, feedback, damp);
            for (auto& a : allpasses[(size_t) ch]) acc[ch] = a.process (acc[ch]);
        }
        outL = acc[0] * 2.2f;
        outR = acc[1] * 2.2f;
    }
};

//==============================================================================
/** Ping-pong loop capture (Roll / Helix): one buffer captures the
    current segment while the other loops the previous segment, with
    short edge fades at the loop point. Segment length changes take
    effect at the next segment boundary (hardware re-slice behaviour). */
struct RollLoop
{
    std::array<std::vector<float>, 2> buf;
    int maxLen = 0;
    int segLen = 4800;       // active segment length in samples
    int pendingSegLen = 4800;
    int pos = 0;             // position inside segment
    int playBuf = 0;         // buffer being played; other is capturing
    bool primed = false;     // a full segment has been captured
    bool frozen = false;     // hardware Roll/Helix: captured segment repeats
                             // unchanged (no continuous re-capture)

    void prepare (double sr, double maxSeconds)
    {
        maxLen = (int) std::ceil (sr * maxSeconds) + 4;
        for (auto& b : buf) b.assign ((size_t) maxLen, 0.0f);
        segLen = pendingSegLen = juce::jmin (4800, maxLen);
        pos = 0; playBuf = 0; primed = false;
    }
    void clear()
    {
        for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
        pos = 0; primed = false; frozen = false;
    }
    void setSegmentSamples (int len) { pendingSegLen = juce::jlimit (64, maxLen, len); }
    // Start a fresh capture (effect engaged, hardware ON-press moment).
    void restartCapture() { pos = 0; primed = false; frozen = false; segLen = pendingSegLen; }

    float process (float x)
    {
        const int capBuf = 1 - playBuf;
        if (! frozen)
            buf[(size_t) capBuf][(size_t) pos] = x;
        float y = primed ? buf[(size_t) playBuf][(size_t) pos] : 0.0f;
        // Edge fades (64 samples) to hide loop-point discontinuities.
        constexpr int fade = 64;
        if (pos < fade)            y *= (float) pos / (float) fade;
        else if (pos >= segLen - fade) y *= (float) (segLen - pos) / (float) fade;
        if (++pos >= segLen)
        {
            pos = 0;
            if (! frozen)
            {
                playBuf = capBuf;
                primed = true;
                // Beat change re-slices: a frozen loop keeps its captured
                // start and just changes the repeat length (hardware Roll).
                segLen = pendingSegLen;
            }
            else
                segLen = pendingSegLen;
        }
        return y;
    }
};

//==============================================================================
/** 2x-oversampled tanh drive (windowed-sinc halfband FIR up/down).
    Keeps saturation aliasing down without block-based oversampling;
    adds ~16 samples latency on the driven path only. */
struct OversampledShaper
{
    static constexpr int taps = 32;
    float fir[taps] = {};
    float upHist[taps] = {};    // history at 2x rate (input side)
    float downHist[taps] = {};  // history at 2x rate (output side)
    int upPos = 0, downPos = 0;

    void prepare()
    {
        // Windowed sinc, cutoff at fs/4 of the 2x rate (= original Nyquist/2... 
        // halfband for 2x), Blackman window, DC gain 2 for interpolation.
        const float fc = 0.25f; // cycles/sample at 2x rate
        float sum = 0.0f;
        for (int i = 0; i < taps; ++i)
        {
            const float n = (float) i - (taps - 1) * 0.5f;
            const float sinc = (std::abs (n) < 1.0e-6f) ? 2.0f * fc
                             : std::sin (6.28318530718f * fc * n) / (3.14159265359f * n);
            const float w = 0.42f - 0.5f * std::cos (6.28318530718f * i / (taps - 1))
                                  + 0.08f * std::cos (12.5663706144f * i / (taps - 1));
            fir[i] = sinc * w;
            sum += fir[i];
        }
        for (int i = 0; i < taps; ++i) fir[i] *= 2.0f / sum;
        reset();
    }
    void reset()
    {
        std::fill (std::begin (upHist), std::end (upHist), 0.0f);
        std::fill (std::begin (downHist), std::end (downHist), 0.0f);
        upPos = downPos = 0;
    }
    float firStep (float* hist, int& pos, float x)
    {
        hist[pos] = x;
        float acc = 0.0f;
        for (int i = 0; i < taps; ++i)
            acc += fir[i] * hist[(pos - i + taps * 2) % taps];
        pos = (pos + 1) % taps;
        return acc;
    }
    // driveGain >= 1; level-compensated tanh saturation.
    float process (float x, float driveGain)
    {
        const float comp = 1.0f / std::sqrt (driveGain);
        float out = 0.0f;
        for (int phase = 0; phase < 2; ++phase)
        {
            const float up = firStep (upHist, upPos, phase == 0 ? x : 0.0f);
            const float shaped = std::tanh (up * driveGain) * comp;
            const float down = firStep (downHist, downPos, shaped);
            if (phase == 0) out = down * 0.5f; // decimate: keep phase 0, undo interp gain
        }
        return out;
    }
};

/** Fast white-noise generator (xorshift32), audio-thread safe. */
struct NoiseGen
{
    uint32_t state = 0x9E3779B9u;
    float next()
    {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        return (float) (state >> 8) * (1.0f / 8388608.0f) - 1.0f;
    }
};

} // namespace djdd::dsp

//==============================================================================
class DjddRmxFxProcessor : public DjddProcessor
{
public:
    DjddRmxFxProcessor();
    ~DjddRmxFxProcessor() override = default;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    static ParameterLayout createParameterLayout();

protected:
    void prepareAudio (double sampleRate, int samplesPerBlock) override;
    void processAudio (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;

private:
    enum SceneFx
    {
        sceneBpfEcho = 0, sceneEcho, sceneNoise, sceneSpiralUp, sceneReverbUp,
        sceneHpfEcho, sceneLpfEcho, sceneCrushEcho, sceneSpiralDown, sceneReverbDown
    };
    enum IsolateMode { isoNone = 0, isoIsolator, isoCutAdd, isoTransRoll, isoGateDrive };

    std::atomic<float>* pSceneFx = nullptr;
    std::atomic<float>* pScene   = nullptr;
    std::atomic<float>* pSub1    = nullptr;
    std::atomic<float>* pSub2    = nullptr;
    std::atomic<float>* pBeat    = nullptr;
    std::atomic<float>* pIsoMode = nullptr;
    std::atomic<float>* pIsoLow  = nullptr;
    std::atomic<float>* pIsoMid  = nullptr;
    std::atomic<float>* pIsoHi   = nullptr;
    std::atomic<float>* pInput   = nullptr;
    std::atomic<float>* pOutput  = nullptr;

    juce::SmoothedValue<float> sceneSmooth, sub1Smooth, sub2Smooth;
    juce::SmoothedValue<float> isoSmooth[3];      // -1..+1 per band
    juce::SmoothedValue<float> inputSmooth, outputSmooth;
    juce::SmoothedValue<float> echoSamplesSmooth;

    // Scene FX state
    std::array<djdd::dsp::DelayLine, 2> echoDelay;          // up to 16 s
    std::array<djdd::dsp::Svf, 2> fbFilter;                 // BPF/HPF/LPF in loop
    std::array<djdd::dsp::OnePole, 2> fbDamp;               // Echo damping (Sub 2)
    std::array<djdd::dsp::PitchShifter, 2> spiralPitch;     // Spiral Up/Down in loop
    djdd::dsp::Freeverb reverb;                             // Reverb Up/Down
    std::array<djdd::dsp::Svf, 2> wetFilter;                // reverb wet HP/LP, noise BP
    std::array<djdd::dsp::NoiseGen, 2> noise;
    float crushHold[2] = { 0.0f, 0.0f };
    float crushPhase[2] = { 0.0f, 0.0f };

    // Isolate FX state
    std::array<djdd::dsp::Crossover3, 2> crossover;         // 200 Hz / 2 kHz
    std::array<std::array<djdd::dsp::DelayLine, 3>, 2> addDelay;   // Cut/Add, per band
    std::array<std::array<djdd::dsp::RollLoop, 3>, 2> rollLoop;    // Trans/Roll, per band
    std::array<std::array<djdd::dsp::OversampledShaper, 3>, 2> shaper; // Gate/Drive
    float gateEnv[2][3] = {};        // noise-gate envelopes per band
    float gateGainState[2][3] = { { 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } };
    float transGateGain[3] = { 1.0f, 1.0f, 1.0f }; // per-band Trans gate
    std::array<std::array<djdd::dsp::Svf, 3>, 2> cutFilter; // Cut/Add CUT side
    bool rollEngaged[3] = { false, false, false };   // Trans/Roll capture edge

    float lfoPhase = 0.0f;           // Trans gate phase, tempo synced
    float modPhase = 0.0f;           // Sub 2 modulation LFO phase
    int lastSceneFx = -1;
    int lastIsoMode = -1;
    bool wasPlaying = false;

    void clearSceneState();
    void clearIsolateState();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddRmxFxProcessor)
};
