#pragma once

#include "PluginProcessor.h"
#include "../../shared/DjddComponents.h"

#include <array>
#include <functional>
#include <memory>

//==============================================================================
// DJDD-808 editor: flat black panel in the suite's clean digital
// style (no top bar, shared footer), step buttons coloured in the
// hardware's groups of four (red / orange / yellow / white). All 13
// voice rows plus the accent row are visible as one compact grid;
// the strip above carries pattern/transport, the selected voice's
// knobs (level + the hardware knobs that voice has) and the global
// tempo / swing / accent / master knobs. Each row also has its own
// level slider and mute/solo in the left gutter.

namespace djdd_808_editor
{

/** Labelled rotary knob for the black panel. The bound parameter
    can be swapped (selected-voice knobs follow the selection). */
class DarkKnob final : public juce::Component
{
public:
    DarkKnob (juce::AudioProcessorValueTreeState& apvts,
              const juce::String& paramId,
              const juce::String& label,
              std::function<juce::String (double)> formatValue);

    void setParameter (const juce::String& paramId,
                       const juce::String& label);
    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    juce::AudioProcessorValueTreeState& apvtsRef;
    juce::String name;
    std::function<juce::String (double)> format;
    juce::Slider slider;
    std::unique_ptr<juce::SliderParameterAttachment> attachment;
    juce::Rectangle<int> labelBounds, valueBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DarkKnob)
};

/**
    The step grid: step numbers, the accent row, then one row per
    voice. Click toggles a step, dragging paints, right-click (or
    shift-click) auditions the row's voice. The playing column is
    highlighted.
*/
class StepGrid final : public juce::Component,
                       public juce::SettableTooltipClient
{
public:
    explicit StepGrid (Djdd808Processor& processor);

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;

    static constexpr int numberRowH = 20;

private:
    struct Cell { int row = -1; int step = -1; }; // row: 0 accent, 1..13 voices
    Cell cellAt (juce::Point<int> pos) const;
    juce::Rectangle<int> cellBounds (int row, int step) const;
    void applyCell (Cell cell);

    Djdd808Processor& proc;
    bool dragging = false;
    bool dragValue = false;
    Cell lastCell;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StepGrid)
};

} // namespace djdd_808_editor

//==============================================================================
class Djdd808Editor final : public DjddEditorBase
{
public:
    explicit Djdd808Editor (Djdd808Processor& processor);
    ~Djdd808Editor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress& key) override;

private:
    void refreshTick();
    void refreshButtons();
    void selectVoice (int voice, bool audition);
    void setParam (const char* paramId, float normalisedValue);
    float paramValue (const char* paramId) const;

    // DjddEditorBase already owns a private Timer, so the step
    // highlight refresh runs on its own composed timer.
    struct RefreshTimer final : public juce::Timer
    {
        explicit RefreshTimer (Djdd808Editor& ownerIn) : owner (ownerIn) {}
        void timerCallback() override { owner.refreshTick(); }
        Djdd808Editor& owner;
    } refreshTimer { *this };

    Djdd808Processor& proc;
    int selectedVoice = Djdd808Processor::bd;

    djdd_808_editor::DarkKnob tempoKnob, swingKnob, accentKnob, masterKnob;
    std::array<std::unique_ptr<djdd_808_editor::DarkKnob>, 3> voiceKnobs;
    djdd_808_editor::StepGrid grid;

    juce::TextButton seqButton { "SEQ" }, playButton { "PLAY" };
    std::array<juce::TextButton, Djdd808Processor::numPatterns> patternButtons;
    juce::TextButton randomButton { "RANDOM" }, clearButton { "CLEAR" };
    juce::TextButton modeButton { "TOM" }; // tom/conga selector

    std::array<juce::TextButton, Djdd808Processor::numVoices> voiceButtons;
    std::array<juce::TextButton, Djdd808Processor::numVoices> muteButtons;
    std::array<juce::TextButton, Djdd808Processor::numVoices> soloButtons;
    std::array<juce::Slider, Djdd808Processor::numVoices> levelSliders;
    std::array<std::unique_ptr<juce::ButtonParameterAttachment>,
               Djdd808Processor::numVoices> muteAttachments, soloAttachments;
    std::array<std::unique_ptr<juce::SliderParameterAttachment>,
               Djdd808Processor::numVoices> levelAttachments;

    juce::Rectangle<int> headerBounds, stripBounds, voicePanelBounds;
    juce::Rectangle<int> accentLabelBounds, patternCaptionBounds;

    int lastStepShown = -2;
    int lastPatternShown = -1;
    juce::String lastModeLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Djdd808Editor)
};
