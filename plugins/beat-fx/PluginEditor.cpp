#include "PluginEditor.h"

#include <cmath>

namespace
{
// Panel palette, after the DJM hardware layout: flat dark panel,
// printed white labels, amber LCD / accents, Pioneer blue for ON/OFF.
const juce::Colour panelTop    { 0xff212127 };
const juce::Colour panelBottom { 0xff16161b };
const juce::Colour printWhite  { 0xfff4f4f6 };
const juce::Colour printMuted  { 0xff9a9aa3 };
const juce::Colour amber       { 0xfff5a84a };
const juce::Colour lcdAmber    { 0xffffb84d };
const juce::Colour pioneerBlue { 0xff2e9bff };

constexpr float rotaryStart = juce::MathConstants<float>::pi * 1.25f; // bottom-left
constexpr float rotaryEnd   = juce::MathConstants<float>::pi * 2.75f; // bottom-right

juce::Point<float> polar (juce::Point<float> centre, float radius, float angle)
{
    // JUCE rotary convention: angle 0 (2*pi here) is straight up.
    return { centre.x + radius * std::sin (angle),
             centre.y - radius * std::cos (angle) };
}

juce::Font printedFont (float size, bool bold, float kerning = 0.0f)
{
    auto font = juce::Font (juce::FontOptions (size).withStyle (bold ? "Bold" : "Regular"));
    font.setExtraKerningFactor (kerning);
    return font;
}

// Flat panel: subtle vertical gradient, hairline border, soft shadow.
// No texture, screws or sheen -- a clean digital rendering of the
// hardware layout, Serum-style.
void paintFaceplate (juce::Graphics& g, juce::Rectangle<int> panelInt)
{
    const auto panel = panelInt.toFloat();

    for (int i = 3; i >= 1; --i)
    {
        g.setColour (juce::Colours::black.withAlpha (0.10f));
        g.fillRoundedRectangle (panel.expanded ((float) i * 1.5f)
                                      .translated (0.0f, (float) i), 12.0f);
    }

    juce::ColourGradient face (panelTop, panel.getX(), panel.getY(),
                               panelBottom, panel.getX(), panel.getBottom(), false);
    g.setGradientFill (face);
    g.fillRoundedRectangle (panel, 10.0f);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawRoundedRectangle (panel.reduced (0.5f), 10.0f, 1.0f);
}

void paintSeparator (juce::Graphics& g, juce::Rectangle<int> panel, float y)
{
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.fillRect (panel.getX() + 18.0f, y, panel.getWidth() - 36.0f, 1.0f);
}

juce::StringArray choiceNames (juce::AudioProcessorValueTreeState& apvts,
                               const juce::String& paramId)
{
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (paramId)))
        return choice->choices;
    return {};
}

juce::String signedPercent (double value)
{
    const int rounded = juce::roundToInt (value);
    return (rounded > 0 ? "+" : "") + juce::String (rounded) + "%";
}

juce::String decibels (double value)
{
    if (value <= -59.95)
        return juce::String::fromUTF8 ("-\xe2\x88\x9e dB");
    return (value > 0.05 ? "+" : "") + juce::String (value, 1) + " dB";
}
} // namespace

namespace djdd_beat_fx_editor
{

//==============================================================================
void PioneerKnobLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y,
                                               int width, int height,
                                               float sliderPosProportional,
                                               float rotaryStartAngle,
                                               float rotaryEndAngle,
                                               juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
    const auto centre = bounds.getCentre();
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 2.0f;
    const bool active = slider.isMouseOverOrDragging();

