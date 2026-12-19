#include "PluginEditor.h"

#include <cmath>

namespace
{
// Printed-panel palette, matched to the reference image: near-black
// panel, white/cream print, silver knob ring, white pointer, white
// backlit buttons. The only colour is DJDD amber on the value arc,
// the centre detent tick and the readout, tying the strip to the
// header branding.
const juce::Colour panelTop    { 0xff1c1c1f };
const juce::Colour panelBottom { 0xff0b0b0c };
const juce::Colour printWhite  { 0xfff2efe6 };
const juce::Colour printMuted  { 0xff8f8c84 };
const juce::Colour amber       { 0xfff5a84a };

constexpr float rotaryStart = juce::MathConstants<float>::pi * 1.25f; // bottom-left
constexpr float rotaryEnd   = juce::MathConstants<float>::pi * 2.75f; // bottom-right
constexpr float rotaryCentre = juce::MathConstants<float>::pi * 2.0f; // straight up

juce::Point<float> polar (juce::Point<float> centre, float radius, float angle)
{
    // JUCE rotary convention: angle 0 (2*pi here) is straight up.
    return { centre.x + radius * std::sin (angle),
             centre.y - radius * std::cos (angle) };
}

float angleForProportion (float proportion)
{
    return rotaryStart + proportion * (rotaryEnd - rotaryStart);
}

juce::Font printedFont (float size, bool bold, float kerning = 0.0f)
{
    auto font = juce::Font (juce::FontOptions (size).withStyle (bold ? "Bold" : "Regular"));
    font.setExtraKerningFactor (kerning);
    return font;
}

juce::String infinityText()
{
    return juce::String::fromUTF8 ("\xe2\x88\x9e"); // infinity symbol
}


// Button layout order (visual, 2 columns x 3 rows, as on the hardware
// and in Bobby's reference) mapped to "effect" choice indices. The
// processor's choice order is { Space, Dub Echo, Sweep, Noise, Crush,
// Filter }, which is NOT the layout order -- Crush/Sweep and Noise
// swap places. Do not "tidy" this table without checking the processor.
struct ButtonSpec { const char* label; int choiceIndex; };
constexpr ButtonSpec kButtons[6] = {
    { "SPACE",     0 },  // Space
    { "DUB\nECHO", 1 },  // Dub Echo
    { "CRUSH",     4 },  // Crush
    { "SWEEP",     2 },  // Sweep
    { "NOISE",     3 },  // Noise
    { "FILTER",    5 },  // Filter (processor default)
};
} // namespace

namespace djdd_sound_color_fx_editor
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
    // Leave room inside the slider bounds for the drop shadow.
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 4.0f;
    const bool active = slider.isMouseOverOrDragging();

    // One soft shadow under the knob.
    g.setColour (juce::Colours::black.withAlpha (0.22f));
    g.fillEllipse (juce::Rectangle<float> ((radius + 2.0f) * 2.0f, (radius + 2.0f) * 2.0f)
                       .withCentre (centre.translated (0.0f, 2.0f)));

    // Flat silver outer ring, as printed on the hardware knob.
    g.setColour (active ? juce::Colour (0xffececf0) : juce::Colour (0xffcfcfd4));
    g.fillEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre));

    // Flat black body inside the ring, gentle vertical gradient only.
    const float bodyR = radius - juce::jmax (2.5f, radius * 0.055f);
    juce::ColourGradient body (juce::Colour (0xff2e2e32), centre.x, centre.y - bodyR,
                               juce::Colour (0xff1a1a1c), centre.x, centre.y + bodyR, false);
    g.setGradientFill (body);
    g.fillEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre));

    // Flat inner cap, a shade lighter, with a thin ring.
    const float capR = bodyR * 0.68f;
    g.setColour (juce::Colour (0xff26262a));
    g.fillEllipse (juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (centre));
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawEllipse (juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (centre), 1.0f);

    // Thick white pointer line, centre to rim, with a soft glow when the
    // knob is being touched -- the bright pointer in the reference.
    const float angle = rotaryStartAngle
                        + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
    juce::Path pointer;
    pointer.startNewSubPath (polar (centre, capR * 0.14f, angle));
    pointer.lineTo (polar (centre, bodyR - radius * 0.10f, angle));
    if (active)
    {
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.strokePath (pointer,
                      juce::PathStrokeType (juce::jmax (5.0f, radius * 0.13f),
                                            juce::PathStrokeType::curved,
                                            juce::PathStrokeType::rounded));
    }
    g.setColour (printWhite);
    g.strokePath (pointer,
                  juce::PathStrokeType (juce::jmax (3.0f, radius * 0.075f),
                                        juce::PathStrokeType::curved,
                                        juce::PathStrokeType::rounded));

    // Flat centre dot.
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillEllipse (juce::Rectangle<float> (radius * 0.09f, radius * 0.09f).withCentre (centre));
}

