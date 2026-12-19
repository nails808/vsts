#pragma once

#include "PluginProcessor.h"
#include "../../shared/DjddComponents.h"

#include <atomic>
#include <memory>

//==============================================================================
// XONE FX editor: the Xone:92 VCF filter section drawn in code --
// flat silver panel with a dark charcoal filter inset, a big FREQ
// knob beside a smaller RES knob, and flat HPF / BPF / LPF push
// buttons underneath that light red when engaged (they combine, as
// on the hardware; none on = dry). A FILTER lamp in the caption
// lights whenever any response is engaged.
//
// Parameters (see PluginProcessor.cpp): "freq" 0..100 % (log sweep
// 30 Hz..20 kHz, default 50), "res" 0..100 % (Q ~0.7 rising to
// ~22, default 0), "hpf" / "bpf" / "lpf" bools (default off).
// Readouts mirror those mappings.

namespace djdd_xone_fx_editor
{

/** Xone filter flat knob: dark circle, coloured cap (red for
    FREQ, amber for RES), white pointer, value arc. */
class FilterKnobLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    explicit FilterKnobLookAndFeel (juce::Colour capColourIn)
        : capColour (capColourIn) {}

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle,
                           float rotaryEndAngle, juce::Slider& slider) override;

private:
    juce::Colour capColour;
};

/**
    One filter knob: printed label above, tick ring around it,
    scale print and a live readout pill below. Vertical drag,
    Shift for fine drag, double-click resets to the parameter
    default (FREQ centre, RES minimum).
*/
class FilterKnob final : public juce::Component
{
public:
    enum class Kind { frequency, resonance };

    FilterKnob (juce::AudioProcessorValueTreeState& apvts,
                const juce::String& paramId,
                const juce::String& label,
                const juce::String& leftPrint,
                const juce::String& rightPrint,
                juce::Colour capColour,
                Kind kindIn,
                float knobFractionIn);
    ~FilterKnob() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    juce::String readoutText() const;

    juce::String name;
    juce::String leftText;
    juce::String rightText;
    Kind kind;
    float knobFraction = 0.8f;

    FilterKnobLookAndFeel lookAndFeel;
    juce::Slider slider;
    std::unique_ptr<juce::SliderParameterAttachment> attachment;

    juce::Rectangle<int> knobBounds;
    juce::Rectangle<int> labelBounds;
    juce::Rectangle<int> scaleBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FilterKnob)
};

/**
    Flat illuminated HPF / BPF / LPF push button with a printed
    response-curve glyph and a red LED. Bound to its bool parameter
    with a ButtonParameterAttachment; each toggles independently,
    so responses combine exactly like the hardware.
*/
class ResponseButton final : public juce::ToggleButton
{
public:
    enum class Response { highPass, bandPass, lowPass };

    ResponseButton (juce::AudioProcessorValueTreeState& apvts,
                    const juce::String& paramId,
                    const juce::String& label,
                    Response responseIn);

    void paintButton (juce::Graphics& g, bool shouldDrawButtonAsHighlighted,
                      bool shouldDrawButtonAsDown) override;

private:
    Response response;
    std::unique_ptr<juce::ButtonParameterAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ResponseButton)
};

} // namespace djdd_xone_fx_editor

//==============================================================================
class DjddXoneFxEditor final : public DjddEditorBase,
                               private juce::AudioProcessorValueTreeState::Listener,
                               private juce::AsyncUpdater
{
public:
    explicit DjddXoneFxEditor (DjddXoneFxProcessor& processor);
    ~DjddXoneFxEditor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void parameterChanged (const juce::String& parameterID, float newValue) override;
    void handleAsyncUpdate() override;
    bool anyResponseOn() const;

    DjddXoneFxProcessor& fxProcessor;
    std::atomic<float>* hpfValue = nullptr;
    std::atomic<float>* bpfValue = nullptr;
    std::atomic<float>* lpfValue = nullptr;

    djdd_xone_fx_editor::FilterKnob freqKnob, resKnob;
    djdd_xone_fx_editor::ResponseButton hpfButton, bpfButton, lpfButton;

    juce::Rectangle<int> captionBounds;
    juce::Rectangle<int> insetBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddXoneFxEditor)
};