    // Value arc just outside the knob body.
    const int arcMode = (int) slider.getProperties().getWithDefault ("arcMode", 0);
    if (arcMode != 0)
    {
        const auto arcColour = juce::Colour ((juce::uint32) (int)
            slider.getProperties().getWithDefault ("arcColour", (int) amber.getARGB()));
        const float arcR = radius + 1.5f;
        auto arcPath = [&] (float from, float to)
        {
            juce::Path path;
            path.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, from, to, true);
            return path;
        };
        // Track.
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.strokePath (arcPath (rotaryStartAngle, rotaryEndAngle),
                      juce::PathStrokeType (3.0f, juce::PathStrokeType::curved,
                                            juce::PathStrokeType::rounded));
        const float valueAngle = rotaryStartAngle
            + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
        const float fromAngle = arcMode == 1
            ? (rotaryStartAngle + rotaryEndAngle) * 0.5f   // bipolar: from centre
            : rotaryStartAngle;                            // unipolar: from min
        if (std::abs (valueAngle - fromAngle) > 0.01f)
        {
            g.setColour (arcColour);
            g.strokePath (arcPath (juce::jmin (fromAngle, valueAngle),
                                   juce::jmax (fromAngle, valueAngle)),
                          juce::PathStrokeType (3.0f, juce::PathStrokeType::curved,
                                                juce::PathStrokeType::rounded));
        }
    }

    // Flat knob: soft shadow, solid body, flat face, hairline borders.
    // No metal ring, knurling or recessed cap.
    const float bodyR = radius - juce::jmax (3.0f, radius * 0.06f);
    for (int i = 2; i >= 1; --i)
    {
        g.setColour (juce::Colours::black.withAlpha (0.14f));
        const float r = bodyR + (float) i * 1.5f;
        g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f)
                           .withCentre (centre.translated (0.0f, 2.0f + (float) i)));
    }
    g.setColour (juce::Colour (active ? 0xff2e2e36 : 0xff26262e));
    g.fillEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre));
    g.setColour (juce::Colours::white.withAlpha (active ? 0.22f : 0.13f));
    g.drawEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre), 1.0f);

    const float capR = bodyR * 0.74f;
    g.setColour (juce::Colour (active ? 0xff34343e : 0xff2d2d35));
    g.fillEllipse (juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (centre));
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawEllipse (juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (centre), 1.0f);

    // Flat pointer line, face to rim.
    const float angle = rotaryStartAngle
                        + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
    juce::Path pointer;
    pointer.startNewSubPath (polar (centre, capR * 0.30f, angle));
    pointer.lineTo (polar (centre, bodyR - radius * 0.14f, angle));
    g.setColour (printWhite);
    g.strokePath (pointer,
                  juce::PathStrokeType (juce::jmax (2.5f, radius * 0.06f),
                                        juce::PathStrokeType::curved,
                                        juce::PathStrokeType::rounded));
}

//==============================================================================
HardwareKnob::HardwareKnob (juce::AudioProcessorValueTreeState& apvts,
                            const juce::String& paramId,
                            const juce::String& label,
                            Options optionsIn)
    : options (std::move (optionsIn)), name (label)
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setRotaryParameters (rotaryStart, rotaryEnd, true);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setMouseDragSensitivity (280); // full travel in 280 px; Shift = fine
    slider.setVelocityModeParameters (0.6, 1, 0.0, false);
    slider.setPopupDisplayEnabled (false, false, nullptr);
    slider.setName (label);
    slider.setTitle (label);
    slider.setTooltip (label + " - drag vertically, Shift for fine, double-click to reset");
    slider.setLookAndFeel (&lookAndFeel);
    slider.getProperties().set ("arcMode", options.arcMode);
    slider.getProperties().set ("arcColour", (int) options.arcColour.getARGB());

    if (auto* parameter = apvts.getParameter (paramId))
    {
        slider.setDoubleClickReturnValue (true,
            parameter->convertFrom0to1 (parameter->getDefaultValue()));
        attachment = std::make_unique<juce::SliderParameterAttachment> (*parameter, slider);
        attachment->sendInitialUpdate();
    }

    slider.onValueChange = [this]
    {
        // Centre detent: gentle snap while the user is dragging.
        if (options.centreDetent && slider.isMouseButtonDown())
        {
            const double value = slider.getValue();
            if (value != options.detentValue
                && std::abs (value - options.detentValue) < options.detentWidth)
                slider.setValue (options.detentValue, juce::sendNotificationSync);
        }
        repaint();
    };

    addAndMakeVisible (slider);
}

HardwareKnob::~HardwareKnob()
{
    slider.setLookAndFeel (nullptr);
}

void HardwareKnob::resized()
{
    auto area = getLocalBounds();
    const int labelH = juce::jlimit (16, 24, area.getHeight() / 8);
    const int scaleH = 20;
    labelBounds = area.removeFromTop (labelH);
    scaleBounds = area.removeFromBottom (scaleH);

    const int knobSize = juce::jmin (area.getWidth() - 28, area.getHeight() - 2);
    knobBounds = juce::Rectangle<int> (knobSize, knobSize)
                     .withCentre ({ area.getCentreX(), area.getCentreY() });
    slider.setBounds (knobBounds);
}

