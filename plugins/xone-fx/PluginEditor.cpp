#include "PluginEditor.h"

#include <cmath>

namespace
{
// Xone:92 filter section, clean flat digital style: silver panel,
// dark charcoal VCF inset, white print inside it, red LEDs.
const juce::Colour panelTop    { 0xffd8dade };
const juce::Colour panelBottom { 0xffc4c7cc };
const juce::Colour insetTop    { 0xff26282e };
const juce::Colour insetBottom { 0xff1b1d21 };
const juce::Colour printWhite  { 0xfff2efe6 };
const juce::Colour printMuted  { 0xff9a9da6 };
const juce::Colour printDark   { 0xff1c1e22 };
const juce::Colour ledRed      { 0xffff3b26 };
const juce::Colour amber       { 0xfff5a84a };

constexpr float rotaryStart = juce::MathConstants<float>::pi * 1.25f;
constexpr float rotaryEnd   = juce::MathConstants<float>::pi * 2.75f;

juce::Point<float> polar (juce::Point<float> centre, float radius, float angle)
{
    return { centre.x + radius * std::sin (angle),
             centre.y - radius * std::cos (angle) };
}

juce::Font printedFont (float size, bool bold, float kerning = 0.0f)
{
    auto font = juce::Font (juce::FontOptions (size).withStyle (bold ? "Bold" : "Regular"));
    font.setExtraKerningFactor (kerning);
    return font;
}

// Mirrors the processor: FREQ % -> log sweep 30 Hz..20 kHz.
float freqHzForPercent (float percent)
{
    return 30.0f * std::pow (20000.0f / 30.0f,
                             juce::jlimit (0.0f, 100.0f, percent) * 0.01f);
}

// Mirrors the processor: RES % -> damping k, Q = 1/k.
float qForPercent (float percent)
{
    const float r = juce::jlimit (0.0f, 1.0f, percent * 0.01f);
    const float k = 1.41421356f * std::pow (0.045f / 1.41421356f, std::pow (r, 1.4f));
    return 1.0f / k;
}

juce::String formatHz (float hz)
{
    if (hz >= 10000.0f)
        return juce::String (hz / 1000.0f, 1) + " kHz";
    if (hz >= 1000.0f)
        return juce::String (hz / 1000.0f, 2) + " kHz";
    return juce::String ((int) std::round (hz)) + " Hz";
}

// Flat value arc around a knob: faint full-travel track, coloured
// fill from the minimum (FREQ / RES are unipolar).
void drawValueArc (juce::Graphics& g, juce::Point<float> centre, float radius,
                   float startAngle, float endAngle, float proportion,
                   juce::Colour colour)
{
    juce::Path track;
    track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f,
                         startAngle, endAngle, true);
    g.setColour (juce::Colours::white.withAlpha (0.14f));
    g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));
    if (proportion > 0.005f)
    {
        juce::Path arc;
        arc.addCentredArc (centre.x, centre.y, radius, radius, 0.0f,
                           startAngle, startAngle + proportion * (endAngle - startAngle),
                           true);
        g.setColour (colour);
        g.strokePath (arc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
    }
}

void paintSilverPanel (juce::Graphics& g, juce::Rectangle<float> panel)
{
    // Flat silver panel: subtle vertical gradient, hairline border,
    // one soft shadow. No brushed texture, sheen or screws.
    g.setColour (juce::Colours::black.withAlpha (0.18f));
    g.fillRoundedRectangle (panel.translated (0.0f, 3.0f), 10.0f);

    juce::ColourGradient face (panelTop, panel.getX(), panel.getY(),
                               panelBottom, panel.getX(), panel.getBottom(), false);
    g.setGradientFill (face);
    g.fillRoundedRectangle (panel, 10.0f);
    g.setColour (juce::Colours::black.withAlpha (0.28f));
    g.drawRoundedRectangle (panel.reduced (0.5f), 10.0f, 1.0f);
}

