#include "DjddComponents.h"

#include <cmath>

namespace
{
    void configureCaptionLabel (juce::Label& label, const juce::String& text,
                                const juce::Colour& colour, float fontSize, bool bold)
    {
        label.setText (text.toUpperCase(), juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, colour);
        label.setFont (bold ? juce::Font (juce::FontOptions (fontSize).withStyle ("Bold"))
                            : juce::Font (juce::FontOptions (fontSize)));
        label.setInterceptsMouseClicks (false, false);
    }

    void paintPanel (juce::Graphics& g, juce::Rectangle<int> bounds)
    {
        auto area = bounds.toFloat().reduced (0.5f);
        g.setColour (DjddColours::panel);
        g.fillRoundedRectangle (area, 8.0f);
        g.setColour (DjddColours::border);
        g.drawRoundedRectangle (area, 8.0f, 1.0f);
    }
} // namespace

//==============================================================================
DjddKnob::DjddKnob (juce::AudioProcessorValueTreeState& apvts,
                    const juce::String& paramId,
                    const juce::String& label,
                    const juce::String& suffixIn)
    : suffix (suffixIn)
{
    configureCaptionLabel (nameLabel, label, DjddColours::muted, 11.0f, true);
    configureCaptionLabel (valueLabel, "", DjddColours::accent, 11.0f, false);

    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setMouseDragSensitivity (300); // fine drag; Shift for extra-fine
    slider.setVelocityModeParameters (0.6, 1, 0.0, false);
    slider.setPopupDisplayEnabled (false, false, nullptr);
    slider.setName (label);

    if (auto* parameter = apvts.getParameter (paramId))
    {
        const auto defaultValue = parameter->convertFrom0to1 (parameter->getDefaultValue());
        slider.setDoubleClickReturnValue (true, defaultValue);
    }

    slider.onValueChange = [this] { updateValueLabel(); };

    addAndMakeVisible (nameLabel);
    addAndMakeVisible (slider);
    addAndMakeVisible (valueLabel);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, paramId, slider);

    updateValueLabel();
}

void DjddKnob::updateValueLabel()
{
    const auto value = slider.getValue();
    const auto magnitude = std::abs (value);
    const int decimals = magnitude >= 100.0 ? 0 : (magnitude >= 10.0 ? 1 : 2);

    valueLabel.setText (juce::String (value, decimals) + suffix,
                        juce::dontSendNotification);
}

void DjddKnob::paint (juce::Graphics& g)
{
    paintPanel (g, getLocalBounds());
}

void DjddKnob::resized()
{
    auto area = getLocalBounds().reduced (6, 4);
    nameLabel.setBounds (area.removeFromTop (16));
    valueLabel.setBounds (area.removeFromBottom (16));
    slider.setBounds (area);
}

//==============================================================================
DjddToggle::DjddToggle (juce::AudioProcessorValueTreeState& apvts,
                        const juce::String& paramId,
                        const juce::String& label)
{
    button.setButtonText (label);
    button.setName (label);
    addAndMakeVisible (button);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        apvts, paramId, button);
}

void DjddToggle::resized()
{
    button.setBounds (getLocalBounds());
}

//==============================================================================
DjddCombo::DjddCombo (juce::AudioProcessorValueTreeState& apvts,
                      const juce::String& paramId,
                      const juce::String& label)
{
    configureCaptionLabel (nameLabel, label, DjddColours::muted, 11.0f, true);
    comboBox.setName (label);
    comboBox.setJustificationType (juce::Justification::centredLeft);

    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (paramId)))
        comboBox.addItemList (choice->choices, 1);

    addAndMakeVisible (nameLabel);
    addAndMakeVisible (comboBox);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        apvts, paramId, comboBox);
}

void DjddCombo::paint (juce::Graphics& g)
{
    paintPanel (g, getLocalBounds());
}

void DjddCombo::resized()
{
    auto area = getLocalBounds().reduced (8, 4);
    nameLabel.setBounds (area.removeFromTop (16));
    comboBox.setBounds (area.withSizeKeepingCentre (area.getWidth(),
                                                    juce::jmin (30, area.getHeight())));
}

namespace
{
// Splash concept B "Acid Flyer": flat acid yellow, black type, hard
// rules, monospace detail. No gradients, no glow, square corners.
const juce::Colour acidYellow { 0xffe4ff00 };
const juce::Colour flyerBlack { 0xff0d0d0b };
const juce::Colour flyerRed   { 0xffb81f12 };

juce::Font monoFont (float size, bool bold = true)
{
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(),
                                          size, bold ? juce::Font::bold
                                                     : juce::Font::plain));
}

class AcidFlyerLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool highlighted, bool down) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced (1.0f);
        auto colour = backgroundColour;
        if (down) colour = colour.brighter (0.25f);
        else if (highlighted) colour = colour.brighter (0.12f);
        if (! button.isEnabled()) colour = colour.withAlpha (0.45f);
        g.setColour (colour);
        g.fillRect (bounds);
        g.setColour (flyerBlack);
        g.drawRect (bounds, 2.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int height) override
    {
        return monoFont (juce::jmin (14.0f, height * 0.42f));
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& button,
                         bool, bool) override
    {
        g.setColour (button.findColour (button.getToggleState()
                                            ? juce::TextButton::textColourOnId
                                            : juce::TextButton::textColourOffId));
        g.setFont (getTextButtonFont (button, button.getHeight()));
        g.drawText (button.getButtonText(), button.getLocalBounds(),
                    juce::Justification::centred, false);
    }

    void fillTextEditorBackground (juce::Graphics& g, int width, int height,
                                   juce::TextEditor&) override
    {
        g.setColour (acidYellow);
        g.fillRect (0, 0, width, height);
    }

    void drawTextEditorOutline (juce::Graphics& g, int width, int height,
                                juce::TextEditor& editor) override
    {
        g.setColour (flyerBlack);
        g.drawRect (juce::Rectangle<int> (0, 0, width, height).toFloat()
                        .reduced (1.0f),
                    editor.hasKeyboardFocus (true) ? 3.0f : 2.0f);
    }
};
} // namespace

//==============================================================================
// Activation overlay (Acid Flyer splash): paid licence only, no demo
// mode. Serial entry + Activate + Buy link; unlicensed audio is silence.
class DjddEditorBase::ActivationOverlay : public juce::Component
{
public:
    explicit ActivationOverlay (DjddProcessor& processorIn)
        : processor (processorIn)
    {
        setLookAndFeel (&acidLookAndFeel);

        serialLabel.setText ("PASTE YOUR SERIAL", juce::dontSendNotification);
        serialLabel.setJustificationType (juce::Justification::centredLeft);
        serialLabel.setColour (juce::Label::textColourId, flyerBlack);
        serialLabel.setFont (monoFont (11.0f));
        serialLabel.setInterceptsMouseClicks (false, false);

        serialEditor.setTextToShowWhenEmpty ("XXXX-XXXX-XXXX-XXXX",
                                             flyerBlack.withAlpha (0.45f));
        serialEditor.setFont (monoFont (15.0f));
        serialEditor.setJustification (juce::Justification::centredLeft);
        serialEditor.setColour (juce::TextEditor::textColourId, flyerBlack);
        serialEditor.setColour (juce::TextEditor::backgroundColourId, acidYellow);
        serialEditor.setColour (juce::TextEditor::outlineColourId, flyerBlack);
        serialEditor.setColour (juce::TextEditor::focusedOutlineColourId, flyerBlack);
        serialEditor.setColour (juce::TextEditor::highlightColourId, flyerBlack);
        serialEditor.setColour (juce::TextEditor::highlightedTextColourId, acidYellow);
        serialEditor.setColour (juce::CaretComponent::caretColourId, flyerBlack);
        serialEditor.setIndents (10, 6);
        serialEditor.onReturnKey = [this] { attemptActivation(); };

        activateButton.setButtonText ("ACTIVATE");
        activateButton.setColour (juce::TextButton::buttonColourId, flyerBlack);
        activateButton.setColour (juce::TextButton::textColourOffId, acidYellow);
        activateButton.setColour (juce::TextButton::textColourOnId, acidYellow);
        activateButton.onClick = [this] { attemptActivation(); };


        statusLabel.setText (processor.license.statusText(), juce::dontSendNotification);
        statusLabel.setJustificationType (juce::Justification::centredLeft);
        statusLabel.setColour (juce::Label::textColourId, flyerBlack);
        statusLabel.setFont (monoFont (12.0f));

        buyLink.setButtonText (juce::String::fromUTF8 ("Get a licence \xe2\x80\x94 US$20"));
        buyLink.setURL (juce::URL ("https://djdd.online"));
        buyLink.setFont (monoFont (12.0f), false);
        buyLink.setColour (juce::HyperlinkButton::textColourId, flyerBlack);
        buyLink.setJustificationType (juce::Justification::centred);

        addAndMakeVisible (serialLabel);
        addAndMakeVisible (serialEditor);
        addAndMakeVisible (activateButton);
        addAndMakeVisible (statusLabel);
        addAndMakeVisible (buyLink);

        setInterceptsMouseClicks (true, true);
    }

    ~ActivationOverlay() override { setLookAndFeel (nullptr); }

    std::function<void()> onActivated;