void HardwareKnob::paint (juce::Graphics& g)
{
    const auto centre = knobBounds.toFloat().getCentre();
    const float knobR = (float) knobBounds.getWidth() * 0.5f;

    g.setColour (printWhite);
    g.setFont (printedFont (juce::jlimit (11.0f, 16.0f, knobR * 0.24f), true, 0.16f));
    g.drawText (name, labelBounds, juce::Justification::centred, false);

    // Tick ring over the 270-degree travel; longer at the ends, accent
    // marker at the detent position.
    constexpr int numTicks = 11;
    const double range = slider.getMaximum() - slider.getMinimum();
    const float detentProp = range > 0.0
        ? (float) ((options.detentValue - slider.getMinimum()) / range) : 0.5f;
    for (int i = 0; i < numTicks; ++i)
    {
        const float proportion = (float) i / (float) (numTicks - 1);
        const float angle = rotaryStart + proportion * (rotaryEnd - rotaryStart);
        const bool isDetent = options.centreDetent
                              && std::abs (proportion - detentProp) < 0.01f;
        const bool isEnd = (i == 0 || i == numTicks - 1);
        const float inner = knobR + 4.0f;
        const float outer = inner + (isDetent ? 8.0f : (isEnd ? 7.0f : 4.5f));
        g.setColour (isDetent ? options.arcColour
                              : printWhite.withAlpha (isEnd ? 0.80f : 0.32f));
        g.drawLine ({ polar (centre, inner, angle), polar (centre, outer, angle) },
                    isDetent || isEnd ? 1.8f : 1.1f);
    }

    // MIN / MAX print at the bottom corners of the knob.
    const float scaleFontSize = juce::jlimit (9.5f, 12.5f, knobR * 0.20f);
    g.setFont (printedFont (scaleFontSize, true, 0.06f));
    g.setColour (printMuted);
    auto leftScale = scaleBounds.withX (knobBounds.getX() - 8)
                                .withWidth (knobBounds.getWidth() / 2);
    auto rightScale = scaleBounds.withX (knobBounds.getCentreX())
                                 .withWidth (knobBounds.getWidth() / 2 + 8);
    g.drawText (options.minLabel, leftScale, juce::Justification::centredLeft, false);
    g.drawText (options.maxLabel, rightScale, juce::Justification::centredRight, false);

    // Value readout pill, centred between the scale prints.
    if (options.formatValue != nullptr)
    {
        const auto text = options.formatValue (slider.getValue());
        g.setFont (printedFont (11.5f, true, 0.03f));
        const int pillW = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text) + 18;
        auto pill = juce::Rectangle<int> (pillW, 19)
                        .withCentre ({ scaleBounds.getCentreX(), scaleBounds.getCentreY() })
                        .toFloat();
        g.setColour (juce::Colour (0xff141419));
        g.fillRoundedRectangle (pill, 5.0f);
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawRoundedRectangle (pill.reduced (0.5f), 5.0f, 1.0f);
        g.setColour (options.arcColour);
        g.drawText (text, pill.toNearestInt(), juce::Justification::centred, false);
    }
}

//==============================================================================
BacklitButton::BacklitButton (const juce::String& text, juce::Colour litColourIn,
                              Glyph glyphIn)
    : juce::Button (text), litColour (litColourIn), glyph (glyphIn)
{
    setButtonText (text);
    setName (text);
    setTitle (text);
}

void BacklitButton::setLit (bool shouldBeLit)
{
    if (lit != shouldBeLit)
    {
        lit = shouldBeLit;
        repaint();
    }
}

void BacklitButton::setGlowPulse (float pulse01)
{
    if (std::abs (glowPulse - pulse01) > 0.01f)
    {
        glowPulse = pulse01;
        repaint();
    }
}

void BacklitButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const bool isLit = lit || getToggleState();
    auto area = getLocalBounds().toFloat().reduced (1.5f);
    if (down)
        area.translate (0.0f, 1.0f);
    const float corner = juce::jmin (7.0f, area.getHeight() * 0.22f);

    // Subtle glow when lit (two flat layers, no halo stack).
    if (isLit)
    {
        g.setColour (litColour.withAlpha (0.07f * glowPulse));
        g.fillRoundedRectangle (area.expanded (5.0f), corner + 5.0f);
        g.setColour (litColour.withAlpha (0.10f * glowPulse));
        g.fillRoundedRectangle (area.expanded (2.5f), corner + 2.5f);
    }

    // Flat key: solid lit colour, solid dim grey when off, hairline
    // border. No bevel, gradient cap or moulded plastic.
    const auto fillColour = isLit ? (down ? litColour.darker (0.15f) : litColour)
                                  : juce::Colour (highlighted ? 0xff2c2c33 : 0xff24242a);
    g.setColour (fillColour);
    g.fillRoundedRectangle (area, corner);
    g.setColour (juce::Colours::white.withAlpha (isLit ? 0.28f
                                                         : (highlighted ? 0.16f : 0.09f)));
    g.drawRoundedRectangle (area.reduced (0.5f), corner, 1.0f);

    // Flat LED dot near the top edge.
    const auto ledCentre = juce::Point<float> (area.getCentreX(), area.getY() + 7.0f);
    g.setColour (isLit ? juce::Colours::white
                       : litColour.withAlpha (0.40f));
    g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (ledCentre));

    // Legend.
    const auto legendColour = isLit ? juce::Colours::white
                                    : printWhite.withAlpha (highlighted ? 1.0f : 0.82f);
    if (glyph != Glyph::none)
    {
        const float cx = area.getCentreX();
        const float cy = area.getCentreY() + 4.0f;
        const float w = 6.0f, h = 9.0f;
        juce::Path triangle;
        if (glyph == Glyph::left)
        {
            triangle.startNewSubPath (cx + w * 0.5f, cy - h * 0.5f);
            triangle.lineTo (cx - w * 0.5f, cy);
            triangle.lineTo (cx + w * 0.5f, cy + h * 0.5f);
        }
        else
        {
            triangle.startNewSubPath (cx - w * 0.5f, cy - h * 0.5f);
            triangle.lineTo (cx + w * 0.5f, cy);
            triangle.lineTo (cx - w * 0.5f, cy + h * 0.5f);
        }
        triangle.closeSubPath();
        g.setColour (legendColour);
        g.fillPath (triangle);
    }
    else
    {
        g.setColour (legendColour);
        g.setFont (printedFont (fontSize, true, 0.05f));
        g.drawText (getButtonText(),
                    area.withTrimmedTop (9.0f).toNearestInt(),
                    juce::Justification::centred, false);
    }
}

//==============================================================================
EffectSelector::EffectSelector (juce::AudioProcessorValueTreeState& apvtsIn,
                                const juce::String& paramIdIn)
    : apvts (apvtsIn), paramId (paramIdIn), names (choiceNames (apvtsIn, paramIdIn))
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setRotaryParameters (rotaryStart, rotaryEnd, true);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setMouseDragSensitivity (220);
    slider.setPopupDisplayEnabled (false, false, nullptr);
    slider.setName ("BEAT FX selector");
    slider.setTitle ("BEAT FX selector");
    slider.setTooltip ("Effect selector - drag, scroll, or click a printed name");
    slider.setLookAndFeel (&lookAndFeel);
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);

    if (auto* parameter = apvts.getParameter (paramId))
    {
        slider.setDoubleClickReturnValue (true,
            parameter->convertFrom0to1 (parameter->getDefaultValue()));
        attachment = std::make_unique<juce::SliderParameterAttachment> (*parameter, slider);
        attachment->sendInitialUpdate();
    }
}

EffectSelector::~EffectSelector()
{
    slider.setLookAndFeel (nullptr);
}

void EffectSelector::resized()
{
    const int knobSize = juce::jmin (getWidth(), getHeight()) * 42 / 100;
    knobBounds = juce::Rectangle<int> (knobSize, knobSize)
                     .withCentre (getLocalBounds().getCentre());
    slider.setBounds (knobBounds);
}

