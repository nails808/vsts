#include "PluginEditor.h"

#include <array>
#include <cmath>

namespace
{
    using namespace rv6pedal;

    //==========================================================================
    // Palette and layout constants for this pedal. Layout fractions are of
    // the pedal rectangle (width or height as noted), so the whole pedal
    // scales proportionally when the window is resized.
    juce::Colour colour (juce::uint32 argb) { return juce::Colour (argb); }

    struct Palette
    {
        juce::Colour enclosureHi, enclosure, enclosureLo;
        juce::Colour lettering, model;
        juce::Colour panelHi, panelLo, panelText, accent;
    };

    // Hardware colours: black enclosure, silver panel, black print on
    // the panel, white print on the body, red CHECK LED accent.
    const Palette kPalette { colour (0xff3a3d40), colour (0xff232527), colour (0xff101112),
        colour (0xfff5f5f2), colour (0xfff5f5f2),
        colour (0xffe9eaeb), colour (0xffb7babd), colour (0xff1a1c1e),
        colour (0xffc1271b) };
    const KnobColours kKnobColours { colour (0xff26282b), colour (0xff5a5d61), colour (0xff0c0d0e),
        colour (0xffffffff), colour (0xff1a1c1e), colour (0xff1a1c1e),
        colour (0xff33363a), colour (0xffc1271b), colour (0xff17181a) };
    const PadColours kPadColours { colour (0xff2e3036), colour (0xff101114), colour (0xff26282e),
        colour (0xff4b4e57), colour (0xfff5f5f2) };

    constexpr float kAspect = 0.75f;          // pedal width / height
    constexpr float kRefWidth = 450.0f;       // pedal width at scale 1.0
    constexpr float kPanelXFrac = 0.035f;
    constexpr float kPanelYFrac = 0.022f;
    constexpr float kPanelHFrac = 0.34f;
    constexpr float kLedYFrac = 0.082f;
    constexpr float kKnobTopFrac = 0.128f;
    constexpr float kKnobHFrac = 0.188f;
    constexpr float kSelectorExtraHFrac = 0.02f;
    constexpr float kKnobDiameterFrac = 0.133f;     // of pedal width
    constexpr float kSelectorDiameterFrac = 0.151f; // selector is larger
    constexpr float kSeamFrac = 0.376f;
    constexpr float kPadXFrac = 0.055f;
    constexpr float kPadTopFrac = 0.664f;
    constexpr float kPadBottomFrac = 0.95f;
    constexpr float kSubtitleYFrac = 0.525f;
    constexpr float kSubtitleHFrac = 0.085f;
    constexpr float kModelYFrac = 0.54f; // baseline-aligned with "Reverb"
    constexpr float kModelHFrac = 0.07f;

    // Printed labels around the mode selector in hardware order,
    // clockwise from fully counter-clockwise: MODULATE first, DYNAMIC
    // last. The parameter's choice order is the reverse of this, so the
    // mode PedalKnob inverts its mapping (see invertModeOrder) and the
    // slider value is the hardware detent index used here. Detent i
    // sits at kStartAngle + i / (numModes - 1) of the knob sweep.
    const char* const kModeLabels[] = { "MODULATE", "SPRING", "PLATE", "HALL", "ROOM", "+DELAY", "SHIMMER", "DYNAMIC" };
    constexpr int kNumModes = 8;

    // Knob sweep: minimum at 7:30, maximum at 4:30 (270 degrees), the
    // classic hardware knob travel. JUCE angles run clockwise from top.
    const float kStartAngle = juce::MathConstants<float>::pi * 1.25f;
    const float kEndAngle   = juce::MathConstants<float>::pi * 2.75f;

    //==========================================================================
    juce::Font boldFont (float size, float kerning = 0.0f)
    {
        return juce::Font (juce::FontOptions (size).withStyle ("Bold"))
                   .withExtraKerningFactor (kerning);
    }

    float textWidth (const juce::Font& font, const juce::String& text)
    {
        juce::GlyphArrangement glyphs;
        glyphs.addLineOfText (font, text, 0.0f, 0.0f);
        return glyphs.getBoundingBox (0, -1, true).getWidth();
    }

    /** Largest size <= size at which text fits maxWidth (bold, kerned). */
    float fittedSize (const juce::String& text, float size, float maxWidth,
                      float kerning = 0.0f)
    {
        while (size > 6.0f
               && textWidth (boldFont (size, kerning), text) > maxWidth)
            size *= 0.92f;

        return size;
    }

    void drawText (juce::Graphics& g, const juce::String& text,
                   juce::Rectangle<float> area, const juce::Font& font,
                   juce::Colour textColour,
                   juce::Justification justification = juce::Justification::centred)
    {
        g.setColour (textColour);
        g.setFont (font);
        g.drawText (text, area, justification, false);
    }

