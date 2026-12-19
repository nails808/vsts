#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

//==============================================================================
/** DJDD house palette: warm black, amber accent, cream text. */
namespace DjddColours
{
    inline const juce::Colour background { 0xff141416 }; // warm black
    inline const juce::Colour panel      { 0xff1e1e20 };
    inline const juce::Colour panelLight { 0xff262628 };
    inline const juce::Colour accent     { 0xfff5a84a }; // amber
    inline const juce::Colour accentDim  { 0xff8a5c28 };
    inline const juce::Colour text       { 0xffe8e0d0 }; // cream
    inline const juce::Colour muted      { 0xff9a958a };
    inline const juce::Colour border     { 0xff333336 };
}

//==============================================================================
/**
    Serum-grade dark premium look and feel for the whole DJDD suite:
    custom rotary knobs with an arc indicator, tick ring and pointer,
    pill toggles, amber-lit buttons and combos, uppercase letter-spaced
    labels in the default sans font.
*/
class DjddLookAndFeel : public juce::LookAndFeel_V4
{
public:
    DjddLookAndFeel();

    juce::Font getLabelFont (juce::Label& label) override;
    juce::Font getTextButtonFont (juce::TextButton& button, int buttonHeight) override;
    juce::Font getComboBoxFont (juce::ComboBox& comboBox) override;
    juce::Font getPopupMenuFont() override;

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle,
                           float rotaryEndAngle, juce::Slider& slider) override;

    void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override;

    void drawButtonText (juce::Graphics& g, juce::TextButton& button,
                         bool shouldDrawButtonAsHighlighted,
                         bool shouldDrawButtonAsDown) override;

    void drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH,
                       juce::ComboBox& comboBox) override;

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                           bool shouldDrawButtonAsHighlighted,
                           bool shouldDrawButtonAsDown) override;

    void drawTextEditorOutline (juce::Graphics& g, int width, int height,
                                juce::TextEditor& textEditor) override;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddLookAndFeel)
};
