#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"

#include <memory>
#include <vector>

//==============================================================================
/**
    MD3 deep-purple sample browser matching the approved mockups
    (noise-vst-dark / -light / -empty-licence): header with host tempo
    and licence status, left rail (library / collections / packs),
    search + filter chips, virtualised sample list with peaks waveform
    per row, footer audition bar (loop, rate sync, volume).

    Light/dark follows the system with a manual override toggle.
    Resizable 760x480 to 1400x900, default 960x600.
*/
class NoiseEditor final : public juce::AudioProcessorEditor,
                          public juce::DragAndDropContainer,
                          private juce::ListBoxModel,
                          private juce::Timer,
                          private juce::ChangeListener,
                          private juce::TextEditor::Listener,
                          private juce::Slider::Listener,
                          private juce::DarkModeSettingListener
{
public:
    explicit NoiseEditor (NoiseProcessor& processor);
    ~NoiseEditor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress& key) override;
    void focusGained (juce::Component::FocusChangeType) override;
    void mouseDown (const juce::MouseEvent& e) override;

    // Called by row components (defined in the .cpp).
    void rowMouseDown (int row, const juce::MouseEvent& e, bool onPlayButton);
    void rowMouseDrag (int row, const juce::MouseEvent& e);
    void rowDoubleClicked (int row);
    struct Theme;
    const Theme& theme() const;
    bool isRowPlaying (int row) const;
    double playingFraction() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;

    NoiseProcessor& proc;

    // ListBoxModel
    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics& g, int width, int height,
                           bool selected) override;
    juce::Component* refreshComponentForRow (int row, bool selected,
                                             juce::Component* existing) override;
    void selectedRowsChanged (int lastRowSelected) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void deleteKeyPressed (int) override {}

    void applyTheme (bool dark);
    void refreshLibrary();
    void rebuildRail();
    void applyFilters (bool keepSelection);
    void refreshFilterChips();
    void refreshLicenceUi();
    void refreshLicencePanel();
    void showBpmMenu();
    void showKeyMenu();
    void showTagMenu();
    void auditionRow (int row);
    void toggleAudition();
    void activateSerial (const juce::String& serial, juce::Label& message);
    void deactivateLicence();
    const noise::Sample* sampleForRow (int row) const;
    void setMessage (const juce::String& text);

    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster* source) override;
    void textEditorTextChanged (juce::TextEditor& editor) override;
    void sliderValueChanged (juce::Slider* slider) override;
    void darkModeSettingChanged() override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NoiseEditor)
};