    juce::Path roundedPath (juce::Rectangle<float> area, float radius)
    {
        juce::Path path;
        path.addRoundedRectangle (area, radius);
        return path;
    }

    /** Flat thin border: one crisp outline plus a faint inner line,
        the clean digital edge. */
    void flatBorder (juce::Graphics& g, juce::Rectangle<float> area, float radius,
                     juce::Colour hi, juce::Colour lo, float s)
    {
        g.setColour (lo.withAlpha (0.4f));
        g.strokePath (roundedPath (area.reduced (0.5f * s), radius),
                      juce::PathStrokeType (1.0f * s));
        g.setColour (hi.withAlpha (0.14f));
        g.strokePath (roundedPath (area.reduced (1.5f * s), radius),
                      juce::PathStrokeType (1.0f * s));
    }

    /** Red CHECK LED: a flat glowing dot, solid lit or dim. */
    void led (juce::Graphics& g, juce::Point<float> centre, float radius, bool on)
    {
        if (on)
        {
            const auto glowRadius = radius * 3.0f;
            juce::ColourGradient glow (colour (0xffe8110c).withAlpha (0.35f),
                                       centre.x, centre.y,
                                       colour (0xffe8110c).withAlpha (0.0f),
                                       centre.x + glowRadius, centre.y, true);
            g.setGradientFill (glow);
            g.fillEllipse (juce::Rectangle<float> (glowRadius * 2.0f, glowRadius * 2.0f)
                               .withCentre (centre));
        }

        const auto dot = juce::Rectangle<float> (radius * 2.0f, radius * 2.0f)
                             .withCentre (centre);
        g.setColour (on ? colour (0xffe8110c) : colour (0xff4a1512));
        g.fillEllipse (dot);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawEllipse (dot.reduced (0.5f), 1.0f);
    }

    /** Printed INPUT/OUTPUT legend with arrow and boxed A/B, as hardware. */
    void ioLegend (juce::Graphics& g, juce::Rectangle<float> pedal, float yCentre,
                   float s, juce::Colour ink, bool leftSide,
                   const juce::String& text, const juce::String& box,
                   const juce::String& sub)
    {
        const auto fontSize = 16.5f * s;
        const auto font = boldFont (fontSize, 0.04f);
        const auto textW = textWidth (font, text);
        const auto arrowW = 20.0f * s;
        const auto gap = 7.0f * s;
        const auto boxSize = 19.0f * s;
        const auto edge = 0.04f * pedal.getWidth();

        float arrowCentreX = 0.0f;
        float textX = 0.0f;
        float boxX = 0.0f;

        if (leftSide)
        {
            arrowCentreX = pedal.getX() + edge + arrowW * 0.5f;
            textX = arrowCentreX + arrowW * 0.5f + gap;
            boxX = textX + textW + gap;
        }
        else
        {
            arrowCentreX = pedal.getRight() - edge - arrowW * 0.5f;
            boxX = arrowCentreX - arrowW * 0.5f - gap
                   - (box.isEmpty() ? 0.0f : boxSize);
            textX = boxX - (box.isEmpty() ? 0.0f : gap) - textW;
        }

        // Both arrows point left: out of the outputs, into the inputs.
        g.setColour (ink);
        const auto shaftY = yCentre;
        g.drawLine (arrowCentreX + arrowW * 0.5f, shaftY,
                    arrowCentreX - arrowW * 0.5f + 5.0f * s, shaftY, 3.2f * s);
        juce::Path head;
        head.startNewSubPath (arrowCentreX - arrowW * 0.5f, shaftY);
        head.lineTo (arrowCentreX - arrowW * 0.5f + 9.0f * s, shaftY - 6.5f * s);
        head.lineTo (arrowCentreX - arrowW * 0.5f + 9.0f * s, shaftY + 6.5f * s);
        head.closeSubPath();
        g.fillPath (head);

        drawText (g, text,
                  { textX, yCentre - fontSize * 0.62f, textW + 4.0f * s,
                    fontSize * 1.24f },
                  font, ink, juce::Justification::centredLeft);

        if (box.isNotEmpty())
        {
            const juce::Rectangle<float> boxArea (boxX, yCentre - boxSize * 0.5f,
                                                  boxSize, boxSize);
            g.setColour (ink);
            g.drawRoundedRectangle (boxArea, 3.0f * s, 2.0f * s);
            drawText (g, box, boxArea, boldFont (13.0f * s), ink);
        }

        if (sub.isNotEmpty())
            drawText (g, sub,
                      { textX, yCentre + fontSize * 0.52f, textW + 30.0f * s,
                        12.0f * s },
                      boldFont (10.5f * s, 0.04f), ink,
                      juce::Justification::centredLeft);
    }
} // namespace