void paintDarkInset (juce::Graphics& g, juce::Rectangle<float> inset)
{
    // Flat charcoal VCF section: subtle gradient, hairline border.
    juce::ColourGradient face (insetTop, inset.getX(), inset.getY(),
                               insetBottom, inset.getX(), inset.getBottom(), false);
    g.setGradientFill (face);
    g.fillRoundedRectangle (inset, 9.0f);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.drawRoundedRectangle (inset.reduced (0.5f), 9.0f, 1.0f);
}

void drawLed (juce::Graphics& g, juce::Point<float> centre, float radius, bool lit)
{
    // Flat LED: solid lit red (one faint halo) or dim dark red.
    if (lit)
    {
        g.setColour (ledRed.withAlpha (0.16f));
        const float r = radius + 3.0f;
        g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (centre));
    }
    g.setColour (lit ? ledRed : juce::Colour (0xff3a2422));
    g.fillEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre));
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.drawEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre), 1.0f);
}
} // namespace

namespace djdd_xone_fx_editor
{

//==============================================================================
void FilterKnobLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y,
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

    drawValueArc (g, centre, radius - 1.5f, rotaryStartAngle, rotaryEndAngle,
                  sliderPosProportional, capColour);

    // Flat knob: dark circle, hairline ring, flat colour cap.
    const float bodyR = radius - 7.0f;
    g.setColour (juce::Colours::black.withAlpha (0.28f));
    g.fillEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f)
                       .withCentre (centre.translated (0.0f, 2.0f)));
    g.setColour (active ? juce::Colour (0xff33363e) : juce::Colour (0xff2a2d34));
    g.fillEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre));
    g.setColour (juce::Colours::white.withAlpha (active ? 0.32f : 0.16f));
    g.drawEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre), 1.0f);

    const float capR = bodyR * 0.60f;
    g.setColour (active ? capColour.brighter (0.18f) : capColour);
    g.fillEllipse (juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (centre));
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.drawEllipse (juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (centre), 1.0f);

    const float angle = rotaryStartAngle
                        + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
    juce::Path pointer;
    pointer.startNewSubPath (polar (centre, capR * 0.14f, angle));
    pointer.lineTo (polar (centre, bodyR - radius * 0.06f, angle));
    g.setColour (juce::Colour (0xfff5f2e8));
    g.strokePath (pointer, juce::PathStrokeType (juce::jmax (3.0f, radius * 0.075f),
                                                 juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));

    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (juce::Rectangle<float> (radius * 0.09f, radius * 0.09f).withCentre (centre));
}

//==============================================================================
FilterKnob::FilterKnob (juce::AudioProcessorValueTreeState& apvts,
                        const juce::String& paramId,
                        const juce::String& label,
                        const juce::String& leftPrint,
                        const juce::String& rightPrint,
                        juce::Colour capColour,
                        Kind kindIn,
                        float knobFractionIn)
    : name (label),
      leftText (leftPrint),
      rightText (rightPrint),
      kind (kindIn),
      knobFraction (knobFractionIn),
      lookAndFeel (capColour)
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setRotaryParameters (rotaryStart, rotaryEnd, true);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setMouseDragSensitivity (320);
    slider.setVelocityModeParameters (0.6, 1, 0.0, false);
    slider.setPopupDisplayEnabled (false, false, nullptr);
    slider.setName (label);
    slider.setTitle (label);
    slider.setTooltip (label + " - drag vertically, Shift for fine, double-click to reset");
    slider.setLookAndFeel (&lookAndFeel);
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);

    if (auto* parameter = apvts.getParameter (paramId))
    {
        const auto defaultValue = parameter->convertFrom0to1 (parameter->getDefaultValue());
        slider.setDoubleClickReturnValue (true, defaultValue);
        attachment = std::make_unique<juce::SliderParameterAttachment> (*parameter, slider);
    }
}

FilterKnob::~FilterKnob()
{
    slider.setLookAndFeel (nullptr);
}

juce::String FilterKnob::readoutText() const
{
    const float value = (float) slider.getValue();
    if (kind == Kind::frequency)
        return formatHz (freqHzForPercent (value));
    return "Q " + juce::String (qForPercent (value), 1);
}

