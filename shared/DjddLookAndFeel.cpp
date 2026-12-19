#include "DjddLookAndFeel.h"

#include <cmath>

//==============================================================================
DjddLookAndFeel::DjddLookAndFeel()
{
    using namespace DjddColours;

    setColour (juce::ResizableWindow::backgroundColourId, background);
    setColour (juce::DocumentWindow::backgroundColourId, background);

    setColour (juce::Label::textColourId, text);
    setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);

    setColour (juce::Slider::backgroundColourId, panel);
    setColour (juce::Slider::thumbColourId, accent);
    setColour (juce::Slider::trackColourId, accent);
    setColour (juce::Slider::rotarySliderFillColourId, accent);
    setColour (juce::Slider::rotarySliderOutlineColourId, border);
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::Slider::textBoxBackgroundColourId, panel);
    setColour (juce::Slider::textBoxOutlineColourId, border);

    setColour (juce::TextButton::buttonColourId, panelLight);
    setColour (juce::TextButton::buttonOnColourId, accent);
    setColour (juce::TextButton::textColourOffId, text);
    setColour (juce::TextButton::textColourOnId, background);

    setColour (juce::ComboBox::backgroundColourId, panelLight);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::outlineColourId, border);
    setColour (juce::ComboBox::buttonColourId, panelLight);
    setColour (juce::ComboBox::arrowColourId, accent);

    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
    setColour (juce::PopupMenu::highlightedTextColourId, background);
    setColour (juce::PopupMenu::headerTextColourId, muted);

    setColour (juce::ToggleButton::textColourId, text);
    setColour (juce::ToggleButton::tickColourId, accent);
    setColour (juce::ToggleButton::tickDisabledColourId, muted);

    setColour (juce::TextEditor::backgroundColourId, panel);
    setColour (juce::TextEditor::textColourId, text);
    setColour (juce::TextEditor::highlightColourId, accent.withAlpha (0.45f));
    setColour (juce::TextEditor::highlightedTextColourId, text);
    setColour (juce::TextEditor::outlineColourId, border);
    setColour (juce::TextEditor::focusedOutlineColourId, accent);
    setColour (juce::CaretComponent::caretColourId, accent);

    setColour (juce::HyperlinkButton::textColourId, accent);
}

//==============================================================================
juce::Font DjddLookAndFeel::getLabelFont (juce::Label& label)
{
    return label.getFont();
}

juce::Font DjddLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return juce::FontOptions (juce::jmin (14.0f, static_cast<float> (buttonHeight) * 0.55f))
               .withStyle ("Bold");
}

juce::Font DjddLookAndFeel::getComboBoxFont (juce::ComboBox&)
{
    return juce::FontOptions (13.0f);
}

juce::Font DjddLookAndFeel::getPopupMenuFont()
{
    return juce::FontOptions (13.0f);
}