juce::Rectangle<int> EffectSelector::labelBoundsFor (int index) const
{
    const int count = juce::jmax (1, names.size());
    const float proportion = count > 1 ? (float) index / (float) (count - 1) : 0.5f;
    const float angle = rotaryStart + proportion * (rotaryEnd - rotaryStart);
    const auto centre = getLocalBounds().toFloat().getCentre();
    const float radius = juce::jmin ((float) getWidth(), (float) getHeight()) * 0.5f - 17.0f;
    const auto pos = polar (centre, radius, angle);
    const int labelW = juce::jlimit (52, 78, getWidth() / 3);
    return juce::Rectangle<int> (labelW, 16).withCentre (pos.toInt());
}

void EffectSelector::selectIndex (int index)
{
    if (auto* parameter = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (paramId)))
    {
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (
            parameter->convertTo0to1 ((float) juce::jlimit (0, names.size() - 1, index)));
        parameter->endChangeGesture();
    }
}

void EffectSelector::mouseDown (const juce::MouseEvent& event)
{
    // Clicking a printed effect name selects it, like tapping the
    // print around the hardware selector.
    for (int i = 0; i < names.size(); ++i)
    {
        if (labelBoundsFor (i).expanded (2, 3).contains (event.getPosition()))
        {
            selectIndex (i);
            return;
        }
    }
    juce::Component::mouseDown (event);
}

void EffectSelector::paint (juce::Graphics& g)
{
    const int selected = juce::roundToInt (slider.getValue());
    const auto centre = getLocalBounds().toFloat().getCentre();
    const float dotRadius = (float) knobBounds.getWidth() * 0.5f + 9.0f;

    for (int i = 0; i < names.size(); ++i)
    {
        const float proportion = names.size() > 1
            ? (float) i / (float) (names.size() - 1) : 0.5f;
        const float angle = rotaryStart + proportion * (rotaryEnd - rotaryStart);
        const bool isSelected = (i == selected);

        // Detent dot between knob and printed name.
        const auto dot = polar (centre, dotRadius, angle);
        if (isSelected)
        {
            g.setColour (amber.withAlpha (0.16f));
            g.fillEllipse (juce::Rectangle<float> (11.0f, 11.0f).withCentre (dot));
        }
        g.setColour (isSelected ? amber : printWhite.withAlpha (0.35f));
        g.fillEllipse (juce::Rectangle<float> (isSelected ? 6.0f : 4.0f,
                                               isSelected ? 6.0f : 4.0f).withCentre (dot));

        g.setColour (isSelected ? amber : printMuted);
        g.setFont (printedFont (isSelected ? 10.5f : 9.5f, true, 0.04f));
        g.drawText (names[i].toUpperCase(), labelBoundsFor (i),
                    juce::Justification::centred, false);
    }
}

} // namespace djdd_beat_fx_editor

