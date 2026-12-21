#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace djdd::dsp;

namespace
{
    // Beat divisions as fractions of one beat. The hardware has no
    // beat buttons: Sub 1 sets echo delay time as a beat multiple.
    // This param takes that role; 1/2 and 3/4 (missing in the M4L
    // list) are included as they are core DJM/RMX echo times.
    // NOTE: indices >= 1/1 shift vs earlier builds.
    constexpr float beatValues[10] = { 1.0f/16, 1.0f/8, 1.0f/4, 1.0f/2, 3.0f/4,
                                       1.0f, 2.0f, 4.0f, 8.0f, 16.0f };

    // QoL safety ceiling only: transparent at/below unity (Scene
    // fully CCW + Isolate centre passes dry bit-transparent),
    // asymptotes to +/-1.5 above it.
    float softCeiling (float x)
    {
        const float a = std::abs (x);
        if (a <= 1.0f) return x;
        return std::copysign (1.0f + 0.5f * std::tanh ((a - 1.0f) / 0.5f), x);
    }
}

DjddRmxFxProcessor::ParameterLayout DjddRmxFxProcessor::createParameterLayout()
{
    using namespace juce;
    ParameterLayout layout;
    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { "sceneFx", 1 }, "Scene FX",
        StringArray { "BPF Echo", "Echo", "Noise", "Spiral Up", "Reverb Up",
                      "HPF Echo", "LPF Echo", "Crush Echo", "Spiral Down", "Reverb Down" }, 1)); // default Echo
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "scene", 1 }, "Scene",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "sub1", 1 }, "Sub 1",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "sub2", 1 }, "Sub 2",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f));
    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { "beat", 1 }, "Beat",
        StringArray { "1/16", "1/8", "1/4", "1/2", "3/4", "1/1", "2/1", "4/1", "8/1", "16/1" }, 5)); // default 1/1
    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { "isolateMode", 1 }, "Isolate Mode",
        StringArray { "None", "Isolator", "Cut/Add", "Trans/Roll", "Gate/Drive" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "isoLow", 1 }, "Isolate Low",
        NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "isoMid", 1 }, "Isolate Mid",
        NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "isoHi", 1 }, "Isolate Hi",
        NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "input", 1 }, "Input",
        NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "output", 1 }, "Output",
        NormalisableRange<float> (-60.0f, 6.0f, 0.1f), 0.0f));
    return layout;
}

DjddRmxFxProcessor::DjddRmxFxProcessor()
    : DjddProcessor (BusesProperties()
                         .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                         .withOutput ("Output", juce::AudioChannelSet::stereo(), true),
                     createParameterLayout(),
                     "36keBkowFwe4Sb3Z6I6XYw==", "RMX FX", "DJDD-DEMO-RMXFX-3M8T")
{
    pSceneFx = apvts.getRawParameterValue ("sceneFx");
    pScene   = apvts.getRawParameterValue ("scene");
    pSub1    = apvts.getRawParameterValue ("sub1");
    pSub2    = apvts.getRawParameterValue ("sub2");
    pBeat    = apvts.getRawParameterValue ("beat");
    pIsoMode = apvts.getRawParameterValue ("isolateMode");
    pIsoLow  = apvts.getRawParameterValue ("isoLow");
    pIsoMid  = apvts.getRawParameterValue ("isoMid");
    pIsoHi   = apvts.getRawParameterValue ("isoHi");
    pInput   = apvts.getRawParameterValue ("input");
    pOutput  = apvts.getRawParameterValue ("output");
}

juce::AudioProcessorEditor* DjddRmxFxProcessor::createEditor()
{
    return new DjddRmxFxEditor (*this);
}