//==============================================================================
rv6pedal::PedalKnob::PedalKnob (juce::AudioProcessorValueTreeState& apvts,
                              const juce::String& paramId,
                              const juce::String& label,
                              Kind kindIn,
                              juce::StringArray modeNamesIn,
                              KnobColours coloursIn,
                              bool invertModeOrderIn)
    : labelText (label), kind (kindIn), modeNames (modeNamesIn),
      colours (coloursIn), invertModeOrder (invertModeOrderIn)
{
    const auto name = label.isEmpty() ? juce::String ("Mode") : label;
    setName (name);
    setTitle (name);
    setDescription (kind == Kind::mode ? "Mode selector" : label + " knob");

    setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    setRotaryParameters (kStartAngle, kEndAngle, true);
    setMouseDragSensitivity (kind == Kind::mode ? 220 : 300);
    setVelocityModeParameters (0.6, 1, 0.0, false); // Shift = extra fine
    setPopupDisplayEnabled (false, false, nullptr);
    setWantsKeyboardFocus (true);

    auto* parameter = apvts.getParameter (paramId);

    if (invertModeOrder && parameter != nullptr && modeNames.size() > 1)
    {
        // Slider value = hardware detent; parameter index is reversed.
        const auto maxIndex = static_cast<float> (modeNames.size() - 1);
        setRange (0.0, maxIndex, 1.0);
        invertedAttachment = std::make_unique<juce::ParameterAttachment> (
            *parameter,
            [this, maxIndex] (float paramValue)
            {
                setValue (maxIndex - paramValue,
                          juce::dontSendNotification);
                updateTooltip();
                repaint();
                if (onChange != nullptr)
                    onChange();
            });
        invertedAttachment->sendInitialUpdate();
        onDragStart = [this]
        {
            dragging = true;
            invertedAttachment->beginGesture();
        };
        onDragEnd = [this]
        {
            dragging = false;
            invertedAttachment->endGesture();
        };
    }
    else
    {
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            apvts, paramId, *this);
    }

    // Double-click resets to the parameter default (set after the
    // attachment so nothing overwrites it; mirrored when inverted).
    if (parameter != nullptr)
    {
        auto defaultValue = parameter->convertFrom0to1 (
            parameter->getDefaultValue());
        if (invertedAttachment != nullptr)
            defaultValue = static_cast<float> (modeNames.size() - 1)
                           - defaultValue;
        setDoubleClickReturnValue (true, defaultValue);
    }

    onValueChange = [this]
    {
        if (invertedAttachment != nullptr)
        {
            const auto paramValue = static_cast<float> (modeNames.size() - 1)
                                    - static_cast<float> (getValue());
            if (dragging)
                invertedAttachment->setValueAsPartOfGesture (paramValue);
            else
                invertedAttachment->setValueAsCompleteGesture (paramValue);
        }

        updateTooltip();
        repaint();
        if (onChange != nullptr)
            onChange();
    };
    updateTooltip();
}

juce::String rv6pedal::PedalKnob::valueText() const
{
    if (kind == Kind::mode)
    {
        const int index = juce::jlimit (0, modeNames.size() - 1,
                                        juce::roundToInt (getValue()));
        return modeNames[index].toUpperCase();
    }

    return juce::String (juce::roundToInt (getValue())) + "%";
}

void rv6pedal::PedalKnob::updateTooltip()
{
    setTooltip (kind == Kind::mode ? "Mode: " + valueText()
                                   : labelText + " " + valueText());
}

void rv6pedal::PedalKnob::mouseEnter (const juce::MouseEvent& event)
{
    juce::Slider::mouseEnter (event);
    repaint();
}

void rv6pedal::PedalKnob::mouseExit (const juce::MouseEvent& event)
{
    juce::Slider::mouseExit (event);
    repaint();
}