void FilterKnob::resized()
{
    auto area = getLocalBounds();
    labelBounds = area.removeFromTop (24);
    scaleBounds = area.removeFromBottom (24);

    const int knobSize = juce::jmin ((int) std::round ((float) area.getWidth() * knobFraction),
                                     area.getHeight() - 8);
    knobBounds = juce::Rectangle<int> (knobSize, knobSize)
                     .withCentre ({ area.getCentreX(), area.getCentreY() });
    slider.setBounds (knobBounds);
}

void FilterKnob::paint (juce::Graphics& g)
{
    const auto centre = knobBounds.toFloat().getCentre();
    const float knobR = (float) knobBounds.getWidth() * 0.5f;

    g.setColour (printWhite);
    g.setFont (printedFont (juce::jlimit (13.0f, 17.0f, knobR * 0.20f), true, 0.30f));
    g.drawText (name, labelBounds, juce::Justification::centred, false);

    // Tick ring with an amber marker at the FREQ centre / RES minimum
    // end of travel, where the defaults sit.
    constexpr int numTicks = 11;
    for (int i = 0; i < numTicks; ++i)
    {
        const float proportion = (float) i / (float) (numTicks - 1);
        const float angle = rotaryStart + proportion * (rotaryEnd - rotaryStart);
        const bool isEnd = (i == 0 || i == numTicks - 1);
        const bool isDefault = (kind == Kind::frequency) ? (i == (numTicks - 1) / 2) : (i == 0);
        const float inner = knobR + 6.0f;
        const float outer = inner + (isDefault ? 12.0f : (isEnd ? 10.0f : 6.0f));
        g.setColour (isDefault ? amber : printWhite.withAlpha (isEnd ? 0.9f : 0.45f));
        g.drawLine ({ polar (centre, inner, angle), polar (centre, outer, angle) },
                    isDefault || isEnd ? 2.4f : 1.4f);
    }

    g.setFont (printedFont (11.5f, true, 0.05f));
    g.setColour (printWhite);
    auto leftScale = scaleBounds.withX (knobBounds.getX() - 6)
                                .withWidth (knobBounds.getWidth() / 2);
    auto rightScale = scaleBounds.withX (knobBounds.getCentreX())
                                 .withWidth (knobBounds.getWidth() / 2 + 6);
    g.drawText (leftText, leftScale, juce::Justification::centredLeft, false);
    g.drawText (rightText, rightScale, juce::Justification::centredRight, false);

    // Readout pill centred under the knob.
    const auto text = readoutText();
    g.setFont (printedFont (12.0f, true, 0.03f));
    const int pillW = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text) + 18;
    auto pill = juce::Rectangle<int> (pillW, 20)
                    .withCentre ({ scaleBounds.getCentreX(), scaleBounds.getCentreY() })
                    .toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (pill, 5.0f);
    g.setColour (juce::Colours::white.withAlpha (0.16f));
    g.drawRoundedRectangle (pill.reduced (0.5f), 5.0f, 1.0f);
    g.setColour (printWhite);
    g.drawText (text, pill.toNearestInt(), juce::Justification::centred, false);
}

//==============================================================================
ResponseButton::ResponseButton (juce::AudioProcessorValueTreeState& apvts,
                                const juce::String& paramId,
                                const juce::String& label,
                                Response responseIn)
    : response (responseIn)
{
    setClickingTogglesState (true);
    setButtonText (label);
    setName (label);
    setTitle (label);
    setTooltip (label + " - toggle filter response (responses combine; none on = dry)");

    if (auto* parameter = apvts.getParameter (paramId))
    {
        attachment = std::make_unique<juce::ButtonParameterAttachment> (*parameter, *this);
        attachment->sendInitialUpdate();
    }
}

