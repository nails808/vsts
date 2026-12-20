#pragma once

#include "../../shared/DjddComponents.h"
#include "PluginProcessor.h"

#include <array>
#include <functional>
#include <memory>
#include <vector>

//==============================================================================
// ANALOG HEAT +FX editor: black desktop box after the Elektron panel —
// page keys (FLOW / HEAT / FX / MOD) top-left, OLED-style screen,
// circuit selector with the eight circuit names printed around it,
// DRIVE / LEVEL / MIX, LOW / HIGH EQ, filter FREQUENCY / RESONANCE
// with filter-type keys and LEDs, ACTIVE and MAIN VOLUME. FX, MOD and
// FLOW pages swap the lower section like the hardware parameter pages.
// Clean flat digital style, no top bar; shared base gives footer +
// Acid Flyer splash.

class DjddAnalogHeatEditor final : public DjddEditorBase
{
public:
    explicit DjddAnalogHeatEditor (DjddAnalogHeatProcessor& processor);
    ~DjddAnalogHeatEditor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    struct Poller final : juce::Timer
    {
        std::function<void()> onTick;
        void timerCallback() override { if (onTick != nullptr) onTick(); }
    };
    Poller poller;
    void setPage (int page);
    void refreshFilterButtons();

    DjddAnalogHeatProcessor& heatProcessor;

    // Page tabs
    std::array<juce::TextButton, 4> pageButtons;
    int currentPage = 1; // HEAT

    // Heat page
    juce::Slider circuitSlider;
    std::unique_ptr<juce::SliderParameterAttachment> circuitAttachment;
    std::vector<std::unique_ptr<DjddKnob>> heatKnobs;   // drive level mix low high freq reso dirt gate
    std::array<juce::TextButton, 7> filterButtons;
    DjddToggle activeToggle;
    DjddKnob volumeKnob;

    // FX page: per-block toggle + knobs
    std::vector<std::unique_ptr<DjddToggle>> fxToggles;
    std::vector<std::unique_ptr<DjddKnob>> fxKnobs;

    // MOD page
    std::vector<std::unique_ptr<DjddKnob>> modKnobs;
    std::vector<std::unique_ptr<DjddCombo>> modCombos;

    // FLOW page
    DjddCombo flowCombo;
    DjddToggle heatToggle;

    juce::Rectangle<int> panelBounds, screenBounds, selectorBounds;
    juce::TooltipWindow tooltipWindow;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddAnalogHeatEditor)
};