    void paint (juce::Graphics& g) override
    {
        g.fillAll (acidYellow);
        g.setColour (flyerBlack);

        auto area = getLocalBounds().reduced (22, 16);

        // Row 1: monospace masthead over a hard 3px rule.
        auto row1 = area.removeFromTop (18);
        g.setFont (monoFont (10.5f));
        g.drawText ("DJDD AUDIO", row1, juce::Justification::centredLeft, false);
        g.drawText ("CLUB HARDWARE SERIES", row1, juce::Justification::centred, false);
        g.drawText ("VST3 / AU", row1, juce::Justification::centredRight, false);
        g.fillRect (area.getX(), row1.getBottom() + 8, area.getWidth(), 3);

        // Smiley at full size + DJDD flyer type + product name.
        auto mid = area.withTrimmedTop (30);
        const int smileySize = juce::jlimit (84, 168,
                                             juce::jmin (mid.getHeight() / 3,
                                                         mid.getWidth() / 3));
        auto smiley = juce::Rectangle<int> (smileySize, smileySize)
                          .withPosition (mid.getX(), mid.getY());
        drawSmiley (g, smiley.toFloat());

        auto type = mid.withTrimmedLeft (smileySize + 22);
        const float bigSize = juce::jlimit (44.0f, 104.0f,
                                            (float) type.getWidth() * 0.34f);
        g.setFont (juce::Font (juce::FontOptions (bigSize).withStyle ("Bold")));
        g.drawText ("DJDD", type.removeFromTop (juce::roundToInt (bigSize * 0.95f)),
                    juce::Justification::topLeft, false);
        const auto productName = processor.license.productName.toUpperCase();
        float nameSize = bigSize * 0.30f;
        while (nameSize > 10.0f
               && juce::GlyphArrangement::getStringWidth (
                      juce::Font (juce::FontOptions (nameSize).withStyle ("Bold")),
                      productName) > (float) type.getWidth())
            nameSize -= 1.0f;
        g.setFont (juce::Font (juce::FontOptions (nameSize).withStyle ("Bold")));
        g.drawText (productName,
                    type.removeFromTop (juce::roundToInt (bigSize * 0.42f)),
                    juce::Justification::topLeft, false);

        // Black plugin bar.
        auto bar = juce::Rectangle<int> (area.getX(),
                                         mid.getY() + smileySize + 18,
                                         area.getWidth(), 64);
        g.fillRect (bar);
        g.setColour (acidYellow);
        g.setFont (monoFont (13.0f));
        auto barText = bar.reduced (18, 8);
        g.drawText (processor.license.isActivated() ? "LICENCED" : "UNLICENSED",
                    barText.removeFromTop (24),
                    juce::Justification::centredLeft, false);
        g.drawText ("ONE SERIAL. YOURS FOR GOOD.", barText,
                    juce::Justification::centredLeft, false);
        g.setColour (flyerBlack);
    }

