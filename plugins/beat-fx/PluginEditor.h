#pragma once

#include "PluginProcessor.h"
#include "../../shared/DjddComponents.h"

#include <array>
#include <atomic>
#include <functional>
#include <memory>

//==============================================================================
// DJM Beat FX editor: the right-hand Beat FX section of a Pioneer DJM
// mixer (DJM-A9 / DJM-900NXS2), drawn entirely in code -- near-black
// panel, printed white labels, flat amber LCD, rotary effect selector
// with the effect names printed around it, flat backlit BEAT fraction
// buttons, FX FREQUENCY (LOW/MID/HI) buttons, a big LEVEL/DEPTH knob
// and the blue ON/OFF button. No photo assets.
//
// Parameters (see PluginProcessor.cpp):
//   "effect" choice x12, "beat" choice x10 (1/16 .. 16/1),
//   "amount" stored -100..+100 -> LEVEL/DEPTH, presented per effect:
//     0..100% for Delay/Echo/Ping Pong/Reverb/Flanger/Phaser/Filter/
//     Trans/Roll, -50..+50% for Pitch/Spiral/Helix; 0% = off, any
//     other value = on (no ON/OFF button).
//   "high"/"mid"/"low" bool -> FX FREQUENCY buttons,
//   "output" -60..+6 dB trim, hidden (no dial), default 0.0 dB.

namespace djdd_beat_fx_editor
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
        juce::Colour arcColour { 0xfff5a84a }; // value arc / detent tick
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

    /** Drop the parameter attachment so the editor can drive the
        slider itself (needed when the presented range is a subset
        of the parameter range, e.g. LEVEL/DEPTH per effect). */
    void detachAttachment() { attachment.reset(); }

    /** Present a new range/labels/arc without touching the
        underlying parameter. */
    void setDisplayRange (double min, double max,
                          const juce::String& minLabel,
                          const juce::String& maxLabel,
                          int arcMode, bool centreDetent,
                          std::function<juce::String (double)> formatValue);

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
    when lit. Lit state comes from the toggle state (bool parameters
    via ButtonParameterAttachment) or setLit() for choice buttons the
    editor drives itself.
*/
class BacklitButton final : public juce::Button
{
public:
    enum class Glyph { none, left, right };

    BacklitButton (const juce::String& text, juce::Colour litColour,
                   Glyph glyph = Glyph::none);

    void setLit (bool shouldBeLit);
    void setGlowPulse (float pulse01); // 0..1, for the blinking ON/OFF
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

/**
    The rotary BEAT FX selector: a stepped knob with the twelve effect
    names printed around it, the selected name lit amber. Drag,
    scroll, or click a printed name to select. Bound to the "effect"
    choice parameter; names are read from the parameter itself.
*/
class EffectSelector final : public juce::Component
{
public:
    EffectSelector (juce::AudioProcessorValueTreeState& apvts,
                    const juce::String& paramId);
    ~EffectSelector() override;

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& event) override;

private:
    juce::Rectangle<int> labelBoundsFor (int index) const;
    void selectIndex (int index);

    juce::AudioProcessorValueTreeState& apvts;
    juce::String paramId;
    juce::StringArray names;
    PioneerKnobLookAndFeel lookAndFeel;
    juce::Slider slider;
    std::unique_ptr<juce::SliderParameterAttachment> attachment;
    juce::Rectangle<int> knobBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EffectSelector)
};

/** Message-thread poll timer (DjddEditorBase already owns a private
    juce::Timer, so the editor cannot inherit another one). */
class PollTimer final : public juce::Timer
{
public:
    std::function<void()> onTick;
    void timerCallback() override { if (onTick != nullptr) onTick(); }
};

} // namespace djdd_beat_fx_editor

//==============================================================================
class DjddBeatFxEditor final : public DjddEditorBase,
                               private juce::AudioProcessorValueTreeState::Listener,
                               private juce::AsyncUpdater
{
public:
    explicit DjddBeatFxEditor (DjddBeatFxProcessor& processor);
    ~DjddBeatFxEditor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    using BacklitButton = djdd_beat_fx_editor::BacklitButton;

    void parameterChanged (const juce::String& parameterID, float newValue) override;
    void handleAsyncUpdate() override;
    void onTimerTick();

    void refreshFromParameters();
    void setChoiceIndex (const juce::String& paramId, int index);
    void setFloatValue (const juce::String& paramId, float value);
    int choiceIndex (const juce::String& paramId) const;
    float floatValue (const juce::String& paramId) const;

    DjddBeatFxProcessor& beatProcessor;

    djdd_beat_fx_editor::EffectSelector effectSelector;
    djdd_beat_fx_editor::HardwareKnob amountKnob;  // LEVEL/DEPTH

    std::array<std::unique_ptr<BacklitButton>, 10> beatButtons;
    std::unique_ptr<BacklitButton> beatPrevButton, beatNextButton;

    // FX FREQUENCY: LOW / MID / HI, bound straight to the bool params.
    std::array<std::unique_ptr<BacklitButton>, 3> bandButtons;
    std::array<std::unique_ptr<juce::ButtonParameterAttachment>, 3> bandAttachments;

    juce::StringArray effectNames, beatNames;
    djdd_beat_fx_editor::PollTimer pollTimer;

    float cachedBpm = 120.0f;
    int shownEffect = -1;          // effect the LEVEL/DEPTH range shows
    bool updatingAmountKnob = false;

    // Section geometry, computed in resized(), drawn in paint().
    juce::Rectangle<int> panelBounds, headerBounds, lcdBounds, beatLabelBounds,
                         freqLabelBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddBeatFxEditor)
};