//==============================================================================
void DetentSlider::mouseUp (const juce::MouseEvent& event)
{
    juce::Slider::mouseUp (event);

    if (detentEnabled && std::abs (getValue() - detentValue) <= snapWindow)
        setValue (detentValue, juce::sendNotificationSync);
}

//==============================================================================
StripKnob::StripKnob (juce::AudioProcessorValueTreeState& apvts,
                      const juce::String& paramId,
                      const juce::String& nameIn,
                      Kind kindIn)
    : kind (kindIn), name (nameIn)
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setRotaryParameters (rotaryStart, rotaryEnd, true);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setVelocityModeParameters (0.6, 1, 0.0, false);
    slider.setPopupDisplayEnabled (false, false, nullptr);
    slider.setDoubleClickReturnValue (true, 0.0); // COLOR centre / 0 dB
    slider.setName (name);
    slider.setTitle (name);
    slider.setLookAndFeel (&lookAndFeel);
    slider.onValueChange = [this] { repaint(); };

    if (kind == Kind::color)
    {
        slider.setMouseDragSensitivity (300);
        slider.setDetent (0.0, 3.0); // settle onto centre = off
        slider.setTooltip ("COLOR - drag vertically, Shift for fine, "
                           "double-click for centre (off)");
    }
    else
    {
        slider.setMouseDragSensitivity (240);
        slider.setTooltip ("OUTPUT trim - drag vertically, Shift for fine, "
                           "double-click for 0 dB");
    }

    addAndMakeVisible (slider);

    if (auto* parameter = apvts.getParameter (paramId))
        attachment = std::make_unique<juce::SliderParameterAttachment> (*parameter, slider);
}

StripKnob::~StripKnob()
{
    slider.setLookAndFeel (nullptr);
}

float StripKnob::valueProportion()
{
    return (float) slider.valueToProportionOfLength (slider.getValue());
}

juce::String StripKnob::readoutText() const
{
    const double value = slider.getValue();

    if (kind == Kind::color)
    {
        if (std::abs (value) < 0.05)
            return "OFF";
        const auto sign = value > 0.0 ? "+" : "-";
        const double magnitude = std::abs (value);
        return sign + (magnitude < 9.95 ? juce::String (magnitude, 1)
                                        : juce::String (juce::roundToInt (magnitude)));
    }

    // Output trim in dB; the bottom of the range is a full mute.
    if (value <= -59.95)
        return "-" + infinityText() + " dB";
    if (std::abs (value) < 0.05)
        return "0.0 dB";
    return (value > 0.0 ? "+" : "") + juce::String (value, 1) + " dB";
}

void StripKnob::resized()
{
    auto area = getLocalBounds();
    const int nameHeight = juce::jlimit (14, 24, juce::roundToInt (area.getHeight() * 0.13f));
    const int scaleHeight = juce::jlimit (14, 22, juce::roundToInt (area.getHeight() * 0.12f));

    nameBounds = area.removeFromTop (nameHeight);
    scaleBounds = area.removeFromBottom (scaleHeight);

    // Knob plus its tick ring must fit the remaining space.
    const int tickMargin = juce::jlimit (8, 16, juce::roundToInt (area.getHeight() * 0.07f));
    const int diameter = juce::jmin (area.getWidth() - tickMargin * 2,
                                     area.getHeight() - tickMargin);
    knobBounds = area.withSizeKeepingCentre (diameter, diameter)
                     .translated (0, -tickMargin / 3);
    slider.setBounds (knobBounds);
}