//==============================================================================
void DjddLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                        float sliderPosProportional, float rotaryStartAngle,
                                        float rotaryEndAngle, juce::Slider& slider)
{
    using namespace DjddColours;

    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
    const auto diameter = juce::jmin (bounds.getWidth(), bounds.getHeight());
    const auto centre = bounds.getCentre();
    const auto radius = diameter * 0.5f;
    const auto angle = rotaryStartAngle
                     + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
    const bool enabled = slider.isEnabled();

    // Tick ring.
    constexpr int numTicks = 11;
    g.setColour ((enabled ? muted : muted.withAlpha (0.4f)).withAlpha (0.55f));

    for (int i = 0; i < numTicks; ++i)
    {
        const auto tickAngle = rotaryStartAngle
                             + (rotaryEndAngle - rotaryStartAngle)
                                   * static_cast<float> (i) / static_cast<float> (numTicks - 1);
        const auto inner = centre.getPointOnCircumference (radius * 0.94f, tickAngle);
        const auto outer = centre.getPointOnCircumference (radius * 1.0f, tickAngle);
        g.drawLine ({ inner, outer }, i == 0 || i == numTicks - 1 ? 1.6f : 1.0f);
    }

    // Value arc (background track, then amber fill up to the position).
    const auto arcRadius = radius * 0.84f;
    const auto arcThickness = juce::jmax (2.5f, radius * 0.09f);
    juce::Path trackArc;
    trackArc.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                            rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (border);
    g.strokePath (trackArc, juce::PathStrokeType (arcThickness,
                                                  juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::rounded));

    if (sliderPosProportional > 0.001f)
    {
        juce::Path valueArc;
        valueArc.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                                rotaryStartAngle, angle, true);
        g.setColour (enabled ? accent : accentDim);
        g.strokePath (valueArc, juce::PathStrokeType (arcThickness,
                                                      juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
    }

    // Knob body: soft vertical gradient with a hairline rim.
    const auto bodyRadius = radius * 0.68f;
    const auto bodyBounds = juce::Rectangle<float> (bodyRadius * 2.0f, bodyRadius * 2.0f)
                                .withCentre (centre);

    juce::ColourGradient bodyGradient (panelLight.brighter (0.08f), centre.x, bodyBounds.getY(),
                                       panel.darker (0.25f), centre.x, bodyBounds.getBottom(),
                                       false);
    g.setGradientFill (bodyGradient);
    g.fillEllipse (bodyBounds);
    g.setColour (border.brighter (0.15f));
    g.drawEllipse (bodyBounds.reduced (0.5f), 1.0f);

    // Pointer line from near the centre to the rim.
    const auto pointerInner = centre.getPointOnCircumference (bodyRadius * 0.35f, angle);
    const auto pointerOuter = centre.getPointOnCircumference (bodyRadius * 0.88f, angle);
    g.setColour (enabled ? text : muted);
    g.drawLine ({ pointerInner, pointerOuter }, juce::jmax (2.0f, radius * 0.07f));

    // Centre cap.
    const auto capRadius = juce::jmax (2.0f, radius * 0.09f);
    g.setColour (enabled ? accent : accentDim);
    g.fillEllipse (juce::Rectangle<float> (capRadius * 2.0f, capRadius * 2.0f).withCentre (centre));
}

//==============================================================================
void DjddLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                            const juce::Colour& backgroundColour,
                                            bool shouldDrawButtonAsHighlighted,
                                            bool shouldDrawButtonAsDown)
{
    using namespace DjddColours;

    auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    auto colour = backgroundColour;

    if (button.getToggleState())
        colour = accent;
    else if (shouldDrawButtonAsDown)
        colour = colour.brighter (0.18f);
    else if (shouldDrawButtonAsHighlighted)
        colour = colour.brighter (0.09f);

    if (! button.isEnabled())
        colour = colour.withAlpha (0.45f);

    g.setColour (colour);
    g.fillRoundedRectangle (bounds, 6.0f);
    g.setColour (button.getToggleState() ? accentDim : border);
    g.drawRoundedRectangle (bounds, 6.0f, 1.0f);
}

void DjddLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button,
                                      bool shouldDrawButtonAsHighlighted,
                                      bool shouldDrawButtonAsDown)
{
    using namespace DjddColours;
    juce::ignoreUnused (shouldDrawButtonAsHighlighted, shouldDrawButtonAsDown);

    auto colour = button.getToggleState()
                      ? background
                      : button.findColour (juce::TextButton::textColourOffId);

    if (! button.isEnabled())
        colour = colour.withAlpha (0.5f);

    g.setColour (colour);
    g.setFont (getTextButtonFont (button, button.getHeight()));
    g.drawFittedText (button.getButtonText().toUpperCase(),
                      button.getLocalBounds().reduced (6, 2),
                      juce::Justification::centred, 1);
}