//==============================================================================
DjddBeatFxEditor::DjddBeatFxEditor (DjddBeatFxProcessor& processor)
    : DjddEditorBase (processor, "DJM Beat FX", "Tempo-synced Beat FX - centre LEVEL/DEPTH = off"),
      beatProcessor (processor),
      effectSelector (processor.apvts, "effect"),
      amountKnob (processor.apvts, "amount", "LEVEL/DEPTH",
                  { "MIN", "MAX", amber, 1, true, 0.0, 2.0, signedPercent }),
      outputKnob (processor.apvts, "output", "OUTPUT",
                  { "-inf", "+6", printWhite, 2, false, 0.0, 0.0, decibels }),
      effectNames (choiceNames (processor.apvts, "effect")),
      beatNames (choiceNames (processor.apvts, "beat"))
{
    addAndMakeVisible (effectSelector);
    addAndMakeVisible (amountKnob);
    addAndMakeVisible (outputKnob);

    // BEAT fraction buttons: flat backlit keys, amber when selected.
    beatPrevButton = std::make_unique<BacklitButton> ("BEAT -", amber,
                                                      BacklitButton::Glyph::left);
    beatNextButton = std::make_unique<BacklitButton> ("BEAT +", amber,
                                                      BacklitButton::Glyph::right);
    beatPrevButton->setTooltip ("Previous beat fraction");
    beatNextButton->setTooltip ("Next beat fraction");
    beatPrevButton->onClick = [this] { setChoiceIndex ("beat", choiceIndex ("beat") - 1); };
    beatNextButton->onClick = [this] { setChoiceIndex ("beat", choiceIndex ("beat") + 1); };
    addAndMakeVisible (*beatPrevButton);
    addAndMakeVisible (*beatNextButton);

    for (int i = 0; i < (int) beatButtons.size(); ++i)
    {
        const auto label = i < beatNames.size() ? beatNames[i] : juce::String (i);
        beatButtons[(size_t) i] = std::make_unique<BacklitButton> (label, amber);
        beatButtons[(size_t) i]->setFontSize (11.5f);
        beatButtons[(size_t) i]->setTooltip ("Beat fraction " + label);
        beatButtons[(size_t) i]->onClick = [this, i] { setChoiceIndex ("beat", i); };
        addAndMakeVisible (*beatButtons[(size_t) i]);
    }

    // FX FREQUENCY buttons, LOW / MID / HI left to right like the
    // hardware, bound directly to the bool parameters so host
    // automation lights them.
    const char* bandIds[3] = { "low", "mid", "high" };
    const char* bandLabels[3] = { "LOW", "MID", "HI" };
    for (int i = 0; i < 3; ++i)
    {
        bandButtons[(size_t) i] = std::make_unique<BacklitButton> (bandLabels[i], pioneerBlue);
        bandButtons[(size_t) i]->setFontSize (13.0f);
        bandButtons[(size_t) i]->setClickingTogglesState (true);
        bandButtons[(size_t) i]->setTooltip (
            juce::String ("FX FREQUENCY ") + bandLabels[i]
            + " - apply the effect to the " + juce::String (bandLabels[i]).toLowerCase() + " band");
        addAndMakeVisible (*bandButtons[(size_t) i]);

        if (auto* parameter = processor.apvts.getParameter (bandIds[i]))
        {
            bandAttachments[(size_t) i] =
                std::make_unique<juce::ButtonParameterAttachment> (*parameter,
                                                                   *bandButtons[(size_t) i]);
            bandAttachments[(size_t) i]->sendInitialUpdate();
        }
    }

    // The big blue ON/OFF button. No parameter exists for it: it parks
    // amount at centre-off and restores the last non-zero value.
    onOffButton = std::make_unique<BacklitButton> ("ON/OFF", pioneerBlue);
    onOffButton->setFontSize (15.0f);
    onOffButton->setTooltip ("ON/OFF - parks LEVEL/DEPTH at centre-off, "
                             "press again to restore the last value");
    onOffButton->onClick = [this] { toggleOnOff(); };
    addAndMakeVisible (*onOffButton);

    if (const float amount = floatValue ("amount"); amount != 0.0f)
        lastAmount = amount;

    for (const char* id : { "effect", "beat", "amount", "high", "mid", "low", "output" })
        beatProcessor.apvts.addParameterListener (id, this);
    refreshFromParameters();

    // Tall panel, like the Beat FX strip on the right of the mixer.
    setResizable (true, true);
    setResizeLimits (400, 590, 620, 920);
    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio (460.0 / 680.0);
    setSize (460, 680);

    pollTimer.onTick = [this] { onTimerTick(); };
    pollTimer.startTimerHz (4); // BPM display, ON/OFF blink, automation poll
}

DjddBeatFxEditor::~DjddBeatFxEditor()
{
    pollTimer.stopTimer();
    cancelPendingUpdate();
    for (const char* id : { "effect", "beat", "amount", "high", "mid", "low", "output" })
        beatProcessor.apvts.removeParameterListener (id, this);
}

int DjddBeatFxEditor::choiceIndex (const juce::String& paramId) const
{
    if (auto* value = beatProcessor.apvts.getRawParameterValue (paramId))
        return juce::roundToInt (value->load());
    return 0;
}

float DjddBeatFxEditor::floatValue (const juce::String& paramId) const
{
    if (auto* value = beatProcessor.apvts.getRawParameterValue (paramId))
        return value->load();
    return 0.0f;
}

void DjddBeatFxEditor::setChoiceIndex (const juce::String& paramId, int index)
{
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (
            beatProcessor.apvts.getParameter (paramId)))
    {
        const int clamped = juce::jlimit (0, choice->choices.size() - 1, index);
        choice->beginChangeGesture();
        choice->setValueNotifyingHost (choice->convertTo0to1 ((float) clamped));
        choice->endChangeGesture();
    }
}

