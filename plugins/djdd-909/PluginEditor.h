#pragma once

#include "PluginProcessor.h"
#include "../../shared/DjddComponents.h"

#include <array>
#include <functional>
#include <memory>

//==============================================================================
// DJDD-909 editor: light grey panel in the suite's clean flat
// style (no top bar, shared footer), red/orange step accents in
// the hardware's spirit. All 11 voice rows plus the total-accent
// row are visible as one grid; the strip above carries
// pattern/transport, the selected voice's knobs and the global
// tempo / shuffle / flam / total accent / master knobs. Each row
// has its own level slider and mute/solo in the left gutter.

namespace djdd_909_editor
{

/** Labelled rotary knob for the grey panel; bound parameter can
    be swapped (selected-voice knobs follow the selection). */
class GreyKnob final : public juce::Component
{
public:
    GreyKnob (juce::AudioProcessorValueTreeState& apvts,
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

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GreyKnob)
};

/**
    The step grid: step numbers, the total-accent row, then one
    row per voice. Click toggles a step, dragging paints,
    right-click (or shift-click) auditions, Ctrl-click cycles the
    step velocity, and in FLAM edit mode clicks toggle flams on
    BD/SD/tom rows. The playing column is highlighted.
*/
class StepGrid final : public juce::Component,
                       public juce::SettableTooltipClient
{
public:
    explicit StepGrid (Djdd909Processor& processor);

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void setFlamEdit (bool on) { flamEdit = on; repaint(); }

    static constexpr int numberRowH = 20;

private:
    struct Cell { int row = -1; int step = -1; }; // 0 accent, 1..11 voices
    Cell cellAt (juce::Point<int> pos) const;
    juce::Rectangle<int> cellBounds (int row, int step) const;
    void applyCell (Cell cell);

    Djdd909Processor& proc;
    bool dragging = false;
    bool dragValue = false;
    bool flamEdit = false;
    Cell lastCell;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StepGrid)
};

} // namespace djdd_909_editor

//==============================================================================
class Djdd909Editor final : public DjddEditorBase
{
public:
    explicit Djdd909Editor (Djdd909Processor& processor);
    ~Djdd909Editor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress& key) override;

private:
    void refreshTick();
    void refreshButtons();
    void selectVoice (int voice, bool audition);
    void setParam (const char* paramId, float normalisedValue);
    float paramValue (const char* paramId) const;

    struct RefreshTimer final : public juce::Timer
    {
        explicit RefreshTimer (Djdd909Editor& ownerIn) : owner (ownerIn) {}
        void timerCallback() override { owner.refreshTick(); }
        Djdd909Editor& owner;
    } refreshTimer { *this };

    Djdd909Processor& proc;
    int selectedVoice = Djdd909Processor::bd;
    bool flamEdit = false;

    djdd_909_editor::GreyKnob tempoKnob, shuffleKnob, flamKnob,
        accentKnob, masterKnob;
    std::array<std::unique_ptr<djdd_909_editor::GreyKnob>, 4> voiceKnobs;
    djdd_909_editor::StepGrid grid;

    juce::TextButton seqButton { "SEQ" }, playButton { "PLAY" };
    std::array<juce::TextButton, Djdd909Processor::numPatterns> patternButtons;
    juce::TextButton randomButton { "RANDOM" }, clearButton { "CLEAR" };
    juce::TextButton flamButton { "FLAM" };

    std::array<juce::TextButton, Djdd909Processor::numVoices> voiceButtons;
    std::array<juce::TextButton, Djdd909Processor::numVoices> muteButtons;
    std::array<juce::TextButton, Djdd909Processor::numVoices> soloButtons;
    std::array<juce::Slider, Djdd909Processor::numVoices> levelSliders;
    std::array<std::unique_ptr<juce::ButtonParameterAttachment>,
               Djdd909Processor::numVoices> muteAttachments, soloAttachments;
    std::array<std::unique_ptr<juce::SliderParameterAttachment>,
               Djdd909Processor::numVoices> levelAttachments;

    juce::Rectangle<int> headerBounds, stripBounds, voicePanelBounds;
    juce::Rectangle<int> accentLabelBounds, patternCaptionBounds, hintBounds;

    int lastStepShown = -2;
    int lastPatternShown = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Djdd909Editor)
};