//==============================================================================
void DjddLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                                    int buttonX, int buttonY, int buttonW, int buttonH,
                                    juce::ComboBox& comboBox)
{
    using namespace DjddColours;
    juce::ignoreUnused (buttonX, buttonY, buttonH);

    auto bounds = juce::Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);
    auto colour = comboBox.findColour (juce::ComboBox::backgroundColourId);

    if (isButtonDown)
        colour = colour.brighter (0.15f);
    if (! comboBox.isEnabled())
        colour = colour.withAlpha (0.45f);

    g.setColour (colour);
    g.fillRoundedRectangle (bounds, 6.0f);
    g.setColour (border);
    g.drawRoundedRectangle (bounds, 6.0f, 1.0f);

    // Amber chevron on the right.
    const auto arrowCentreX = static_cast<float> (width - buttonW / 2);
    const auto arrowCentreY = static_cast<float> (height) * 0.5f;
    const auto arrowSize = juce::jmin (7.0f, static_cast<float> (height) * 0.28f);

    juce::Path chevron;
    chevron.startNewSubPath (arrowCentreX - arrowSize * 0.7f, arrowCentreY - arrowSize * 0.35f);
    chevron.lineTo (arrowCentreX, arrowCentreY + arrowSize * 0.45f);
    chevron.lineTo (arrowCentreX + arrowSize * 0.7f, arrowCentreY - arrowSize * 0.35f);

    g.setColour (comboBox.isEnabled() ? accent : muted);
    g.strokePath (chevron, juce::PathStrokeType (1.8f,
                                                 juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
}

//==============================================================================
void DjddLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                                        bool shouldDrawButtonAsHighlighted,
                                        bool shouldDrawButtonAsDown)
{
    using namespace DjddColours;
    juce::ignoreUnused (shouldDrawButtonAsDown);

    const auto bounds = button.getLocalBounds().toFloat();
    const bool on = button.getToggleState();
    const bool enabled = button.isEnabled();

    // Pill switch on the left.
    const auto pillHeight = juce::jmin (20.0f, bounds.getHeight() - 4.0f);
    const auto pillWidth = pillHeight * 1.9f;
    const auto pill = juce::Rectangle<float> (bounds.getX() + 2.0f,
                                              bounds.getCentreY() - pillHeight * 0.5f,
                                              pillWidth, pillHeight);

    auto pillColour = on ? accent : panelLight;
    if (shouldDrawButtonAsHighlighted && enabled)
        pillColour = pillColour.brighter (0.1f);
    if (! enabled)
        pillColour = pillColour.withAlpha (0.45f);

    g.setColour (pillColour);
    g.fillRoundedRectangle (pill, pillHeight * 0.5f);
    g.setColour (on ? accentDim : border);
    g.drawRoundedRectangle (pill, pillHeight * 0.5f, 1.0f);

    const auto thumbDiameter = pillHeight - 6.0f;
    const auto thumbX = on ? pill.getRight() - thumbDiameter - 3.0f
                           : pill.getX() + 3.0f;
    g.setColour (on ? background : muted);
    g.fillEllipse (thumbX, pill.getCentreY() - thumbDiameter * 0.5f,
                   thumbDiameter, thumbDiameter);

    // Label text beside the pill.
    auto textBounds = bounds.withTrimmedLeft (pillWidth + 10.0f);
    g.setColour (enabled ? text : muted);
    g.setFont (juce::FontOptions (12.0f).withStyle ("Bold"));
    g.drawFittedText (button.getButtonText().toUpperCase(),
                      textBounds.toNearestInt(),
                      juce::Justification::centredLeft, 1);
}

//==============================================================================
void DjddLookAndFeel::drawTextEditorOutline (juce::Graphics& g, int width, int height,
                                             juce::TextEditor& textEditor)
{
    using namespace DjddColours;

    auto bounds = juce::Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);
    g.setColour (textEditor.hasKeyboardFocus (true) ? accent : border);
    g.drawRoundedRectangle (bounds, 6.0f, 1.0f);
}