void DjddBeatFxEditor::setFloatValue (const juce::String& paramId, float value)
{
    if (auto* parameter = dynamic_cast<juce::RangedAudioParameter*> (
            beatProcessor.apvts.getParameter (paramId)))
    {
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
        parameter->endChangeGesture();
    }
}

void DjddBeatFxEditor::toggleOnOff()
{
    const float amount = floatValue ("amount");
    if (amount != 0.0f)
    {
        lastAmount = amount;
        setFloatValue ("amount", 0.0f);
    }
    else
    {
        setFloatValue ("amount", lastAmount != 0.0f ? lastAmount : 50.0f);
    }
}

void DjddBeatFxEditor::parameterChanged (const juce::String&, float)
{
    // May arrive off the message thread (host automation).
    triggerAsyncUpdate();
}

void DjddBeatFxEditor::handleAsyncUpdate()
{
    refreshFromParameters();
}

void DjddBeatFxEditor::onTimerTick()
{
    cachedBpm = (float) beatProcessor.hostBpm();
    blinkPhase = (blinkPhase + 1) % 4;
    refreshFromParameters();
}

void DjddBeatFxEditor::refreshFromParameters()
{
    const int beat = choiceIndex ("beat");
    for (int i = 0; i < (int) beatButtons.size(); ++i)
        beatButtons[(size_t) i]->setLit (i == beat);

    const float amount = floatValue ("amount");
    if (amount != 0.0f)
        lastAmount = amount;

    // Hardware ON/OFF blinks while the effect is engaged.
    onOffButton->setLit (amount != 0.0f);
    onOffButton->setGlowPulse (amount != 0.0f
                                   ? (blinkPhase < 2 ? 1.0f : 0.45f)
                                   : 1.0f);

    repaint(); // LCD + selector print follow the parameters
}

void DjddBeatFxEditor::resized()
{
    DjddEditorBase::resized(); // activation overlay first

    panelBounds = contentArea();
    auto inner = panelBounds.reduced (16, 12);

    headerBounds = inner.removeFromTop (32);
    inner.removeFromTop (6);
    lcdBounds = inner.removeFromTop (66);
    inner.removeFromTop (8);

    // Selector (left) and LEVEL/DEPTH (right).
    auto midRow = inner.removeFromTop (juce::roundToInt (inner.getHeight() * 0.42f));
    effectSelector.setBounds (midRow.removeFromLeft (midRow.getWidth() * 54 / 100));
    amountKnob.setBounds (midRow);
    inner.removeFromTop (4);

    // BEAT fraction row: steppers either side of the nine fractions.
    beatLabelBounds = inner.removeFromTop (18);
    auto beatRow = inner.removeFromTop (44);
    {
        const int gap = 4;
        const int count = 11; // prev + 9 fractions + next
        const int buttonW = (beatRow.getWidth() - gap * (count - 1)) / count;
        auto place = [&] (juce::Component& button)
        {
            button.setBounds (beatRow.removeFromLeft (buttonW));
            beatRow.removeFromLeft (gap);
        };
        place (*beatPrevButton);
        for (auto& button : beatButtons)
            place (*button);
        beatNextButton->setBounds (beatRow);
    }
    inner.removeFromTop (6);

    // FX FREQUENCY + ON/OFF row.
    freqLabelBounds = inner.removeFromTop (18);
    auto freqRow = inner.removeFromTop (50);
    {
        const int gap = 6;
        const int onOffW = freqRow.getWidth() * 28 / 100;
        const int bandW = (freqRow.getWidth() - onOffW - gap * 3) / 3;
        for (auto& button : bandButtons)
        {
            button->setBounds (freqRow.removeFromLeft (bandW));
            freqRow.removeFromLeft (gap);
        }
        onOffButton->setBounds (freqRow);
    }
    inner.removeFromTop (6);

    // Bottom row: OUTPUT trim knob left, tempo status print right.
    outputKnob.setBounds (inner.removeFromLeft (inner.getWidth() * 38 / 100));
    statusBounds = inner;
}