void rv6pedal::PedalKnob::paint (juce::Graphics& g)
{
    const auto s = scale;
    const auto bounds = getLocalBounds().toFloat();
    const auto labelH = (kind == Kind::mode ? kSelectorLabelHeight
                                            : kKnobLabelHeight) * s;
    const auto readoutH = kKnobReadoutHeight * s;

    const auto diameter = juce::jmax (16.0f,
        juce::jmin (knobDiameter,
                    juce::jmin (bounds.getWidth() - 16.0f * s,
                                bounds.getHeight() - labelH - readoutH - 6.0f * s)));
    const auto radius = diameter * 0.5f;
    const juce::Point<float> centre (bounds.getCentreX(),
                                     labelH + radius + 2.0f * s);

    const auto proportion = juce::jlimit (0.0, 1.0,
        getNormalisableRange().convertTo0to1 (getValue()));
    const auto angle = kStartAngle
                       + static_cast<float> (proportion) * (kEndAngle - kStartAngle);
    const bool active = isMouseOverOrDragging() && isEnabled();

    if (! isEnabled())
        g.setOpacity (0.55f);

    // Printed label above the knob.
    if (labelText.isNotEmpty())
    {
        const auto size = fittedSize (labelText, 12.5f * s,
                                      bounds.getWidth() - 4.0f * s, 0.05f);
        drawText (g, labelText, { bounds.getX(), 0.0f, bounds.getWidth(), labelH },
                  boldFont (size, 0.05f), colours.label);
    }

    if (kind == Kind::percent)
    {
        // Tick ring plus a subtle value arc just outside it.
        const auto tickInner = radius + 4.5f * s;
        const auto tickOuter = radius + 8.5f * s;
        constexpr int numTicks = 11;

        for (int i = 0; i < numTicks; ++i)
        {
            const auto tickAngle = kStartAngle + (kEndAngle - kStartAngle)
                                       * static_cast<float> (i)
                                       / static_cast<float> (numTicks - 1);
            g.setColour (colours.tick.withAlpha (i == 0 || i == numTicks - 1
                                                     ? 0.85f : 0.5f));
            g.drawLine ({ centre.getPointOnCircumference (tickInner, tickAngle),
                          centre.getPointOnCircumference (tickOuter, tickAngle) },
                        (i == 0 || i == numTicks - 1 ? 1.8f : 1.2f) * s);
        }

        const auto arcRadius = radius + 11.5f * s;
        juce::Path track;
        track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                             kStartAngle, kEndAngle, true);
        g.setColour (colours.tick.withAlpha (0.18f));
        g.strokePath (track, juce::PathStrokeType (2.2f * s,
                                                   juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));
        if (proportion > 0.001)
        {
            juce::Path valueArc;
            valueArc.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                                    kStartAngle, angle, true);
            g.setColour (colours.arc.withAlpha (active ? 0.95f : 0.75f));
            g.strokePath (valueArc, juce::PathStrokeType (2.2f * s,
                                                          juce::PathStrokeType::curved,
                                                          juce::PathStrokeType::rounded));
        }
    }

    // Soft shadow, then the flat dark ring the knob sits in.
    g.setColour (juce::Colours::black.withAlpha (0.18f));
    g.fillEllipse (juce::Rectangle<float> (diameter * 1.04f, diameter * 1.04f)
                       .withCentre (centre.translated (0.0f, radius * 0.08f)));
    const auto skirt = juce::Rectangle<float> (diameter * 1.05f, diameter * 1.05f)
                           .withCentre (centre);
    g.setColour (colours.skirt);
    g.fillEllipse (skirt);

    // Knob body: clean flat circle with only a gentle vertical gradient.
    const auto body = juce::Rectangle<float> (diameter, diameter).withCentre (centre);
    juce::ColourGradient bodyGradient (colours.body.brighter (active ? 0.14f : 0.07f),
                                       centre.x, body.getY(),
                                       colours.body.darker (0.07f),
                                       centre.x, body.getBottom(), false);
    g.setGradientFill (bodyGradient);
    g.fillEllipse (body);
    g.setColour (colours.bodyLo.withAlpha (0.5f));
    g.drawEllipse (body.reduced (0.6f * s), 1.0f * s);

    // Flat inner face, a shade lighter, with a thin printed-style ring.
    const auto top = body.reduced (radius * 0.17f);
    g.setColour (colours.body.brighter (0.06f));
    g.fillEllipse (top);
    g.setColour (juce::Colours::white.withAlpha (0.14f));
    g.drawEllipse (top.reduced (0.5f), 1.0f * s);

    if (active)
    {
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.fillEllipse (body);
    }

    // Pointer line, flat printed ink.
    const auto pointerInner = centre.getPointOnCircumference (radius * 0.36f, angle);
    const auto pointerOuter = centre.getPointOnCircumference (radius * 0.88f, angle);
    juce::Path pointer;
    pointer.startNewSubPath (pointerInner);
    pointer.lineTo (pointerOuter);
    g.setColour (colours.pointer);
    g.strokePath (pointer, juce::PathStrokeType (juce::jmax (2.4f, radius * 0.15f),
                                                 juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));

    // Centre cap.
    const auto capRadius = juce::jmax (2.2f, radius * 0.15f);
    const auto cap = juce::Rectangle<float> (capRadius * 2.0f, capRadius * 2.0f)
                         .withCentre (centre);
    g.setColour (colours.bodyHi);
    g.fillEllipse (cap);
    g.setColour (colours.bodyLo.withAlpha (0.4f));
    g.drawEllipse (cap.reduced (0.4f), 0.9f * s);

    if (hasKeyboardFocus (false))
    {
        g.setColour (colours.arc.withAlpha (0.8f));
        g.drawEllipse (juce::Rectangle<float> ((radius + 14.0f * s) * 2.0f,
                                               (radius + 14.0f * s) * 2.0f)
                           .withCentre (centre),
                       1.4f * s);
    }

    // Live readout under the knob.
    const auto text = valueText();
    const auto readoutSize = fittedSize (text, 11.5f * s,
                                         bounds.getWidth() - 4.0f * s, 0.03f);
    drawText (g, text,
              { bounds.getX(), bounds.getBottom() - readoutH,
                bounds.getWidth(), readoutH },
              boldFont (readoutSize, 0.03f),
              colours.readout.withAlpha (active ? 1.0f : 0.9f));
}

