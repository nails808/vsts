#pragma once

#include "PluginProcessor.h"
#include "../../shared/DjddComponents.h"

#include <array>
#include <functional>
#include <memory>

//==============================================================================
// DJDD-303 editor: flat silver panel in the suite's clean digital
// style (no top bar, shared footer), black knobs with the house
// amber arc, red step LEDs nodding to the hardware. Layout top to
// bottom: title + waveform/transport, the seven 303 knobs, pattern
// A-H + tempo/swing/gate + randomise/clear, then the 16-step grid
// (note / gate / accent / slide per step, current step lit).

namespace djdd_303_editor
{

/** Labelled rotary knob for the silver panel: dark print label on
    top, house knob in the middle, value readout underneath. */
class SilverKnob final : public juce::Component
{
public:
    SilverKnob (juce::AudioProcessorValueTreeState& apvts,
                const juce::String& paramId,
                const juce::String& label,
                std::function<juce::String (double)> formatValue);

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    juce::String name;
    std::function<juce::String (double)> format;
    juce::Slider slider;
    std::unique_ptr<juce::SliderParameterAttachment> attachment;
    juce::Rectangle<int> labelBounds, valueBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SilverKnob)
};

/**
    The 16-step grid. Per column: step number, note cell (vertical
    drag or mouse-wheel changes pitch, note name shown, black keys
    shaded), GATE / ACCENT / SLIDE toggle cells. Clicking a gate on
    auditions the note when the sequencer is stopped; turning accent
    or slide on also enables the gate.
*/
class StepGrid final : public juce::Component,
                       public juce::SettableTooltipClient
{
public:
    explicit StepGrid (Djdd303Processor& processor);

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e,
                         const juce::MouseWheelDetails& wheel) override;

private:
    struct Cell { int step = -1; int row = -1; }; // row: 0 note, 1 gate, 2 accent, 3 slide
    Cell cellAt (juce::Point<int> pos) const;
    juce::Rectangle<int> columnBounds (int step) const;
    juce::Rectangle<int> rowBounds (int row) const;

    Djdd303Processor& proc;
    int dragStep = -1;
    int dragStartNote = 36;
    int dragStartY = 0;
    bool dragMoved = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StepGrid)
};

} // namespace djdd_303_editor

//==============================================================================
class Djdd303Editor final : public DjddEditorBase
{
public:
    explicit Djdd303Editor (Djdd303Processor& processor);
    ~Djdd303Editor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress& key) override;

private:
    void refreshTick();

    // DjddEditorBase already owns a private Timer, so the step
    // highlight refresh runs on its own composed timer.
    struct RefreshTimer final : public juce::Timer
    {
        explicit RefreshTimer (Djdd303Editor& ownerIn) : owner (ownerIn) {}
        void timerCallback() override { owner.refreshTick(); }
        Djdd303Editor& owner;
    } refreshTimer { *this };
    void refreshButtons();
    void setParam (const char* paramId, float normalisedValue);
    float paramValue (const char* paramId) const;

    Djdd303Processor& proc;

    djdd_303_editor::SilverKnob tuningKnob, cutoffKnob, resonanceKnob,
        envModKnob, decayKnob, accentKnob, volumeKnob;
    djdd_303_editor::SilverKnob bpmKnob, swingKnob, gateKnob;
    djdd_303_editor::StepGrid grid;

    juce::TextButton sawButton { "SAW" }, squareButton { "SQUARE" };
    juce::TextButton seqButton { "SEQ" }, playButton { "PLAY" };
    std::array<juce::TextButton, Djdd303Processor::numPatterns> patternButtons;
    juce::TextButton randomButton { "RANDOM" }, clearButton { "CLEAR" };

    juce::Rectangle<int> headerBounds, knobRowBounds, transportBounds;

    int lastStepShown = -2;
    int lastPatternShown = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Djdd303Editor)
};