void DjddRmxFxProcessor::prepareAudio (double sampleRate, int /*samplesPerBlock*/)
{
    for (auto& d : echoDelay) d.prepare (sampleRate, 16.1);
    for (auto& f : fbFilter) f.prepare (sampleRate);
    for (auto& d : fbDamp) d.reset();
    for (auto& p : spiralPitch) p.prepare (sampleRate, 0.045f);
    reverb.prepare (sampleRate);
    for (auto& f : wetFilter) f.prepare (sampleRate);
    noise[0].state = 0x2545F491u;
    noise[1].state = 0x9E3779B9u;
    crushHold[0] = crushHold[1] = 0.0f;
    crushPhase[0] = crushPhase[1] = 0.0f;

    for (auto& c : crossover) c.prepare (sampleRate, 200.0f, 2000.0f);
    for (auto& ch : addDelay) for (auto& d : ch) d.prepare (sampleRate, 1.0);
    for (auto& ch : rollLoop) for (auto& r : ch) r.prepare (sampleRate, 4.0);
    for (auto& ch : shaper) for (auto& s : ch) s.prepare();
    for (auto& ch : gateEnv) for (auto& e : ch) e = 0.0f;
    for (auto& ch : gateGainState) for (auto& g : ch) g = 1.0f;
    for (auto& ch : cutFilter) for (auto& f : ch) f.prepare (sampleRate);
    for (auto& g : transGateGain) g = 1.0f;
    for (auto& e : rollEngaged) e = false;
    lfoPhase = 0.0f;
    modPhase = 0.0f;
    lastSceneFx = -1;
    lastIsoMode = -1;

    sceneSmooth.reset (sampleRate, 0.03);
    sub1Smooth.reset (sampleRate, 0.03);
    sub2Smooth.reset (sampleRate, 0.03);
    for (auto& s : isoSmooth) s.reset (sampleRate, 0.02);
    inputSmooth.reset (sampleRate, 0.03);
    outputSmooth.reset (sampleRate, 0.03);
    echoSamplesSmooth.reset (sampleRate, 0.05);

    sceneSmooth.setCurrentAndTargetValue (pScene->load() * 0.01f);
    sub1Smooth.setCurrentAndTargetValue (pSub1->load() * 0.01f);
    sub2Smooth.setCurrentAndTargetValue (pSub2->load() * 0.01f);
    isoSmooth[0].setCurrentAndTargetValue (pIsoLow->load() * 0.01f);
    isoSmooth[1].setCurrentAndTargetValue (pIsoMid->load() * 0.01f);
    isoSmooth[2].setCurrentAndTargetValue (pIsoHi->load() * 0.01f);
    inputSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pInput->load()));
    outputSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOutput->load(), -60.0f));
    // Initial echo time from the actual Beat param (120 BPM assumed
    // until the host reports one), not a hardcoded 1/1.
    const int beatIdx = juce::jlimit (0, 9, (int) std::round (pBeat->load()));
    echoSamplesSmooth.setCurrentAndTargetValue (
        (float) (sampleRate * 0.5 * (double) beatValues[beatIdx]));
}

void DjddRmxFxProcessor::clearSceneState()
{
    for (auto& d : echoDelay) d.clear();
    for (auto& f : fbFilter) f.reset();
    for (auto& d : fbDamp) d.reset();
    for (auto& p : spiralPitch) p.clear();
    reverb.clear();
    for (auto& f : wetFilter) f.reset();
}

void DjddRmxFxProcessor::clearIsolateState()
{
    for (auto& ch : addDelay) for (auto& d : ch) d.clear();
    for (auto& ch : rollLoop) for (auto& r : ch) r.clear();
    for (auto& ch : shaper) for (auto& s : ch) s.reset();
    for (auto& ch : gateEnv) for (auto& e : ch) e = 0.0f;
    for (auto& ch : gateGainState) for (auto& g : ch) g = 1.0f;
    for (auto& ch : cutFilter) for (auto& f : ch) f.reset();
    for (auto& e : rollEngaged) e = false;
}

