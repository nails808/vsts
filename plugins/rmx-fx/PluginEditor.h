#pragma once

#include "PluginProcessor.h"
#include "../../shared/DjddComponents.h"

#include <array>
#include <functional>
#include <memory>

//==============================================================================
// RMX FX editor: a Pioneer RMX-1000 Remix Station panel, drawn entirely
// in code -- flat dark panel, printed white labels, blue backlit
// SCENE FX section (left), red-accented ISOLATE FX section (right),
// input/output level knobs and a BPM display across the top. No assets.
//
// Parameters (see PluginProcessor.cpp):
//   "sceneFx" choice x10 (5 BUILD UP + 5 BREAK DOWN, printed in two
//   columns around the big SCENE knob), "scene" 0..100 (0 = off),
//   "sub1"/"sub2" 0..100 SUB PARAMETER knobs (centre detent),
//   "beat" choice x8 (1/16 .. 16/1, no 1/2) backlit buttons,
//   "isolateMode" choice { None, Isolator, Cut/Add, Trans/Roll,
//   Gate/Drive } selector buttons, "isoLow"/"isoMid"/"isoHi"
//   -100..+100 centre-detent isolator knobs,
//   "input" -24..+24 dB, "output" -60..+6 dB level knobs.
// Signal order in the processor is Scene FX into Isolate FX, hence
// Scene on the left, Isolate on the right.

namespace djdd_rmx_fx_editor
{

/** Flat rotary rendering: solid circle, flat face, white pointer,
    tick ring drawn by the owner, optional value arc (bipolar arcs
    grow from centre, unipolar from minimum). Arc mode and colour are
    read from the slider's properties ("arcMode", "arcColour"). */
class PioneerKnobLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle,
                           float rotaryEndAngle, juce::Slider& slider) override;
};

/**
    A hardware knob bound to an APVTS parameter: printed label above,
    tick ring with MIN/MAX print, value readout pill below.
    Vertical drag, Shift for fine drag, mouse wheel, double-click
    resets to the parameter default. Optional centre detent (visual
    marker + gentle snap while dragging).
*/
class HardwareKnob final : public juce::Component
{
public:
    struct Options
    {
        juce::String minLabel;                 // print bottom-left
        juce::String maxLabel;                 // print bottom-right
        juce::Colour arcColour { 0xff2e9bff }; // value arc / detent tick
        int arcMode = 0;                       // 0 none, 1 bipolar, 2 unipolar
        bool centreDetent = false;
        double detentValue = 0.0;
        double detentWidth = 2.0;              // in parameter units
        std::function<juce::String (double)> formatValue;
    };

    HardwareKnob (juce::AudioProcessorValueTreeState& apvts,
                  const juce::String& paramId,
                  const juce::String& label,
                  Options options);
    ~HardwareKnob() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

    juce::Slider& getSlider() noexcept { return slider; }

private:
    Options options;
    juce::String name;
    PioneerKnobLookAndFeel lookAndFeel;
    juce::Slider slider;
    std::unique_ptr<juce::SliderParameterAttachment> attachment;
    juce::Rectangle<int> labelBounds, knobBounds, scaleBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HardwareKnob)
};

/**
    Flat backlit key: solid lit/dim fill, LED dot, subtle glow
    when lit. The editor drives the lit state from the choice
    parameters (refresh on parameter listener + timer poll), so host
    automation lights the buttons too.
*/
class BacklitButton final : public juce::Button
{
public:
    enum class Glyph { none, left, right };

    BacklitButton (const juce::String& text, juce::Colour litColour,
                   Glyph glyph = Glyph::none);

    void setLit (bool shouldBeLit);
    void setGlowPulse (float pulse01);
    void setFontSize (float size) { fontSize = size; repaint(); }

    void paintButton (juce::Graphics& g, bool shouldDrawButtonAsHighlighted,
                      bool shouldDrawButtonAsDown) override;

private:
    juce::Colour litColour;
    Glyph glyph;
    float fontSize = 12.0f;
    float glowPulse = 1.0f;
    bool lit = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BacklitButton)
};

/** Message-thread poll timer (DjddEditorBase already owns a private
    juce::Timer, so the editor cannot inherit another one). */
class PollTimer final : public juce::Timer
{
public:
    std::function<void()> onTick;
    void timerCallback() override { if (onTick != nullptr) onTick(); }
};

} // namespace djdd_rmx_fx_editor

//==============================================================================
class DjddRmxFxEditor final : public DjddEditorBase,
                              private juce::AudioProcessorValueTreeState::Listener,
                              private juce::AsyncUpdater
{
public:
    explicit DjddRmxFxEditor (DjddRmxFxProcessor& processor);
    ~DjddRmxFxEditor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    using BacklitButton = djdd_rmx_fx_editor::BacklitButton;
    using HardwareKnob = djdd_rmx_fx_editor::HardwareKnob;

    void parameterChanged (const juce::String& parameterID, float newValue) override;
    void handleAsyncUpdate() override;
    void onTimerTick();

    void refreshFromParameters();
    void setChoiceIndex (const juce::String& paramId, int index);
    int choiceIndex (const juce::String& paramId) const;
    float floatValue (const juce::String& paramId) const;

    DjddRmxFxProcessor& rmxProcessor;

    // Top strip: input / output level.
    HardwareKnob inputKnob, outputKnob;

    // SCENE FX (left).
    HardwareKnob sceneKnob, sub1Knob, sub2Knob;
    std::array<std::unique_ptr<BacklitButton>, 10> sceneButtons;
    std::array<std::unique_ptr<BacklitButton>, 8> beatButtons;
    std::unique_ptr<BacklitButton> beatPrevButton, beatNextButton;

    // ISOLATE FX (right).
    HardwareKnob isoLowKnob, isoMidKnob, isoHiKnob;
    std::array<std::unique_ptr<BacklitButton>, 5> modeButtons;

    juce::StringArray sceneNames, beatNames, modeNames;
    float cachedBpm = 120.0f;
    djdd_rmx_fx_editor::PollTimer pollTimer;

    // Section geometry, computed in resized(), drawn in paint().
    juce::Rectangle<int> panelBounds, lcdBounds, titleBounds,
                         scenePanelBounds, isolatePanelBounds,
                         buildUpLabelBounds, breakDownLabelBounds,
                         beatLabelBounds, modeInfoBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddRmxFxEditor)
};