void ResponseButton::paintButton (juce::Graphics& g, bool shouldDrawButtonAsHighlighted,
                                  bool shouldDrawButtonAsDown)
{
    const bool on = getToggleState();
    auto cap = getLocalBounds().toFloat().reduced (4.0f);

    // Flat button: lit (dark red wash, red border) or dim; hover /
    // press only brighten the fill slightly. No bevel or shadow.
    const bool pressed = shouldDrawButtonAsDown;
    g.setColour (on ? (pressed ? juce::Colour (0xff4a2721) : juce::Colour (0xff3d211c))
                    : (pressed || shouldDrawButtonAsHighlighted
                           ? juce::Colour (0xff34373f) : juce::Colour (0xff2b2e35)));
    g.fillRoundedRectangle (cap, 8.0f);
    g.setColour (on ? ledRed.withAlpha (0.9f)
                    : juce::Colours::white.withAlpha (shouldDrawButtonAsHighlighted ? 0.28f : 0.14f));
    g.drawRoundedRectangle (cap.reduced (0.5f), 8.0f, on ? 1.5f : 1.0f);

    // LED top-centre of the cap.
    drawLed (g, { cap.getCentreX(), cap.getY() + 13.0f }, 4.5f, on);

    // Response-curve glyph: the classic HPF / BPF / LPF silkscreen.
    auto glyph = juce::Rectangle<float> (cap.getWidth() * 0.52f, 15.0f)
                     .withCentre ({ cap.getCentreX(), cap.getY() + 33.0f });
    juce::Path curve;
    const float gx = glyph.getX(), gy = glyph.getY();
    const float gw = glyph.getWidth(), gh = glyph.getHeight();
    switch (response)
    {
        case Response::highPass:
            curve.startNewSubPath (gx, gy + gh);
            curve.quadraticTo (gx + gw * 0.45f, gy + gh, gx + gw * 0.55f, gy + gh * 0.25f);
            curve.lineTo (gx + gw, gy + gh * 0.25f);
            break;
        case Response::bandPass:
            curve.startNewSubPath (gx, gy + gh);
            curve.quadraticTo (gx + gw * 0.30f, gy + gh, gx + gw * 0.42f, gy + gh * 0.2f);
            curve.quadraticTo (gx + gw * 0.50f, gy, gx + gw * 0.58f, gy + gh * 0.2f);
            curve.quadraticTo (gx + gw * 0.70f, gy + gh, gx + gw, gy + gh);
            break;
        case Response::lowPass:
            curve.startNewSubPath (gx, gy + gh * 0.25f);
            curve.lineTo (gx + gw * 0.45f, gy + gh * 0.25f);
            curve.quadraticTo (gx + gw * 0.55f, gy + gh, gx + gw, gy + gh);
            break;
    }
    g.setColour (on ? printWhite : printMuted.withAlpha (0.8f));
    g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));

    // Label under the glyph.
    g.setColour (on ? printWhite : printMuted);
    g.setFont (printedFont (14.0f, true, 0.26f));
    g.drawText (getButtonText(),
                cap.withTrimmedTop (cap.getHeight() - 24.0f).toNearestInt(),
                juce::Justification::centred, false);
}

} // namespace djdd_xone_fx_editor

//==============================================================================
DjddXoneFxEditor::DjddXoneFxEditor (DjddXoneFxProcessor& processor)
    : DjddEditorBase (processor, "XONE FX", "VCF filter - HPF / BPF / LPF, none on = dry"),
      fxProcessor (processor),
      hpfValue (processor.apvts.getRawParameterValue ("hpf")),
      bpfValue (processor.apvts.getRawParameterValue ("bpf")),
      lpfValue (processor.apvts.getRawParameterValue ("lpf")),
      freqKnob (processor.apvts, "freq", "FREQ", "30", "20k",
                juce::Colour (0xffd8402e), djdd_xone_fx_editor::FilterKnob::Kind::frequency, 0.86f),
      resKnob (processor.apvts, "res", "RES", "MIN", "MAX",
               juce::Colour (0xffe8a13a), djdd_xone_fx_editor::FilterKnob::Kind::resonance, 0.72f),
      hpfButton (processor.apvts, "hpf", "HPF",
                 djdd_xone_fx_editor::ResponseButton::Response::highPass),
      bpfButton (processor.apvts, "bpf", "BPF",
                 djdd_xone_fx_editor::ResponseButton::Response::bandPass),
      lpfButton (processor.apvts, "lpf", "LPF",
                 djdd_xone_fx_editor::ResponseButton::Response::lowPass)
{
    addAndMakeVisible (freqKnob);
    addAndMakeVisible (resKnob);
    addAndMakeVisible (hpfButton);
    addAndMakeVisible (bpfButton);
    addAndMakeVisible (lpfButton);

    fxProcessor.apvts.addParameterListener ("hpf", this);
    fxProcessor.apvts.addParameterListener ("bpf", this);
    fxProcessor.apvts.addParameterListener ("lpf", this);

    setResizable (true, true);
    setResizeLimits (340, 450, 630, 840);
    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio (420.0 / 560.0);
    setSize (420, 560);
}