//==============================================================================
rv6pedal::Footswitch::Footswitch (juce::AudioProcessorValueTreeState& apvts,
                                const juce::String& paramId,
                                PadColours coloursIn)
    : colours (coloursIn)
{
    setName ("On / Off");
    setTitle ("On / Off");
    setDescription ("Footswitch - click to toggle the effect");
    setTooltip ("Footswitch - click to toggle on/off");
    setClickingTogglesState (true);
    setWantsKeyboardFocus (true);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        apvts, paramId, *this);
}

void rv6pedal::Footswitch::paint (juce::Graphics& g)
{
    const auto s = scale;
    const bool on = getToggleState();
    const bool pressed = isDown();
    const bool hover = isMouseOver() && isEnabled();

    auto pad = getLocalBounds().toFloat().reduced (2.0f * s, 2.0f * s);
    pad.removeFromBottom (5.0f * s); // room for the cast shadow
    if (pressed)
        pad.translate (0.0f, 2.5f * s);
    const auto radius = 10.0f * s;

    // Soft shadow under the pad, tighter while pressed.
    g.setColour (juce::Colours::black.withAlpha (pressed ? 0.16f : 0.24f));
    g.fillRoundedRectangle (pad.translated (0.0f, pressed ? 1.5f * s : 3.0f * s),
                            radius);

    // Flat pad body: one solid tone between the palette's hi and lo.
    auto padColour = colours.padHi.interpolatedWith (colours.padLo, 0.35f);
    if (pressed)      padColour = padColour.darker (0.15f);
    else if (hover)   padColour = padColour.brighter (0.08f);
    g.setColour (padColour);
    g.fillRoundedRectangle (pad, radius);
    flatBorder (g, pad, radius, juce::Colours::white, juce::Colours::black, s);

    // Hinge mark across the top of the pad, as a flat pill.
    const auto hinge = juce::Rectangle<float> (pad.getWidth() * 0.16f, 7.0f * s)
                           .withCentre ({ pad.getCentreX(), pad.getY() + 9.0f * s });
    g.setColour (colour (0xff3a3d42));
    g.fillRoundedRectangle (hinge, 3.0f * s);
    g.setColour (juce::Colours::white.withAlpha (0.14f));
    g.drawRoundedRectangle (hinge.reduced (0.5f), 3.0f * s, 1.0f);

    // Printed DJDD wordmark where BOSS sits on the hardware pad.
    const auto wordmarkSize = fittedSize ("DJDD", pad.getHeight() * 0.36f,
                                          pad.getWidth() * 0.62f, 0.1f);
    const juce::Rectangle<float> wordmark (pad.getX(),
                                           pad.getY() + pad.getHeight() * 0.2f,
                                           pad.getWidth(), pad.getHeight() * 0.44f);
    const auto wordmarkFont = boldFont (wordmarkSize, 0.1f);
    drawText (g, "DJDD", wordmark, wordmarkFont,
              colours.embossHi.withAlpha (0.9f));

    // Printed "On" legend, glowing while the effect is engaged.
    const auto onCentre = juce::Point<float> (pad.getCentreX(),
                                              pad.getY() + pad.getHeight() * 0.8f);
    if (on)
    {
        const auto glowRadius = pad.getHeight() * 0.3f;
        juce::ColourGradient glow (colours.onText.withAlpha (0.2f),
                                   onCentre.x, onCentre.y,
                                   colours.onText.withAlpha (0.0f),
                                   onCentre.x + glowRadius, onCentre.y, true);
        g.setGradientFill (glow);
        g.fillEllipse (juce::Rectangle<float> (glowRadius * 2.0f, glowRadius * 2.0f)
                           .withCentre (onCentre));
    }
    drawText (g, "On",
              { pad.getX(), onCentre.y - pad.getHeight() * 0.13f,
                pad.getWidth(), pad.getHeight() * 0.26f },
              boldFont (pad.getHeight() * 0.21f),
              colours.onText.withAlpha (on ? 1.0f : 0.3f));

    if (hasKeyboardFocus (false))
    {
        g.setColour (colours.onText.withAlpha (0.8f));
        g.drawRoundedRectangle (pad.reduced (2.5f * s), radius, 1.4f * s);
    }

    if (! isEnabled())
    {
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (pad, radius);
    }
}