void StripKnob::paint (juce::Graphics& g)
{
    const auto centre = knobBounds.getCentre().toFloat();
    const float knobR = (float) knobBounds.getWidth() * 0.5f - 4.0f; // matches LNF
    const float unit = juce::jmax (0.55f, knobR / 62.0f); // ~1 at default COLOR size
    const float tickInner = knobR + 5.0f * unit;
    const float proportion = valueProportion();

    // Printed name above the knob.
    g.setColour (kind == Kind::color ? printWhite : printWhite.withAlpha (0.85f));
    g.setFont (printedFont (juce::jlimit (11.0f, 17.0f, (float) nameBounds.getHeight() * 0.78f),
                            true, 0.22f));
    g.drawText (name, nameBounds, juce::Justification::centred, false);

    // Value arc just outside the knob body: bipolar from centre for
    // COLOR (direction + depth at a glance), from the bottom of the
    // range for OUTPUT. Amber, with a soft halo underneath.
    const float arcFrom = (kind == Kind::color) ? rotaryCentre : rotaryStart;
    const float arcTo = angleForProportion (proportion);
    if (std::abs (arcTo - arcFrom) > 0.01f)
    {
        juce::Path arc;
        constexpr int segments = 48;
        for (int i = 0; i <= segments; ++i)
        {
            const float a = arcFrom + (arcTo - arcFrom) * (float) i / (float) segments;
            const auto p = polar (centre, tickInner + 1.5f * unit, a);
            if (i == 0) arc.startNewSubPath (p);
            else        arc.lineTo (p);
        }
        g.setColour (amber.withAlpha (0.16f));
        g.strokePath (arc, juce::PathStrokeType (5.5f * unit, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
        g.setColour (amber.withAlpha (0.9f));
        g.strokePath (arc, juce::PathStrokeType (2.4f * unit, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
    }

    // Tick ring: 21 ticks over the 270-degree travel, majors at the
    // ends, quarter points and centre. The detent tick (centre for
    // COLOR, 0 dB for OUTPUT) is longer and amber.
    const float detentProportion = (kind == Kind::color)
                                       ? 0.5f
                                       : (float) slider.valueToProportionOfLength (0.0);
    for (int i = 0; i <= 20; ++i)
    {
        const float p = (float) i / 20.0f;
        const bool major = (i % 5 == 0);
        const bool detent = std::abs (p - detentProportion) < 0.026f;
        const float length = (detent ? 9.0f : (major ? 7.0f : 4.0f)) * unit;
        const float a = angleForProportion (p);
        g.setColour (detent ? amber
                            : printWhite.withAlpha (major ? 0.85f : 0.38f));
        g.drawLine ({ polar (centre, tickInner + 4.5f * unit, a),
                      polar (centre, tickInner + 4.5f * unit + length, a) },
                    juce::jmax (1.0f, (major || detent ? 2.0f : 1.3f) * unit));
    }

    // Bottom print: LOW / HI for COLOR (no LOCK marking, per Bobby),
    // -inf / +6 for the output trim; readout centred between them.
    const float scaleFont = juce::jlimit (9.5f, 14.0f, (float) scaleBounds.getHeight() * 0.72f);
    const int printHalfWidth = juce::jmax (52, juce::roundToInt (knobR + 14.0f * unit));
    auto leftPrint = juce::Rectangle<int> (juce::roundToInt (centre.x) - printHalfWidth,
                                           scaleBounds.getY(), 64, scaleBounds.getHeight());
    auto rightPrint = juce::Rectangle<int> (juce::roundToInt (centre.x) + printHalfWidth - 64,
                                            scaleBounds.getY(), 64, scaleBounds.getHeight());
    g.setColour (printWhite.withAlpha (0.9f));
    g.setFont (printedFont (scaleFont, true, 0.14f));
    g.drawText (kind == Kind::color ? "LOW" : "-" + infinityText(),
                leftPrint, juce::Justification::centredLeft, false);
    g.drawText (kind == Kind::color ? "HI" : "+6",
                rightPrint, juce::Justification::centredRight, false);

    g.setColour (amber);
    g.setFont (printedFont (scaleFont + 1.0f, true, 0.06f));
    g.drawText (readoutText(), scaleBounds, juce::Justification::centred, false);
}

//==============================================================================
EffectButton::EffectButton (const juce::String& labelIn, int choiceIndexIn)
    : juce::Button (labelIn.replace ("\n", " ")),
      label (labelIn),
      choiceIndex (choiceIndexIn)
{
    setTitle (label.replace ("\n", " "));
    setTooltip (label.replace ("\n", " "));
    setClickingTogglesState (false); // radio state is owned by the editor
}

void EffectButton::setSelected (bool shouldBeSelected)
{
    if (selected != shouldBeSelected)
    {
        selected = shouldBeSelected;
        repaint();
    }
}

void EffectButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto bounds = getLocalBounds().toFloat();
    const float unit = juce::jmax (0.6f, bounds.getHeight() / 62.0f); // ~1 at default size

    // Backlight glow spilling past the bezel when lit (drawn inside the
    // component bounds, so the face is inset to leave room for it).
    if (selected)
    {
        for (int i = 4; i >= 1; --i)
        {
            const float inset = 5.0f * unit - (float) i * 1.6f * unit;
            g.setColour (juce::Colours::white.withAlpha (0.055f));
            g.fillRoundedRectangle (bounds.reduced (inset), 9.0f * unit);
        }
        g.setColour (amber.withAlpha (0.07f));
        g.fillRoundedRectangle (bounds.reduced (1.0f * unit), 10.0f * unit);
    }

    // Flat dark bezel with one thin border.
    const auto bezel = bounds.reduced (5.0f * unit);
    g.setColour (juce::Colour (0xff26272b));
    g.fillRoundedRectangle (bezel, 8.0f * unit);
    g.setColour (juce::Colours::white.withAlpha (selected ? 0.28f : 0.10f));
    g.drawRoundedRectangle (bezel.reduced (0.5f), 8.0f * unit, 1.0f);

    // The backlit face. Pressing nudges it down a touch.
    auto face = bezel.reduced (4.0f * unit);
    if (down)
        face.translate (0.0f, 1.2f * unit);

    // Solid lit or dim state, flat like a backlit digital button.
    g.setColour (selected ? juce::Colour (0xfff4f5f7)
                          : juce::Colour (0xff1e2023).brighter (highlighted || down ? 0.12f : 0.0f));
    g.fillRoundedRectangle (face, 5.0f * unit);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.drawRoundedRectangle (face.reduced (0.5f), 5.0f * unit, 1.0f);

    // Printed label: black on the lit face, dim cream on the dark one.
    const bool twoLines = label.containsChar ('\n');
    const float fontSize = face.getHeight() * (twoLines ? 0.30f : 0.34f);
    g.setColour (selected ? juce::Colour (0xff101012)
                          : printWhite.withAlpha (highlighted ? 0.92f : 0.68f));
    g.setFont (printedFont (fontSize, true, 0.10f));
    g.drawFittedText (label, face.toNearestInt().reduced (2, 1),
                      juce::Justification::centred, twoLines ? 2 : 1, 0.85f);

    // Keyboard focus ring, kept subtle and inside the bezel.
    if (hasKeyboardFocus (true))
    {
        g.setColour (amber.withAlpha (0.8f));
        g.drawRoundedRectangle (bezel.reduced (2.5f * unit), 6.0f * unit, 1.4f);
    }
}

} // namespace djdd_sound_color_fx_editor

//==============================================================================
DjddSoundColorFxEditor::DjddSoundColorFxEditor (DjddSoundColorFxProcessor& processor)
    : DjddEditorBase (processor, "Sound Color FX", "Centre = off"),
      fxProcessor (processor),
      effectParameter (dynamic_cast<juce::AudioParameterChoice*> (
          processor.apvts.getParameter ("effect"))),
      effectValue (processor.apvts.getRawParameterValue ("effect")),
      colorKnob (processor.apvts, "color", "COLOR",
                 djdd_sound_color_fx_editor::StripKnob::Kind::color),
      outputKnob (processor.apvts, "output", "OUTPUT",
                  djdd_sound_color_fx_editor::StripKnob::Kind::output)
{
    addAndMakeVisible (colorKnob);
    addAndMakeVisible (outputKnob);

    for (size_t i = 0; i < effectButtons.size(); ++i)
    {
        auto& button = effectButtons[i];
        button = std::make_unique<djdd_sound_color_fx_editor::EffectButton> (
            kButtons[i].label, kButtons[i].choiceIndex);
        const int choiceIndex = kButtons[i].choiceIndex;
        button->onClick = [this, choiceIndex] { selectEffect (choiceIndex); };
        addAndMakeVisible (*button);
    }

    // Follow host automation / preset changes: the listener may fire off
    // the message thread, so it only schedules an async refresh.
    fxProcessor.apvts.addParameterListener ("effect", this);
    refreshButtons();

    // Tall narrow channel strip, resizable proportionally. This
    // overrides the shared shell's wide-window limits.
    setResizable (true, true);
    setResizeLimits (300, 560, 520, 980);
    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio (340.0 / 640.0);
    setSize (340, 640);
}

DjddSoundColorFxEditor::~DjddSoundColorFxEditor()
{
    fxProcessor.apvts.removeParameterListener ("effect", this);
    cancelPendingUpdate();
}

void DjddSoundColorFxEditor::parameterChanged (const juce::String& parameterID, float)
{
    if (parameterID == "effect")
        triggerAsyncUpdate();
}

void DjddSoundColorFxEditor::handleAsyncUpdate()
{
    refreshButtons();
}

void DjddSoundColorFxEditor::selectEffect (int choiceIndex)
{
    if (effectParameter != nullptr)
    {
        effectParameter->beginChangeGesture();
        effectParameter->setValueNotifyingHost (
            effectParameter->convertTo0to1 ((float) choiceIndex));
        effectParameter->endChangeGesture();
    }
    refreshButtons(); // light the button now, don't wait for the listener
}

void DjddSoundColorFxEditor::refreshButtons()
{
    const int current = effectValue != nullptr
                            ? juce::jlimit (0, 5, juce::roundToInt (effectValue->load()))
                            : -1;
    for (auto& button : effectButtons)
        button->setSelected (button->getChoiceIndex() == current);
}

void DjddSoundColorFxEditor::paint (juce::Graphics& g)
{
    DjddEditorBase::paint (g); // header ("SOUND COLOR FX"), footer, background

    // The channel-strip panel fills the content area.
    const auto panel = contentArea().toFloat();
    juce::ColourGradient face (panelTop, panel.getX(), panel.getY(),
                               panelBottom, panel.getX(), panel.getBottom(), false);
    g.setGradientFill (face);
    g.fillRoundedRectangle (panel, 10.0f);

    // One thin flat border around the strip.
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (panel.reduced (0.5f), 10.0f, 1.0f);

    // Printed section divider lines (knob / buttons / output).
    for (const int y : { dividerY1, dividerY2 })
    {
        if (y <= 0)
            continue;
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawLine (panel.getX() + 20.0f, (float) y,
                    panel.getRight() - 20.0f, (float) y, 1.0f);
    }
}

void DjddSoundColorFxEditor::resized()
{
    DjddEditorBase::resized();

    auto area = contentArea();
    const float scale = (float) area.getWidth() / 308.0f; // 1.0 at 340x640
    const int padX = juce::roundToInt (18.0f * scale);
    const int padTop = juce::roundToInt (10.0f * scale);
    const int padBottom = juce::roundToInt (8.0f * scale);

    auto strip = area.reduced (padX, 0);
    strip.removeFromTop (padTop);
    strip.removeFromBottom (padBottom);

    // Proportions of the strip height: big COLOR knob, button grid,
    // small output trim, with printed dividers in the gaps.
    const int totalH = strip.getHeight();
    const int colorH = juce::roundToInt ((float) totalH * 0.380f);
    const int gridH = juce::roundToInt ((float) totalH * 0.375f);
    const int gapH = juce::roundToInt ((float) totalH * 0.038f);
    const int outputH = totalH - colorH - gridH - gapH * 2;

    colorKnob.setBounds (strip.removeFromTop (colorH));
    dividerY1 = strip.getY() + gapH / 2;
    strip.removeFromTop (gapH);

    // Six buttons, 2 columns x 3 rows, in hardware layout order.
    auto grid = strip.removeFromTop (gridH);
    const int gapX = juce::roundToInt (12.0f * scale);
    const int gapY = juce::roundToInt (11.0f * scale);
    const int buttonW = (grid.getWidth() - gapX) / 2;
    const int buttonH = (grid.getHeight() - gapY * 2) / 3;
    for (size_t i = 0; i < effectButtons.size(); ++i)
    {
        const int col = (int) i % 2;
        const int row = (int) i / 2;
        effectButtons[i]->setBounds (grid.getX() + col * (buttonW + gapX),
                                     grid.getY() + row * (buttonH + gapY),
                                     buttonW, buttonH);
    }

    dividerY2 = strip.getY() + gapH / 2;
    strip.removeFromTop (gapH);

    // Output trim: small knob centred in the remaining space.
    const int outputW = juce::jmin (strip.getWidth(),
                                    juce::roundToInt (190.0f * scale));
    outputKnob.setBounds (strip.removeFromTop (outputH)
                              .withSizeKeepingCentre (outputW, outputH));
}