DjddXoneFxEditor::~DjddXoneFxEditor()
{
    fxProcessor.apvts.removeParameterListener ("hpf", this);
    fxProcessor.apvts.removeParameterListener ("bpf", this);
    fxProcessor.apvts.removeParameterListener ("lpf", this);
    cancelPendingUpdate();
}

void DjddXoneFxEditor::parameterChanged (const juce::String&, float)
{
    // May arrive off the message thread; hop back before repainting.
    triggerAsyncUpdate();
}

void DjddXoneFxEditor::handleAsyncUpdate()
{
    repaint();
}

bool DjddXoneFxEditor::anyResponseOn() const
{
    auto on = [] (const std::atomic<float>* v) { return v != nullptr && v->load() > 0.5f; };
    return on (hpfValue) || on (bpfValue) || on (lpfValue);
}

void DjddXoneFxEditor::paint (juce::Graphics& g)
{
    DjddEditorBase::paint (g); // header, footer, background

    const auto panel = contentArea().toFloat();
    paintSilverPanel (g, panel);

    if (! insetBounds.isEmpty())
        paintDarkInset (g, insetBounds.toFloat());

    // Section caption on the silver, with the FILTER lamp: lit red
    // whenever any response is engaged, like the hardware ON switch.
    if (! captionBounds.isEmpty())
    {
        const bool on = anyResponseOn();
        g.setColour (printDark);
        g.setFont (printedFont (12.0f, true, 0.42f));
        g.drawText ("VCF FILTER", captionBounds, juce::Justification::centred, false);

        const auto lampCentre = juce::Point<float> ((float) captionBounds.getRight() - 52.0f,
                                                    (float) captionBounds.getCentreY());
        drawLed (g, lampCentre, 5.0f, on);
        g.setColour (on ? ledRed.darker (0.1f) : printMuted);
        g.setFont (printedFont (9.5f, true, 0.22f));
        g.drawText ("ON", juce::Rectangle<int> (30, 16)
                              .withCentre ({ (int) lampCentre.x + 24, captionBounds.getCentreY() }),
                    juce::Justification::centredLeft, false);
    }
}

void DjddXoneFxEditor::resized()
{
    DjddEditorBase::resized(); // activation overlay first

    auto panel = contentArea();
    captionBounds = panel.removeFromTop (28);
    insetBounds = panel.reduced (12, 6);

    auto area = insetBounds.reduced (10, 8);
    const int buttonHeight = juce::jlimit (72, 96, area.getHeight() / 5);
    auto buttonRow = area.removeFromBottom (buttonHeight);
    area.removeFromBottom (8);

    // Big FREQ left, smaller RES right, centres aligned.
    const int freqWidth = (int) std::round ((float) area.getWidth() * 0.58f);
    freqKnob.setBounds (area.withWidth (freqWidth));
    resKnob.setBounds (area.withX (area.getX() + freqWidth)
                           .withWidth (area.getWidth() - freqWidth));

    const int buttonWidth = buttonRow.getWidth() / 3;
    hpfButton.setBounds (buttonRow.withWidth (buttonWidth));
    bpfButton.setBounds (buttonRow.withX (buttonRow.getX() + buttonWidth)
                                  .withWidth (buttonWidth));
    lpfButton.setBounds (buttonRow.withX (buttonRow.getX() + buttonWidth * 2)
                                  .withWidth (buttonRow.getWidth() - buttonWidth * 2));
}
