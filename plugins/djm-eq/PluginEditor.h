#pragma once

#include "PluginProcessor.h"
#include "../../shared/DjddComponents.h"

#include <atomic>
#include <memory>

//==============================================================================
// DJM EQ editor: a tall, narrow DJM-style channel strip, after Bobby's
// reference image -- near-black panel, white printed labels, EQ/ISO
// switch top-left, HI / MID / LOW knobs stacked vertically, each with
// "-26" (EQ) or "-inf" (ISO) bottom-left and "+6" bottom-right, exactly
// like Pioneer DJM hardware. Everything is drawn in code; no assets.
//
// Parameters (see PluginProcessor.cpp): "hi" / "mid" / "low" are
// -100..+100 % with 0 (centre) flat; "curve" is an AudioParameterChoice
// { "EQ", "ISO" }. The dB readout mirrors the processor's knob mapping:
// +6 dB boost either way, -26 dB cut in EQ, square-law to a full kill
// in ISO.

namespace djdd_djm_eq_editor
{

/** Pioneer-style knob rendering for the band sliders: silver outer ring,
    flat black body, dark cap, thick white pointer line. */
class PioneerKnobLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle,
                           float rotaryEndAngle, juce::Slider& slider) override;
};

/**
    One EQ band: printed band label above the knob, tick ring with a
    centre detent marker around it, "-26"/"-inf" bottom-left and "+6"
    bottom-right, and a small dB readout centred under the knob.
    Vertical drag, Shift for fine drag (JUCE slider behaviour),
    double-click resets to centre flat.
*/
class BandKnob final : public juce::Component
{
public:
    BandKnob (juce::AudioProcessorValueTreeState& apvts,
              const juce::String& paramId,
              const juce::String& bandName);
    ~BandKnob() override;

    /** Switches the cut-side print between "-26" (EQ) and "-inf" (ISO)
        and re-maps the dB readout to match. */
    void setIso (bool shouldBeIso);

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    juce::String readoutText() const;

    juce::String name;
    bool iso = false;

    PioneerKnobLookAndFeel lookAndFeel;
    juce::Slider slider;
    std::unique_ptr<juce::SliderParameterAttachment> attachment;

    juce::Rectangle<int> knobBounds;
    juce::Rectangle<int> labelBounds;
    juce::Rectangle<int> scaleBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BandKnob)
};

/**
    Hardware-style EQ/ISO lever switch for the "curve" choice parameter:
    EQ printed above, ISO below, lever up for EQ and down for ISO,
    bound with a ButtonParameterAttachment (choice index 0/1 maps to
    toggle off/on).
*/
class CurveSwitch final : public juce::ToggleButton
{
public:
    explicit CurveSwitch (juce::AudioProcessorValueTreeState& apvts);

    void paintButton (juce::Graphics& g, bool shouldDrawButtonAsHighlighted,
                      bool shouldDrawButtonAsDown) override;

private:
    std::unique_ptr<juce::ButtonParameterAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CurveSwitch)
};

} // namespace djdd_djm_eq_editor

//==============================================================================
class DjddDjmEqEditor final : public DjddEditorBase,
                              private juce::AudioProcessorValueTreeState::Listener,
                              private juce::AsyncUpdater
{
public:
    explicit DjddDjmEqEditor (DjddDjmEqProcessor& processor);
    ~DjddDjmEqEditor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void parameterChanged (const juce::String& parameterID, float newValue) override;
    void handleAsyncUpdate() override;
    void refreshCurveMode();

    DjddDjmEqProcessor& eqProcessor;
    std::atomic<float>* curveValue = nullptr; // 0 = EQ, 1 = ISO

    djdd_djm_eq_editor::BandKnob hiKnob, midKnob, lowKnob;
    djdd_djm_eq_editor::CurveSwitch curveSwitch;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddDjmEqEditor)
};
