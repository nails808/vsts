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

//==============================================================================
// Activation overlay: dims the editor and offers serial entry, a Buy link
// and a "Continue demo" escape hatch so it never blocks the plugin for good
// (the unlicensed noise bursts keep running in demo mode).
class DjddEditorBase::ActivationOverlay : public juce::Component
{
public:
    explicit ActivationOverlay (DjddProcessor& processorIn)
        : processor (processorIn)
    {
        titleLabel.setText ("ACTIVATE " + processor.license.productName.toUpperCase(),
                            juce::dontSendNotification);
        titleLabel.setJustificationType (juce::Justification::centred);
        titleLabel.setColour (juce::Label::textColourId, DjddColours::text);
        titleLabel.setFont (juce::FontOptions (16.0f).withStyle ("Bold"));

        blurbLabel.setText ("Enter your Gumroad licence key, or continue in demo mode.\n"
                            "Demo mode processes audio normally with a soft noise "
                            "burst every 20 seconds.",
                            juce::dontSendNotification);
        blurbLabel.setJustificationType (juce::Justification::centred);
        blurbLabel.setColour (juce::Label::textColourId, DjddColours::muted);
        blurbLabel.setFont (juce::FontOptions (12.0f));

        serialEditor.setTextToShowWhenEmpty ("Licence key", DjddColours::muted);
        serialEditor.setFont (juce::FontOptions (14.0f));
        serialEditor.setJustification (juce::Justification::centred);
        serialEditor.onReturnKey = [this] { attemptActivation(); };

        activateButton.setButtonText ("Activate");
        activateButton.onClick = [this] { attemptActivation(); };

        demoButton.setButtonText ("Continue demo");
        demoButton.onClick = [this]
        {
            if (onContinueDemo != nullptr)
                onContinueDemo();
        };

        statusLabel.setText (processor.license.statusText(), juce::dontSendNotification);
        statusLabel.setJustificationType (juce::Justification::centred);
        statusLabel.setColour (juce::Label::textColourId, DjddColours::muted);
        statusLabel.setFont (juce::FontOptions (12.0f));

        buyLink.setButtonText ("Buy at djdd.online");
        buyLink.setURL (juce::URL ("https://djdd.online"));
        buyLink.setFont (juce::FontOptions (13.0f).withStyle ("Bold"), false);

        addAndMakeVisible (titleLabel);
        addAndMakeVisible (blurbLabel);
        addAndMakeVisible (serialEditor);
        addAndMakeVisible (activateButton);
        addAndMakeVisible (demoButton);
        addAndMakeVisible (statusLabel);
        addAndMakeVisible (buyLink);

        setInterceptsMouseClicks (true, true);
    }

    std::function<void()> onContinueDemo;
    std::function<void()> onActivated;

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.72f));

        auto panel = panelBounds().toFloat().reduced (0.5f);
        g.setColour (DjddColours::panel);
        g.fillRoundedRectangle (panel, 12.0f);
        g.setColour (DjddColours::accentDim);
        g.drawRoundedRectangle (panel, 12.0f, 1.0f);
    }

    void resized() override
    {
        auto area = panelBounds().reduced (28, 22);

        titleLabel.setBounds (area.removeFromTop (24));
        area.removeFromTop (6);
        blurbLabel.setBounds (area.removeFromTop (44));
        area.removeFromTop (12);
        serialEditor.setBounds (area.removeFromTop (36));
        area.removeFromTop (12);

        auto buttonRow = area.removeFromTop (36);
        activateButton.setBounds (buttonRow.removeFromLeft (buttonRow.getWidth() / 2 - 6));
        demoButton.setBounds (buttonRow.withTrimmedLeft (12));

        area.removeFromTop (10);
        statusLabel.setBounds (area.removeFromTop (20));
        buyLink.setBounds (area.removeFromTop (24));
    }

private:
    juce::Rectangle<int> panelBounds() const
    {
        const auto width = juce::jmin (460, getWidth() - 40);
        const auto height = juce::jmin (330, getHeight() - 40);
        return getLocalBounds().withSizeKeepingCentre (juce::jmax (width, 200),
                                                       juce::jmax (height, 200));
    }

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
                                                 success ? DjddColours::accent
                                                         : DjddColours::muted);

                if (success && safeThis->onActivated != nullptr)
                    safeThis->onActivated();
            });
    }

    DjddProcessor& processor;
    juce::Label titleLabel;
    juce::Label blurbLabel;
    juce::TextEditor serialEditor;
    juce::TextButton activateButton;
    juce::TextButton demoButton;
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
    setResizable (true, true);
    setResizeLimits (480, 320, 1600, 1200);

    overlay->onContinueDemo = [this]
    {
        overlayDismissed = true;
        overlay->setVisible (false);
    };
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

DjddEditorBase::~DjddEditorBase()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

juce::Rectangle<int> DjddEditorBase::contentArea()
{
    constexpr int headerHeight = 66;
    constexpr int footerHeight = 26;
    constexpr int margin = 16;

    return { margin,
             headerHeight + 10,
             juce::jmax (0, getWidth() - margin * 2),
             juce::jmax (0, getHeight() - headerHeight - footerHeight - 20) };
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
    auto header = getLocalBounds().removeFromTop (66).reduced (margin, 0);

    // DJDD logo, amber, left.
    g.setColour (accent);
    g.setFont (juce::FontOptions (26.0f).withStyle ("Bold"));
    g.drawText ("DJDD", header.removeFromLeft (104),
                juce::Justification::centredLeft, false);

    // Product title + subtitle.
    auto titleArea = header;
    g.setColour (text);
    g.setFont (juce::FontOptions (19.0f).withStyle ("Bold"));
    g.drawText (title.toUpperCase(), titleArea.removeFromTop (38),
                juce::Justification::bottomLeft, false);

    g.setColour (muted);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (subtitle, titleArea,
                juce::Justification::topLeft, false);

    // Amber rule under the header.
    g.setColour (accent.withAlpha (0.75f));
    g.fillRect (margin, 66, getWidth() - margin * 2, 2);

    // Footer.
    auto footer = getLocalBounds().removeFromBottom (26).reduced (margin, 0);
    g.setColour (muted.withAlpha (0.8f));
    g.setFont (juce::FontOptions (10.0f).withStyle ("Bold"));
    g.drawText ("DJDD", footer, juce::Justification::centredRight, false);
    g.drawText (djddProcessor.license.isActivated() ? "LICENSED" : "DEMO",
                footer, juce::Justification::centredLeft, false);

    // Keep the overlay covering the window even if a subclass resized()
    // does not call DjddEditorBase::resized().
    if (overlay->getBounds() != getLocalBounds())
        overlay->setBounds (getLocalBounds());
}

void DjddEditorBase::resized()
{
    overlay->setBounds (getLocalBounds());
    overlay->toFront (false);
}

void DjddEditorBase::timerCallback()
{
    refreshOverlayVisibility();
}

void DjddEditorBase::refreshOverlayVisibility()
{
    const bool shouldShow = ! djddProcessor.license.isActivated() && ! overlayDismissed;

    if (overlay->isVisible() != shouldShow)
    {
        overlay->setVisible (shouldShow);

        if (shouldShow)
            overlay->toFront (false);

        repaint();
    }
}