void DjddBeatFxEditor::paint (juce::Graphics& g)
{
    DjddEditorBase::paint (g); // header, footer, background
    paintFaceplate (g, panelBounds);

    // ---- Section header print ----
    g.setColour (printWhite);
    g.setFont (printedFont (19.0f, true, 0.22f));
    g.drawText ("BEAT FX", headerBounds.withTrimmedLeft (6),
                juce::Justification::centredLeft, false);
    g.setColour (printMuted);
    g.setFont (printedFont (10.5f, true, 0.18f));
    g.drawText ("DJM", headerBounds.withTrimmedRight (6),
                juce::Justification::centredRight, false);
    paintSeparator (g, panelBounds, (float) headerBounds.getBottom() + 3.0f);

    // ---- LCD ----
    {
        auto lcd = lcdBounds.toFloat();
        // Flat display: solid dark screen, hairline border, crisp text.
        // No bezel gradient or glass reflection.
        g.setColour (juce::Colour (0xff121216));
        g.fillRoundedRectangle (lcd, 8.0f);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawRoundedRectangle (lcd.reduced (0.5f), 8.0f, 1.0f);

        auto screen = lcd.reduced (5.0f);
        g.setColour (juce::Colour (0xff100c06));
        g.fillRoundedRectangle (screen, 5.0f);
        g.setColour (amber.withAlpha (0.30f));
        g.drawRoundedRectangle (screen.reduced (0.5f), 5.0f, 1.0f);

        const int effect = juce::jlimit (0, effectNames.size() - 1, choiceIndex ("effect"));
        const int beat = juce::jlimit (0, beatNames.size() - 1, choiceIndex ("beat"));
        const float amount = floatValue ("amount");

        auto text = screen.toNearestInt().reduced (12, 6);
        // Effect name, large amber.
        g.setColour (lcdAmber);
        g.setFont (printedFont (25.0f, true, 0.10f));
        g.drawText (effectNames.isEmpty() ? "-" : effectNames[effect].toUpperCase(),
                    text.removeFromTop (30), juce::Justification::centredLeft, false);
        // Beat fraction + BPM + state line.
        g.setFont (printedFont (14.0f, true, 0.06f));
        g.setColour (lcdAmber.withAlpha (0.9f));
        const auto beatText = beatNames.isEmpty() ? "-" : beatNames[beat];
        g.drawText ("BEAT " + beatText, text, juce::Justification::centredLeft, false);
        g.setColour (printWhite.withAlpha (0.92f));
        g.drawText (juce::String (cachedBpm, 1) + " BPM", text,
                    juce::Justification::centred, false);
        g.setColour (amount != 0.0f ? pioneerBlue : printMuted);
        g.drawText (amount != 0.0f ? "ON " + signedPercent (amount) : "OFF",
                    text, juce::Justification::centredRight, false);
    }

    // ---- Row labels ----
    g.setColour (printWhite);
    g.setFont (printedFont (11.5f, true, 0.20f));
    g.drawText ("BEAT", beatLabelBounds.withTrimmedLeft (2),
                juce::Justification::centredLeft, false);
    g.setColour (printMuted);
    g.setFont (printedFont (10.0f, true, 0.14f));
    g.drawText ("FRACTION", beatLabelBounds.withTrimmedRight (2),
                juce::Justification::centredRight, false);

    g.setColour (printWhite);
    g.setFont (printedFont (11.5f, true, 0.20f));
    g.drawText ("FX FREQUENCY", freqLabelBounds.withTrimmedLeft (2),
                juce::Justification::centredLeft, false);

    // ---- Bottom-right tempo status print ----
    {
        auto area = statusBounds.reduced (10, 6);
        auto line = area.removeFromTop (22);
        // AUTO BPM LED (host tempo is always the sync source).
        const auto led = juce::Point<float> ((float) line.getX() + 6.0f,
                                             (float) line.getCentreY());
        g.setColour (amber);
        g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (led));
        g.setColour (printWhite);
        g.setFont (printedFont (11.0f, true, 0.16f));
        g.drawText ("AUTO BPM", line.withTrimmedLeft (20),
                    juce::Justification::centredLeft, false);
        g.setColour (printMuted);
        g.setFont (printedFont (10.5f, false, 0.04f));
        g.drawText ("Host tempo - centre LEVEL/DEPTH is dry",
                    area.removeFromTop (20), juce::Justification::centredLeft, false);
        g.drawText ("Sign sets pitch direction on PITCH / SPIRAL / HELIX",
                    area.removeFromTop (20), juce::Justification::centredLeft, false);
    }
}