    static void drawSmiley (juce::Graphics& g, juce::Rectangle<float> bounds)
    {
        const float s = bounds.getWidth() / 100.0f;
        auto at = [&] (float x, float y) {
            return juce::Point<float> (bounds.getX() + x * s, bounds.getY() + y * s);
        };
        g.setColour (flyerBlack);
        g.drawEllipse (bounds.reduced (4.0f * s), 5.0f * s);
        for (float cx : { 34.0f, 66.0f })
            g.fillEllipse (juce::Rectangle<float> (12.0f * s, 24.0f * s)
                               .withCentre (at (cx, 40.0f)));
        juce::Path mouth;
        mouth.startNewSubPath (at (20.0f, 60.0f));
        mouth.quadraticTo (at (50.0f, 92.0f), at (80.0f, 60.0f));
        g.strokePath (mouth, juce::PathStrokeType (7.0f * s,
                                                   juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (22, 16);
        const int smileySize = juce::jlimit (84, 168,
                                             juce::jmin ((getHeight() - 32) / 3,
                                                         (getWidth() - 44) / 3));
        // Masthead (18+11) + mid (30 + smiley) + status block (18+64).
        area.removeFromTop (29 + 30 + smileySize + 18 + 64 + 22);

        serialLabel.setBounds (area.removeFromTop (18));
        area.removeFromTop (8);
        serialEditor.setBounds (area.removeFromTop (52));
        area.removeFromTop (14);
        activateButton.setBounds (area.removeFromTop (52).removeFromLeft (220));
        area.removeFromTop (10);
        statusLabel.setBounds (area.removeFromTop (20));

        auto foot = getLocalBounds().reduced (22, 16).removeFromBottom (40);
        buyLink.setBounds (foot.withSizeKeepingCentre (260, 40));
    }

private:
    void attemptActivation()
    {
        const auto serial = serialEditor.getText().trim();

        if (serial.isEmpty())
        {
            statusLabel.setText ("Enter a licence key first.", juce::dontSendNotification);
            return;
        }

        activateButton.setEnabled (false);
        statusLabel.setText ("Verifying...", juce::dontSendNotification);

        juce::Component::SafePointer<ActivationOverlay> safeThis (this);

        processor.license.tryActivate (serial,
            [safeThis] (bool success, juce::String message)
            {
                if (safeThis == nullptr)
                    return;

                safeThis->activateButton.setEnabled (true);
                safeThis->statusLabel.setText (message, juce::dontSendNotification);
                safeThis->statusLabel.setColour (juce::Label::textColourId,
                                                 success ? flyerBlack : flyerRed);

                if (success && safeThis->onActivated != nullptr)
                    safeThis->onActivated();
            });
    }

    DjddProcessor& processor;
    AcidFlyerLookAndFeel acidLookAndFeel;
    juce::Label serialLabel;
    juce::TextEditor serialEditor;
    juce::TextButton activateButton;
    juce::Label statusLabel;
    juce::HyperlinkButton buyLink;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ActivationOverlay)
};

//==============================================================================
DjddEditorBase::DjddEditorBase (DjddProcessor& processorIn,
                                const juce::String& titleIn,
                                const juce::String& subtitleIn)
    : juce::AudioProcessorEditor (processorIn),
      djddProcessor (processorIn),
      title (titleIn),
      subtitle (subtitleIn),
      overlay (std::make_unique<ActivationOverlay> (processorIn))
{
    setLookAndFeel (&lookAndFeel);
    // 60% UI scale from the start; hosts that later call
    // setScaleFactor() get hostScale * uiScale via the override below.
    setScaleFactor (1.0f);
    setResizable (true, true);
    setResizeLimits (480, 320, 1600, 1200);

    overlay->onActivated = [this]
    {
        overlay->setVisible (false);
        repaint();
    };

    addChildComponent (*overlay);
    refreshOverlayVisibility();

    // Note: no setSize() here. The subclass sets its default size after
    // this constructor returns, so its resized() never runs against
    // half-constructed members.
    startTimer (500);
}

void DjddEditorBase::setScaleFactor (float newScale)
{
    juce::AudioProcessorEditor::setScaleFactor (newScale * uiScale);
}

DjddEditorBase::~DjddEditorBase()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

juce::Rectangle<int> DjddEditorBase::contentArea()
{
    // No top bar: controls fill the window above the footer.
    constexpr int footerHeight = 26;
    constexpr int margin = 16;

    return { margin,
             10,
             juce::jmax (0, getWidth() - margin * 2),
             juce::jmax (0, getHeight() - footerHeight - 20) };
}

void DjddEditorBase::paint (juce::Graphics& g)
{
    using namespace DjddColours;

    g.fillAll (background);

    // Subtle vertical sheen over the warm black.
    juce::ColourGradient sheen (panel.withAlpha (0.55f), 0.0f, 0.0f,
                                background, 0.0f, static_cast<float> (getHeight()),
                                false);
    g.setGradientFill (sheen);
    g.fillRect (getLocalBounds());

    constexpr int margin = 18;

    // Footer: licence status left, plugin name centred, DJDD right,
    // all vertically centred on the same line.
    auto footer = getLocalBounds().removeFromBottom (26).reduced (margin, 0);
    g.setColour (muted.withAlpha (0.8f));
    g.setFont (juce::FontOptions (10.0f).withStyle ("Bold"));
    g.drawText (djddProcessor.license.isActivated() ? "Licenced" : "Unlicenced",
                footer, juce::Justification::centredLeft, false);
    g.setColour (text.withAlpha (0.85f));
    g.drawText (title.toUpperCase(), footer, juce::Justification::centred, false);
    g.setColour (muted.withAlpha (0.8f));
    g.drawText ("DJDD", footer, juce::Justification::centredRight, false);

    // Keep the overlay covering the window even if a subclass resized()
    // does not call DjddEditorBase::resized().
    const auto overlayBounds = getLocalBounds().withTrimmedBottom (26);
    if (overlay->getBounds() != overlayBounds)
        overlay->setBounds (overlayBounds);
}

void DjddEditorBase::resized()
{
    overlay->setBounds (getLocalBounds().withTrimmedBottom (26));
    overlay->toFront (false);
}

void DjddEditorBase::timerCallback()
{
    refreshOverlayVisibility();
}

void DjddEditorBase::refreshOverlayVisibility()
{
    const bool shouldShow = ! djddProcessor.license.isActivated();

    if (overlay->isVisible() != shouldShow)
    {
        overlay->setVisible (shouldShow);

        if (shouldShow)
            overlay->toFront (false);

        repaint();
    }
}