void DjddRmxFxProcessor::processAudio (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, buffer.getNumChannels());
    if (numChannels == 0 || numSamples == 0) return;
    const double sr = currentSampleRate > 0.0 ? currentSampleRate : 48000.0;

    const int sceneFx = juce::jlimit (0, 9, (int) std::round (pSceneFx->load()));
    const int isoMode = juce::jlimit (0, 4, (int) std::round (pIsoMode->load()));
    const int beatIdx = juce::jlimit (0, 9, (int) std::round (pBeat->load()));
    if (sceneFx != lastSceneFx) { clearSceneState(); lastSceneFx = sceneFx; }
    if (isoMode != lastIsoMode) { clearIsolateState(); lastIsoMode = isoMode; }

    double bpm = hostBpm();
    if (! (bpm > 20.0 && bpm < 400.0)) bpm = 120.0;
    const double beatSeconds = 60.0 / bpm;
    const double periodSeconds = juce::jlimit (0.005, 16.0,
                                               beatSeconds * (double) beatValues[beatIdx]);
    echoSamplesSmooth.setTargetValue ((float) (periodSeconds * sr));

    // Phase-lock Trans/modulation to the DAW grid via host PPQ
    // (was free-running from transport start, drifting off-grid
    // after seeks/loops).
    const bool playing = hostIsPlaying();
    const double ppq = hostPpq();
    if (playing && ppq >= 0.0)
    {
        lfoPhase = (float) (ppq - std::floor (ppq));
        modPhase = lfoPhase;
    }
    else if (playing && ! wasPlaying)
        lfoPhase = modPhase = 0.0f;
    wasPlaying = playing;

    sceneSmooth.setTargetValue (pScene->load() * 0.01f);
    sub1Smooth.setTargetValue (pSub1->load() * 0.01f);
    sub2Smooth.setTargetValue (pSub2->load() * 0.01f);
    isoSmooth[0].setTargetValue (pIsoLow->load() * 0.01f);
    isoSmooth[1].setTargetValue (pIsoMid->load() * 0.01f);
    isoSmooth[2].setTargetValue (pIsoHi->load() * 0.01f);
    inputSmooth.setTargetValue (juce::Decibels::decibelsToGain (pInput->load()));
    outputSmooth.setTargetValue (juce::Decibels::decibelsToGain (pOutput->load(), -60.0f));

    // Per-block constants from target values (audible gains use smoothed).
    const float sceneT = pScene->load() * 0.01f;
    const float sub1T = pSub1->load() * 0.01f;
    const float sub2T = pSub2->load() * 0.01f;

    const bool isReverb = (sceneFx == sceneReverbUp || sceneFx == sceneReverbDown);
    if (isReverb)
    {
        // Scene AND Sub 1 both set "degree of reverb effect" (manual);
        // combine them for tail length, wet level in the case below.
        const float degree = clampf (sceneT * (0.4f + 0.6f * sub1T), 0.0f, 1.0f);
        reverb.roomSize = clampf (0.30f + 0.68f * degree, 0.1f, 0.98f);
        reverb.damping = (sceneFx == sceneReverbUp) ? 0.25f : 0.70f;
    }
    // Plain Echo Sub 2 = feedback filter cutoff (manual).
    for (auto& d : fbDamp)
        d.setCutoff (sr, expMap (800.0f, 12000.0f, sub2T));
    // Cut/Add ADD delay is 1/8 beat (manual). Trans/Roll cycle is set
    // by knob position in zones (1/1, 1/2, 1/4, 1/8 beat).
    const float addDelaySamples = (float) (beatSeconds * 0.125 * sr);
    auto cycleBeats = [] (float k) {
        const float a = std::abs (k);
        return a < 0.25f ? 1.0f : a < 0.5f ? 0.5f : a < 0.75f ? 0.25f : 0.125f;
    };
    const float isoTarget[3] = { pIsoLow->load() * 0.01f,
                                 pIsoMid->load() * 0.01f,
                                 pIsoHi->load() * 0.01f };
    for (int b = 0; b < 3; ++b)
    {
        const int seg = (int) (juce::jlimit (0.01, 4.0, beatSeconds * cycleBeats (isoTarget[b])) * sr);
        for (auto& ch : rollLoop) ch[(size_t) b].setSegmentSamples (seg);
        // Roll records from the moment the knob is turned CW.
        const bool engaged = isoMode == isoTransRoll && isoTarget[b] > 0.02f;
        if (engaged && ! rollEngaged[b])
            for (auto& ch : rollLoop) ch[(size_t) b].restartCapture();
        rollEngaged[b] = engaged;
    }
    const float transInc = (float) (1.0 / beatSeconds / sr); // phase per beat
    const float modInc = transInc; // Sub 2 modulation: 1 cycle per beat
    const float gateEdgeCoeff = std::exp (-1.0f / (0.002f * (float) sr));
    const float envAttack  = std::exp (-1.0f / (0.001f * (float) sr));
    const float envRelease = std::exp (-1.0f / (0.120f * (float) sr));

    float* data[2] = { buffer.getWritePointer (0),
                       numChannels > 1 ? buffer.getWritePointer (1) : buffer.getWritePointer (0) };

    for (int n = 0; n < numSamples; ++n)
    {
        const float scene = sceneSmooth.getNextValue();
        const float sub1 = sub1Smooth.getNextValue();
        const float sub2 = sub2Smooth.getNextValue();
        const float isoK[3] = { isoSmooth[0].getNextValue(),
                                isoSmooth[1].getNextValue(),
                                isoSmooth[2].getNextValue() };
        const float inGain = inputSmooth.getNextValue();
        const float outGain = outputSmooth.getNextValue();
        const float echoSamples = echoSamplesSmooth.getNextValue();

        float in[2] = { data[0][n] * inGain,
                        data[juce::jmin (1, numChannels - 1)][n] * inGain };
        float sceneOut[2] = { in[0], in[1] };

        //================ Scene FX ================
        // Manual control laws: Scene = cutoff / balance / delay time /
        // degree per effect (fully CCW = original only); Beat param =
        // Sub 1 echo delay time; Sub 1 reassigned to feedback trim
        // (Noise: volume, Reverb: degree); Sub 2 = modulation /
        // filter cutoff / pitch amount / reverb HP-LP cutoff.
        // The Scene path always runs: at fully CCW every wet gain
        // below is 0 and every dry gain is 1 (original only, manual
        // law), while echo/reverb tails decay in the background
        // instead of freezing and resurrecting stale audio when the
        // knob is turned up again. Echo balance endpoint: dry is
        // ducked but not killed at full CW -- dry-kill on hardware
        // is the separate RELEASE FX lever, not the Scene knob.
        {
            const float engage = smoothstep (0.0f, 0.04f, scene);
            const float modLfo = std::sin (6.28318530718f * modPhase); // -1..+1
            if (! isReverb)
            {
                // Feedback fixed-ish by algorithm, Sub 1 trims it
                // (except Noise, where Sub 1 is noise volume).
                float fb = 0.35f + 0.45f * sub1;                    // cap 0.80
                if (sceneFx == sceneNoise) fb = 0.55f;
                if (sceneFx == sceneSpiralUp || sceneFx == sceneSpiralDown)
                    fb = clampf ((0.30f + 0.50f * scene) * (0.5f + 0.5f * sub1), 0.0f, 0.85f);

                // Sub 2 pitch amount for Spiral (manual), 0..+4 st/repeat.
                const float spiralSemis = ((sceneFx == sceneSpiralDown) ? -1.0f : 1.0f)
                                          * lerpf (0.0f, 4.0f, sub2);
                const float spiralRatio = std::pow (2.0f, spiralSemis / 12.0f);
                // Sub 2 modulation depth (octaves of cutoff wobble).
                const float modOct = sub2 * 1.5f * modLfo;
                const float modMul = std::pow (2.0f, modOct);

                for (int ch = 0; ch < 2; ++ch)
                {
                    float source = in[ch];   // what enters the echo
                    float dry = in[ch];      // dry path (may be filtered)
                    float wetGain = 0.85f * engage;
                    float dryGain = 1.0f;

                    switch (sceneFx)
                    {
                        case sceneBpfEcho:
                        {
                            // Scene = BP cutoff; BP'd input superimposed
                            // on original, then through echo (manual).
                            const float fc = expMap (150.0f, 6000.0f, scene) * modMul;
                            fbFilter[(size_t) ch].set (fc, 1.4f);
                            const float bp = fbFilter[(size_t) ch].process (in[ch]).bp;
                            source = in[ch] + bp * 1.6f * engage;
                            break;
                        }
                        case sceneHpfEcho:
                        {
                            // Scene = HP cutoff rising: track thins,
                            // repeats are the thinned sound.
                            const float fc = expMap (40.0f, 4000.0f, scene) * modMul;
                            fbFilter[(size_t) ch].set (fc, 0.7071f);
                            const float hp = fbFilter[(size_t) ch].process (in[ch]).hp;
                            source = hp;
                            dry = lerpf (in[ch], hp, engage);
                            break;
                        }
                        case sceneLpfEcho:
                        {
                            // Scene = LP cutoff falling (break-down):
                            // track darkens into its repeats.
                            const float fc = expMap (16000.0f, 300.0f, scene) * modMul;
                            fbFilter[(size_t) ch].set (fc, 0.7071f);
                            const float lp = fbFilter[(size_t) ch].process (in[ch]).lp;
                            source = lp;
                            dry = lerpf (in[ch], lp, engage);
                            break;
                        }
                        case sceneCrushEcho:
                        {
                            // Scene = degree of crush; crushed sound
                            // through filter + echo (manual). Sub 2
                            // modulation wobbles the post-crush LP.
                            const float bits = lerpf (16.0f, 4.0f, scene);
                            const float levels = std::pow (2.0f, bits - 1.0f);
                            const float rateDivide = expMap (1.0f, 16.0f, scene);
                            crushPhase[ch] += 1.0f;
                            if (crushPhase[ch] >= rateDivide)
                            {
                                crushPhase[ch] = 0.0f;
                                crushHold[ch] = in[ch];
                            }
                            float crushed = std::round (crushHold[ch] * levels) / levels;
                            wetFilter[(size_t) ch].set (expMap (12000.0f, 2500.0f, scene) * modMul, 0.7071f);
                            crushed = wetFilter[(size_t) ch].process (crushed).lp;
                            source = crushed;
                            dry = lerpf (in[ch], crushed, engage * (0.3f + 0.7f * scene));
                            break;
                        }
                        case sceneNoise:
                        {
                            // Scene = noise filter cutoff, Sub 1 = noise
                            // volume, Sub 2 = modulation on the noise.
                            const float fc = expMap (200.0f, 7000.0f, scene) * modMul;
                            wetFilter[(size_t) ch].set (fc, 1.6f);
                            source = wetFilter[(size_t) ch].process (noise[(size_t) ch].next()).bp
                                     * 0.30f * sub1;
                            wetGain = engage; // noise + its echo added over dry
                            break;
                        }
                        case sceneEcho:
                        {
                            // Scene = original/echo balance (manual).
                            wetGain = scene;
                            dryGain = 1.0f - 0.35f * scene * scene;
                            break;
                        }
                        case sceneSpiralUp:
                        case sceneSpiralDown:
                        {
                            // Scene = spiral delay time / degree: wet
                            // and feedback build as you turn.
                            wetGain = (0.25f + 0.75f * scene) * engage;
                            dryGain = 1.0f - 0.5f * scene;
                            break;
                        }
                        default: break;
                    }

                    const float tap = echoDelay[(size_t) ch].read (echoSamples);
                    float processed = tap;
                    if (sceneFx == sceneSpiralUp || sceneFx == sceneSpiralDown)
                        processed = spiralPitch[(size_t) ch].process (tap, spiralRatio);
                    else if (sceneFx == sceneEcho || sceneFx == sceneNoise)
                        processed = fbDamp[(size_t) ch].process (tap);
                    // Filter/crush character is on the source (above),
                    // so repeats compound it via the feedback tap.

                    echoDelay[(size_t) ch].write (source + softClip (processed * fb * 1.2f) / 1.2f);
                    const float wet = (sceneFx == sceneNoise) ? source + processed * 0.85f
                                                              : processed;
                    sceneOut[ch] = dry * dryGain + wet * wetGain;
                }
            }
            else // Reverb Up / Down: Scene + Sub 1 = degree
            {
                float rl, rr;
                reverb.process (in[0], in[1], rl, rr);
                float wet[2] = { rl, rr };
                const float degree = clampf (scene * (0.4f + 0.6f * sub1), 0.0f, 1.0f);
                for (int ch = 0; ch < 2; ++ch)
                {
                    if (sceneFx == sceneReverbUp)
                    {
                        // Sub 2: wet highpass cutoff.
                        wetFilter[(size_t) ch].set (expMap (40.0f, 2500.0f, sub2), 0.7071f);
                        wet[ch] = wetFilter[(size_t) ch].process (wet[ch]).hp;
                    }
                    else
                    {
                        // Sub 2: wet lowpass cutoff.
                        wetFilter[(size_t) ch].set (expMap (12000.0f, 700.0f, sub2), 0.7071f);
                        wet[ch] = wetFilter[(size_t) ch].process (wet[ch]).lp;
                    }
                    sceneOut[ch] = in[ch] * (1.0f - 0.45f * degree)
                                 + wet[ch] * degree * engage;
                }
            }
        }

        //================ Isolate FX ================
        float out[2] = { sceneOut[0], sceneOut[1] };
        const bool isoNeutral = std::abs (isoK[0]) < 0.001f
                             && std::abs (isoK[1]) < 0.001f
                             && std::abs (isoK[2]) < 0.001f;
        if (isoMode != isoNone && ! isoNeutral)
        {
            out[0] = out[1] = 0.0f;
            for (int ch = 0; ch < 2; ++ch)
            {
                float band[3];
                crossover[(size_t) ch].process (sceneOut[ch], band[0], band[1], band[2]);
                for (int b = 0; b < 3; ++b)
                {
                    const float k = isoK[b];
                    float y = band[b];
                    switch (isoMode)
                    {
                        case isoIsolator:
                        {
                            // Full CCW kills the band, centre unity,
                            // full CW +6 dB, dB-law taper both sides.
                            const float gain = k < 0.0f
                                ? (1.0f + k) * (1.0f + k)
                                : std::pow (10.0f, (6.0f * k) / 20.0f);
                            y = band[b] * gain;
                            break;
                        }
                        case isoCutAdd:
                        {
                            addDelay[(size_t) ch][(size_t) b].write (band[b]);
                            if (k < 0.0f)
                            {
                                // CUT (manual): LOW = detected bass-drum
                                // level (low band approx), MID = HPF on
                                // non-kick material, HI = LPF on it.
                                if (b == 0)
                                    y = band[b] * (1.0f + k) * (1.0f + k);
                                else if (b == 1)
                                {
                                    cutFilter[(size_t) ch][1].set (expMap (120.0f, 2500.0f, -k), 0.7071f);
                                    y = cutFilter[(size_t) ch][1].process (band[b]).hp;
                                }
                                else
                                {
                                    cutFilter[(size_t) ch][2].set (expMap (9000.0f, 900.0f, -k), 0.7071f);
                                    y = cutFilter[(size_t) ch][2].process (band[b]).lp;
                                }
                            }
                            else
                                // ADD: 1/8-beat delay sound, level per band.
                                y = band[b] + k * addDelay[(size_t) ch][(size_t) b].read (addDelaySamples);
                            break;
                        }
                        case isoTransRoll:
                        {
                            if (k < 0.0f)
                            {
                                // TRANS: cut cycle set by knob position
                                // (zones 1/1..1/8 beat) and the knob
                                // adjusts the *amount* cut (manual):
                                // second-half gain falls with |k|,
                                // reaching full cut only at full CCW,
                                // so centre stays original (continuous
                                // law, no full-silence jump on a nudge).
                                // Per-band gate state, shared beat phase.
                                const float mult = 1.0f / cycleBeats (k);
                                const float phase = std::fmod (lfoPhase * mult, 1.0f);
                                const float target = phase < 0.5f ? 1.0f
                                                                  : 1.0f + k; // k<0
                                if (ch == 0)
                                    transGateGain[b] = target + gateEdgeCoeff * (transGateGain[b] - target);
                                y = band[b] * transGateGain[b];
                            }
                            else if (k > 0.02f)
                            {
                                // ROLL: recorded from knob turn, repeats
                                // at the cycle set by knob position.
                                auto& loop = rollLoop[(size_t) ch][(size_t) b];
                                if (loop.primed) loop.frozen = true;
                                const bool wasPrimed = loop.primed;
                                const float rolled = loop.process (band[b]);
                                y = wasPrimed ? rolled : band[b];
                            }
                            break;
                        }
                        case isoGateDrive:
                        {
                            if (k < 0.0f)
                            {
                                // Noise gate: threshold rises as you turn CCW.
                                const float threshold = juce::Decibels::decibelsToGain (
                                    lerpf (-50.0f, -6.0f, -k));
                                float& env = gateEnv[ch][b];
                                const float level = std::abs (band[b]);
                                const float coeff = level > env ? envAttack : envRelease;
                                env = level + coeff * (env - level);
                                const float target = env > threshold ? 1.0f : 0.02f;
                                float& g = gateGainState[ch][b];
                                const float gCoeff = target > g ? envAttack : envRelease;
                                g = target + gCoeff * (g - target);
                                y = band[b] * g;
                            }
                            else if (k > 0.0005f)
                            {
                                // Drive amount per band (manual).
                                const float drive = expMap (1.0f, 24.0f, k);
                                const float driven = shaper[(size_t) ch][(size_t) b].process (band[b], drive);
                                y = lerpf (band[b], driven, juce::jmin (1.0f, k * 2.0f));
                            }
                            break;
                        }
                        default: break;
                    }
                    out[ch] += y;
                }
            }
        }

        for (int ch = 0; ch < numChannels; ++ch)
            data[ch][n] = softCeiling (out[ch]) * outGain;

        lfoPhase += transInc;
        if (lfoPhase >= 1.0f) lfoPhase -= 1.0f;
        modPhase += modInc;
        if (modPhase >= 1.0f) modPhase -= 1.0f;
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DjddRmxFxProcessor();
}