//==============================================================================
DjddRv6Editor::DjddRv6Editor (DjddRv6Processor& processor)
    : DjddEditorBase (processor, "RV-6", "Reverb"),
      elevelKnob (processor.apvts, "elevel", "E.LEVEL",
              rv6pedal::PedalKnob::Kind::percent, {}, kKnobColours),
      toneKnob (processor.apvts, "tone", "TONE",
              rv6pedal::PedalKnob::Kind::percent, {}, kKnobColours),
      timeKnob (processor.apvts, "time", "TIME",
              rv6pedal::PedalKnob::Kind::percent, {}, kKnobColours),
      modeKnob (processor.apvts, "mode", "", rv6pedal::PedalKnob::Kind::mode,
                juce::StringArray { "Modulate", "Spring", "Plate", "Hall", "Room", "+Delay", "Shimmer", "Dynamic" },
                kKnobColours, true),
      footswitch (processor.apvts, "on", kPadColours),
      tooltipWindow (this, 700)
{
    addAndMakeVisible (elevelKnob);
    addAndMakeVisible (toneKnob);
    addAndMakeVisible (timeKnob);
    addAndMakeVisible (modeKnob);
    addAndMakeVisible (footswitch);

    modeKnob.onChange = [this] { repaint(); };
    footswitch.onStateChange = [this] { repaint(); };
    lastOn = footswitch.getToggleState();
    lastMode = juce::roundToInt (modeKnob.getValue());

    statePoller.onTick = [this]
    {
        const bool on = footswitch.getToggleState();
        const int mode = juce::roundToInt (modeKnob.getValue());

        if (on != lastOn || mode != lastMode)
        {
            lastOn = on;
            lastMode = mode;
            repaint();
        }
    };

    setSize (540, 720);
    statePoller.startTimerHz (20);
}

DjddRv6Editor::~DjddRv6Editor()
{
    statePoller.stopTimer();
}

void DjddRv6Editor::resized()
{
    DjddEditorBase::resized();

    contentRect = contentArea().toFloat();

    // Fit the pedal into the content area at its hardware aspect ratio,
    // centred on the dark backdrop the base class paints.
    const auto availW = juce::jmax (50.0f, contentRect.getWidth() - 10.0f);
    const auto availH = juce::jmax (50.0f, contentRect.getHeight() - 10.0f);
    auto pedalH = availH;
    auto pedalW = pedalH * kAspect;
    if (pedalW > availW)
    {
        pedalW = availW;
        pedalH = pedalW / kAspect;
    }
    pedalRect = juce::Rectangle<float> (pedalW, pedalH)
                    .withCentre (contentRect.getCentre());
    pedalScale = pedalW / kRefWidth;
    const auto s = pedalScale;

    panelRect = { pedalRect.getX() + pedalW * kPanelXFrac,
                  pedalRect.getY() + pedalH * kPanelYFrac,
                  pedalW * (1.0f - 2.0f * kPanelXFrac),
                  pedalH * kPanelHFrac };
    ledCentre = { pedalRect.getCentreX(),
                  pedalRect.getY() + pedalH * kLedYFrac };

    // Knob row across the panel; the mode selector gets a wider cell so
    // its printed labels clear the neighbouring knob and the panel edge.
    rv6pedal::PedalKnob* const knobs[] = { &elevelKnob, &toneKnob, &timeKnob, &modeKnob };
    const float weights[] = { 87.0f, 87.0f, 87.0f, 155.0f };
    float totalWeight = 0.0f;
    for (auto weight : weights)
        totalWeight += weight;

    const auto knobY = pedalRect.getY() + pedalH * kKnobTopFrac;
    const auto knobH = pedalH * kKnobHFrac;
    auto cellX = panelRect.getX();

    for (size_t i = 0; i < std::size (knobs); ++i)
    {
        const bool isMode = (i == std::size (knobs) - 1);
        const auto cellW = panelRect.getWidth() * weights[i] / totalWeight;
        const juce::Rectangle<float> bounds (
            cellX, knobY, cellW,
            knobH + (isMode ? pedalH * kSelectorExtraHFrac : 0.0f));
        cellX += cellW;

        auto* knob = knobs[i];
        knob->setBounds (bounds.toNearestInt());
        knob->setScale (s);
        knob->setKnobDiameter (pedalW * (isMode ? kSelectorDiameterFrac
                                                : kKnobDiameterFrac));

        if (isMode)
        {
            // Mirror PedalKnob::paint's centre calculation so the printed
            // mode labels in paint() sit on the real detent angles.
            const auto diameter = juce::jmax (16.0f,
                juce::jmin (pedalW * kSelectorDiameterFrac,
                            juce::jmin (bounds.getWidth() - 16.0f * s,
                                        bounds.getHeight()
                                            - (kSelectorLabelHeight
                                               + kKnobReadoutHeight) * s
                                            - 6.0f * s)));
            selectorRadius = diameter * 0.5f;
            selectorCentre = { bounds.getCentreX(),
                               bounds.getY() + kSelectorLabelHeight * s
                                   + selectorRadius + 2.0f * s };
        }
    }

    footswitch.setBounds (juce::Rectangle<float> (
        pedalRect.getX() + pedalW * kPadXFrac,
        pedalRect.getY() + pedalH * kPadTopFrac,
        pedalW * (1.0f - 2.0f * kPadXFrac),
        pedalH * (kPadBottomFrac - kPadTopFrac)).toNearestInt());
    footswitch.setScale (s);
}

void DjddRv6Editor::paint (juce::Graphics& g)
{
    DjddEditorBase::paint (g);

    if (pedalRect.isEmpty())
        return;

    const auto s = pedalScale;
    const auto pedalW = pedalRect.getWidth();
    const auto pedalH = pedalRect.getHeight();
    const auto corner = pedalW * 0.045f;
    const bool on = footswitch.getToggleState();

    // Vignette over the backdrop and a soft floor shadow under the pedal.
    {
        const auto centre = contentRect.getCentre();
        const auto radius = juce::jmax (contentRect.getWidth(),
                                        contentRect.getHeight()) * 0.72f;
        juce::ColourGradient vignette (juce::Colours::transparentBlack,
                                       centre.x, centre.y,
                                       juce::Colours::black.withAlpha (0.24f),
                                       centre.x + radius, centre.y, true);
        g.setGradientFill (vignette);
        g.fillRect (contentRect);
    }
    g.setColour (juce::Colours::black.withAlpha (0.28f));
    g.fillEllipse (juce::Rectangle<float> (pedalW * 0.96f, 26.0f * s)
                       .withCentre ({ pedalRect.getCentreX(),
                                      pedalRect.getBottom() + 6.0f * s }));

    // Enclosure: soft shadow and a gentle flat gradient face.
    const auto enclosurePath = roundedPath (pedalRect, corner);
    juce::DropShadow (juce::Colours::black.withAlpha (0.35f),
                      juce::roundToInt (16.0f * s),
                      { 0, juce::roundToInt (6.0f * s) })
        .drawForPath (g, enclosurePath);

    juce::ColourGradient face (kPalette.enclosureHi, pedalRect.getCentreX(),
                               pedalRect.getY(),
                               kPalette.enclosure, pedalRect.getCentreX(),
                               pedalRect.getBottom(), false);
    g.setGradientFill (face);
    g.fillPath (enclosurePath);
    flatBorder (g, pedalRect, corner, juce::Colours::white,
                kPalette.enclosureLo.darker (0.3f), s);

    // Top control panel: flat inset card with a soft shadow.
    const auto panelRadius = 8.0f * s;
    g.setColour (juce::Colours::black.withAlpha (0.18f));
    g.fillRoundedRectangle (panelRect.translated (0.0f, 1.5f * s), panelRadius);
    juce::ColourGradient panel (kPalette.panelHi, panelRect.getCentreX(),
                                panelRect.getY(),
                                kPalette.panelHi.interpolatedWith (kPalette.panelLo, 0.55f),
                                panelRect.getCentreX(),
                                panelRect.getBottom(), false);
    g.setGradientFill (panel);
    g.fillRoundedRectangle (panelRect, panelRadius);
    flatBorder (g, panelRect, panelRadius, juce::Colours::white,
                juce::Colours::black, s);

    // CHECK legend and LED.
    drawText (g, "CHECK",
              { ledCentre.x - 45.0f * s, panelRect.getY() + 3.0f * s,
                90.0f * s, 16.0f * s },
              boldFont (13.0f * s, 0.14f), kPalette.panelText);
    led (g, ledCentre, juce::jmax (4.5f, 7.5f * s), on);

    // Mode labels printed around the selector at the detent angles; the
    // active mode lights up in the accent colour. Label boxes are clamped
    // inside the panel so edge labels never spill onto the enclosure.
    const int activeMode = juce::jlimit (0, kNumModes - 1,
                                         juce::roundToInt (modeKnob.getValue()));
    for (int i = 0; i < kNumModes; ++i)
    {
        const auto angle = kStartAngle + (kEndAngle - kStartAngle)
                               * static_cast<float> (i)
                               / static_cast<float> (kNumModes - 1);
        const bool isActive = (i == activeMode);

        g.setColour ((isActive ? kPalette.accent : kPalette.panelText)
                         .withAlpha (isActive ? 1.0f : 0.65f));
        g.drawLine ({ selectorCentre.getPointOnCircumference (
                          selectorRadius + 5.0f * s, angle),
                      selectorCentre.getPointOnCircumference (
                          selectorRadius + 10.0f * s, angle) },
                    (isActive ? 2.4f : 1.4f) * s);

        const juce::String text (kModeLabels[i]);
        const auto size = fittedSize (text, 9.0f * s, 60.0f * s, 0.03f);
        const auto labelFont = boldFont (size, 0.03f);
        const auto labelW = textWidth (labelFont, text);
        const auto labelH = 14.0f * s;

        // Place the label box so its inner edge just clears the knob and
        // tick ring at this detent angle, whatever the text width. Labels
        // near the top are also nudged sideways so neighbours either side
        // of 12 o'clock do not collide.
        const auto sinA = std::sin (angle);
        const auto cosA = std::cos (angle);
        const auto dist = selectorRadius + 9.0f * s
            + 10.0f * s * cosA * cosA // extra lift near 12 o'clock
            + 0.5f * std::sqrt (labelW * sinA * labelW * sinA
                                + labelH * cosA * labelH * cosA);
        auto labelCentre = selectorCentre.getPointOnCircumference (dist, angle);
        if (std::abs (sinA) < 0.55f && sinA != 0.0f)
            labelCentre.x += (sinA > 0.0f ? 1.0f : -1.0f) * labelW * 0.42f;

        auto labelArea = juce::Rectangle<float> (labelW + 6.0f * s, labelH)
                             .withCentre (labelCentre);
        labelArea.setX (juce::jlimit (panelRect.getX() + 2.0f * s,
                                      panelRect.getRight() - labelArea.getWidth()
                                          - 2.0f * s,
                                      labelArea.getX()));
        labelArea.setY (juce::jlimit (panelRect.getY() + 2.0f * s,
                                      panelRect.getBottom() - labelArea.getHeight()
                                          - 2.0f * s,
                                      labelArea.getY()));

        drawText (g, text, labelArea, labelFont,
                  (isActive ? kPalette.accent : kPalette.panelText)
                      .withAlpha (isActive ? 1.0f : 0.88f));
    }

    // Seam between the control section and the footswitch section,
    // drawn as one thin printed divider line.
    const auto seamY = pedalRect.getY() + pedalH * kSeamFrac;
    g.setColour (juce::Colours::black.withAlpha (0.16f));
    g.drawLine (pedalRect.getX() + 4.0f * s, seamY,
                pedalRect.getRight() - 4.0f * s, seamY, 1.2f * s);

    // Printed INPUT / OUTPUT legends.
    ioLegend (g, pedalRect, pedalRect.getY() + pedalH * 0.405f,
              s, kPalette.lettering, true, "OUTPUT", "B", "");
    ioLegend (g, pedalRect, pedalRect.getY() + pedalH * 0.405f,
              s, kPalette.lettering, false, "INPUT", "B", "");
    ioLegend (g, pedalRect, pedalRect.getY() + pedalH * 0.453f,
              s, kPalette.lettering, true, "OUTPUT", "A", "(MONO)");
    ioLegend (g, pedalRect, pedalRect.getY() + pedalH * 0.453f,
              s, kPalette.lettering, false, "INPUT", "A", "(MONO)");
    ioLegend (g, pedalRect, pedalRect.getY() + pedalH * 0.501f,
              s, kPalette.lettering, false, "EXP", "", "");

    // Big model lettering, Boss-style: effect name, model number, DJDD.
    const auto subtitleArea = juce::Rectangle<float> (
        pedalRect.getX() + pedalW * kPadXFrac,
        pedalRect.getY() + pedalH * kSubtitleYFrac,
        pedalW * 0.72f, pedalH * kSubtitleHFrac);
    const auto subtitleSize = fittedSize ("Reverb",
                                          pedalH * kSubtitleHFrac * 0.8f,
                                          subtitleArea.getWidth(), 0.01f);
    drawText (g, "Reverb", subtitleArea,
              boldFont (subtitleSize, 0.01f), kPalette.lettering,
              juce::Justification::centredLeft);

    const auto modelArea = juce::Rectangle<float> (
        pedalRect.getRight() - pedalW * kPadXFrac - pedalW * 0.34f,
        pedalRect.getY() + pedalH * kModelYFrac,
        pedalW * 0.34f, pedalH * kModelHFrac);
    const auto modelSize = fittedSize ("RV-6",
                                       pedalH * kModelHFrac * 0.8f,
                                       modelArea.getWidth(), 0.03f);
    drawText (g, "RV-6", modelArea, boldFont (modelSize, 0.03f),
              kPalette.model, juce::Justification::centredRight);

    // No brand on the body: like the hardware, DJDD sits printed on
    // the footswitch pad only.

}
