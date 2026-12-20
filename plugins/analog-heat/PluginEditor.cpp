#include "PluginEditor.h"

namespace
{
const char* kCircuitNames[8] = { "CLEAN BOOST", "SATURATION", "ENHANCEMENT",
                                 "MID DRIVE", "ROUGH CRUNCH", "CLASSIC DIST",
                                 "ROUND FUZZ", "HIGH GAIN" };
const char* kFilterNames[7] = { "LP2", "LP1", "BP", "HP1", "HP2", "BS", "PK" };
const char* kPageNames[4] = { "FLOW", "HEAT", "FX", "MOD" };

struct KnobSpec { const char* id; const char* label; const char* suffix; };
const KnobSpec kHeatKnobs[] = {
    { "drive", "DRIVE", "" }, { "level", "LEVEL", "" }, { "mix", "MIX", "%" },
    { "eqLow", "LOW", "" }, { "eqHigh", "HIGH", "" },
    { "freq", "FREQUENCY", "" }, { "reso", "RESONANCE", "%" },
    { "dirt", "DIRT", "%" }, { "gateThresh", "GATE", "dB" },
};
struct FxBlock { const char* toggleId; const char* name; KnobSpec knobs[3]; int numKnobs; };
const FxBlock kFxBlocks[] = {
    { "delayOn", "DELAY", { { "delayTime", "TIME", "ms" }, { "delayFb", "FEEDBACK", "%" }, { "delayMix", "MIX", "%" } }, 3 },
    { "reverbOn", "REVERB", { { "revSize", "SIZE", "%" }, { "revPredelay", "PRE-DLY", "ms" }, { "revMix", "MIX", "%" } }, 3 },
    { "chorusOn", "CHORUS", { { "choDepth", "DEPTH", "%" }, { "choRate", "RATE", "Hz" }, { "choMix", "MIX", "%" } }, 3 },
    { "warbleOn", "WARBLE", { { "warDepth", "DEPTH", "%" }, { "warMix", "MIX", "%" }, { "", "", "" } }, 2 },
    { "bitsOn", "BITS", { { "bitDepth", "BIT RED", "%" }, { "srr", "SRR", "%" }, { "bitsMix", "MIX", "%" } }, 3 },
    { "compOn", "COMP", { { "compThresh", "THRESH", "dB" }, { "compRatio", "RATIO", "" }, { "compMix", "MIX", "%" } }, 3 },
    { "bassOn", "BASS FOCUS", { { "bassFreq", "XFREQ", "Hz" }, { "bassHp", "HP LVL", "%" }, { "bassLp", "LP LVL", "%" } }, 3 },
};
} // namespace

DjddAnalogHeatEditor::DjddAnalogHeatEditor (DjddAnalogHeatProcessor& processor)
    : DjddEditorBase (processor, "ANALOG HEAT +FX", "Elektron-style analog heat + digital FX"),
      heatProcessor (processor),
      activeToggle (processor.apvts, "active", "ACTIVE"),
      volumeKnob (processor.apvts, "volume", "MAIN VOLUME", "%"),
      flowCombo (processor.apvts, "flowOrder", "FLOW ORDER"),
      heatToggle (processor.apvts, "heatOn", "HEAT BLOCK")
{
    auto& apvts = processor.apvts;

    for (int i = 0; i < 4; ++i)
    {
        pageButtons[(size_t) i].setButtonText (kPageNames[i]);
        pageButtons[(size_t) i].setClickingTogglesState (true);
        pageButtons[(size_t) i].setRadioGroupId (1001);
        pageButtons[(size_t) i].onClick = [this, i] { setPage (i); };
        addAndMakeVisible (pageButtons[(size_t) i]);
    }

    circuitSlider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    circuitSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    circuitSlider.setMouseDragSensitivity (200);
    circuitSlider.setName ("Circuit Selector");
    circuitAttachment = std::make_unique<juce::SliderParameterAttachment> (
        *apvts.getParameter ("circuit"), circuitSlider);
    circuitSlider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (circuitSlider);

    for (const auto& spec : kHeatKnobs)
    {
        heatKnobs.push_back (std::make_unique<DjddKnob> (apvts, spec.id, spec.label, spec.suffix));
        addAndMakeVisible (*heatKnobs.back());
    }

    for (int i = 0; i < 7; ++i)
    {
        filterButtons[(size_t) i].setButtonText (kFilterNames[i]);
        filterButtons[(size_t) i].setClickingTogglesState (true);
        filterButtons[(size_t) i].setRadioGroupId (1002);
        filterButtons[(size_t) i].onClick = [this, i]
        {
            if (auto* p = heatProcessor.apvts.getParameter ("filterType"))
                p->setValueNotifyingHost (p->convertTo0to1 ((float) i));
            refreshFilterButtons();
        };
        addAndMakeVisible (filterButtons[(size_t) i]);
    }

    addAndMakeVisible (activeToggle);
    addAndMakeVisible (volumeKnob);

    for (const auto& block : kFxBlocks)
    {
        fxToggles.push_back (std::make_unique<DjddToggle> (apvts, block.toggleId, block.name));
        addChildComponent (*fxToggles.back());
        for (int k = 0; k < block.numKnobs; ++k)
        {
            fxKnobs.push_back (std::make_unique<DjddKnob> (
                apvts, block.knobs[k].id, block.knobs[k].label, block.knobs[k].suffix));
            addChildComponent (*fxKnobs.back());
        }
    }

    const KnobSpec modSpecs[] = {
        { "envFilter", "ENV>FILTER", "" }, { "envDrive", "ENV>DRIVE", "" },
        { "lfo1Rate", "LFO1 RATE", "Hz" }, { "lfo1Depth", "LFO1 DEPTH", "" },
        { "lfo2Rate", "LFO2 RATE", "Hz" }, { "lfo2Depth", "LFO2 DEPTH", "" },
        { "lfo3Rate", "LFO3 RATE", "Hz" }, { "lfo3Depth", "LFO3 DEPTH", "" },
    };
    for (const auto& spec : modSpecs)
    {
        modKnobs.push_back (std::make_unique<DjddKnob> (apvts, spec.id, spec.label, spec.suffix));
        addChildComponent (*modKnobs.back());
    }
    for (int i = 1; i <= 3; ++i)
    {
        modCombos.push_back (std::make_unique<DjddCombo> (
            apvts, "lfo" + juce::String (i) + "Dest", "LFO" + juce::String (i) + " DEST"));
        addChildComponent (*modCombos.back());
    }

    addChildComponent (flowCombo);
    addChildComponent (heatToggle);

    setResizable (true, true);
    setResizeLimits (720, 520, 1400, 1000);
    setSize (900, 640);
    setPage (1);
    refreshFilterButtons();
    poller.onTick = [this] { repaint (screenBounds); };
    poller.startTimerHz (8);
}

DjddAnalogHeatEditor::~DjddAnalogHeatEditor() { poller.stopTimer(); }

void DjddAnalogHeatEditor::setPage (int page)
{
    currentPage = page;
    for (int i = 0; i < 4; ++i)
        pageButtons[(size_t) i].setToggleState (i == page, juce::dontSendNotification);
    const bool heat = page == 1, fx = page == 2, mod = page == 3, flow = page == 0;
    circuitSlider.setVisible (heat);
    for (auto& k : heatKnobs) k->setVisible (heat);
    for (auto& b : filterButtons) b.setVisible (heat);
    for (auto& t : fxToggles) t->setVisible (fx);
    for (auto& k : fxKnobs) k->setVisible (fx);
    for (auto& k : modKnobs) k->setVisible (mod);
    for (auto& c : modCombos) c->setVisible (mod);
    flowCombo.setVisible (flow);
    heatToggle.setVisible (flow);
    resized();
    repaint();
}

void DjddAnalogHeatEditor::refreshFilterButtons()
{
    const int sel = (int) heatProcessor.apvts.getRawParameterValue ("filterType")->load();
    for (int i = 0; i < 7; ++i)
        filterButtons[(size_t) i].setToggleState (i == sel, juce::dontSendNotification);
}

void DjddAnalogHeatEditor::resized()
{
    DjddEditorBase::resized();
    panelBounds = contentArea().reduced (10);
    auto area = panelBounds.reduced (16);

    auto topRow = area.removeFromTop (86);
    auto tabs = topRow.removeFromLeft (300);
    for (auto& b : pageButtons)
        b.setBounds (tabs.removeFromLeft (72).reduced (3, 22));
    auto right = topRow.removeFromRight (210);
    volumeKnob.setBounds (right.removeFromRight (104));
    activeToggle.setBounds (right.reduced (4, 24));
    screenBounds = topRow.reduced (14, 8);

    area.removeFromTop (10);
    area.removeFromBottom (38); // silkscreen name zone
    if (currentPage == 1)
    {
        auto left = area.removeFromLeft (300);
        selectorBounds = left.removeFromTop (left.getHeight() - 44);
        circuitSlider.setBounds (selectorBounds.reduced (78, 58));
        auto knobs = area;
        const int cols = 3, rows = 3;
        const int kw = knobs.getWidth() / cols, kh = (knobs.getHeight() - 52) / rows;
        for (size_t i = 0; i < heatKnobs.size(); ++i)
        {
            const int col = (int) i % cols, row = (int) i / cols;
            heatKnobs[i]->setBounds (knobs.getX() + col * kw, knobs.getY() + row * kh, kw, kh);
        }
        auto filterRow = area.removeFromBottom (44);
        const int bw = filterRow.getWidth() / 7;
        for (int i = 0; i < 7; ++i)
            filterButtons[(size_t) i].setBounds (filterRow.getX() + i * bw,
                                                 filterRow.getY() + 12, bw - 6, 28);
    }
    else if (currentPage == 2)
    {
        const int cols = 7;
        const int kw = area.getWidth() / cols;
        size_t knobIndex = 0;
        for (int c = 0; c < cols; ++c)
        {
            auto col = juce::Rectangle<int> (area.getX() + c * kw, area.getY(), kw, area.getHeight());
            fxToggles[(size_t) c]->setBounds (col.removeFromTop (44).reduced (4));
            const int kh = col.getHeight() / 3;
            for (int k = 0; k < kFxBlocks[c].numKnobs; ++k)
                fxKnobs[knobIndex++]->setBounds (col.removeFromTop (kh).reduced (2));
        }
    }
    else if (currentPage == 3)
    {
        const int cols = 4;
        const int kw = area.getWidth() / cols, kh = (area.getHeight() - 70) / 2;
        for (size_t i = 0; i < modKnobs.size(); ++i)
        {
            const int col = (int) i % cols, row = (int) i / cols;
            modKnobs[i]->setBounds (area.getX() + col * kw, area.getY() + row * kh, kw, kh);
        }
        auto comboRow = area.removeFromBottom (64);
        const int cw = comboRow.getWidth() / 3;
        for (size_t i = 0; i < modCombos.size(); ++i)
            modCombos[i]->setBounds (comboRow.getX() + (int) i * cw, comboRow.getY(), cw, 64);
    }
    else
    {
        flowCombo.setBounds (area.removeFromTop (80).reduced (180, 8));
        heatToggle.setBounds (area.removeFromTop (60).reduced (300, 8));
    }
}

void DjddAnalogHeatEditor::paint (juce::Graphics& g)
{
    DjddEditorBase::paint (g);

    // Black desktop box
    g.setColour (juce::Colour (0xff101012));
    g.fillRoundedRectangle (panelBounds.toFloat(), 14.0f);
    g.setColour (DjddColours::border);
    g.drawRoundedRectangle (panelBounds.toFloat(), 14.0f, 1.0f);

    // Printed name, bottom-left of panel like the hardware silkscreen
    g.setColour (DjddColours::text);
    g.setFont (juce::Font (juce::FontOptions (17.0f)).boldened());
    g.drawText ("ANALOG HEAT +FX",
                panelBounds.getX() + 18, panelBounds.getBottom() - 34, 300, 22,
                juce::Justification::centredLeft);
    g.setColour (DjddColours::muted);
    g.setFont (juce::Font (juce::FontOptions (10.0f)));
    g.drawText ("STEREO ANALOG SOUND PROCESSOR",
                panelBounds.getX() + 18, panelBounds.getBottom() - 16, 300, 14,
                juce::Justification::centredLeft);

    // OLED screen
    g.setColour (juce::Colour (0xff05070a));
    g.fillRoundedRectangle (screenBounds.toFloat(), 6.0f);
    g.setColour (DjddColours::accentDim);
    g.drawRoundedRectangle (screenBounds.toFloat(), 6.0f, 1.0f);
    auto& apvts = heatProcessor.apvts;
    const int circuit = (int) apvts.getRawParameterValue ("circuit")->load();
    g.setColour (DjddColours::accent);
    g.setFont (juce::Font (juce::FontOptions (15.0f)).boldened());
    g.drawText (juce::String (kPageNames[currentPage]) + "  ·  " + kCircuitNames[circuit],
                screenBounds.reduced (10, 4).removeFromTop (22),
                juce::Justification::centredLeft);
    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    g.setColour (DjddColours::text);
    const auto line2 = "DRIVE " + juce::String ((int) apvts.getRawParameterValue ("drive")->load())
        + "   LEVEL " + juce::String ((int) apvts.getRawParameterValue ("level")->load())
        + "   MIX " + juce::String ((int) apvts.getRawParameterValue ("mix")->load()) + "%"
        + "   FILTER " + kFilterNames[(int) apvts.getRawParameterValue ("filterType")->load()];
    g.drawText (line2, screenBounds.reduced (10, 4).removeFromBottom (22),
                juce::Justification::centredLeft);

    if (currentPage == 1)
    {
        // Circuit names around the selector
        const auto centre = selectorBounds.getCentre().toFloat();
        const float radius = (float) juce::jmin (selectorBounds.getWidth(),
                                                 selectorBounds.getHeight()) * 0.36f;
        g.setFont (juce::Font (juce::FontOptions (9.5f)).boldened());
        for (int i = 0; i < 8; ++i)
        {
            const float angle = juce::MathConstants<float>::pi * 0.75f
                              + (float) i / 7.0f * juce::MathConstants<float>::pi * 1.5f;
            const auto p = centre + juce::Point<float> (std::cos (angle), std::sin (angle)) * radius;
            g.setColour (i == circuit ? DjddColours::accent : DjddColours::muted);
            g.drawText (kCircuitNames[i],
                        juce::Rectangle<float> (p.x - 52, p.y - 8, 104, 16),
                        juce::Justification::centred);
            g.fillEllipse (centre.x + std::cos (angle) * (radius - 34) - 2.5f,
                           centre.y + std::sin (angle) * (radius - 34) - 2.5f, 5, 5);
        }
        g.setColour (DjddColours::muted);
        g.setFont (juce::Font (juce::FontOptions (11.0f)).boldened());
        g.drawText ("CIRCUIT SELECTOR",
                    selectorBounds.getX(), selectorBounds.getBottom() + 6,
                    selectorBounds.getWidth(), 18, juce::Justification::centred);
    }
    else if (currentPage == 0)
    {
        g.setColour (DjddColours::text);
        g.setFont (juce::Font (juce::FontOptions (15.0f)).boldened());
        const char* blocks[8] = { "HEAT", "BITS", "WARBLE", "CHORUS",
                                  "DELAY", "REVERB", "COMP", "BASS FOCUS" };
        auto row = panelBounds.reduced (60).removeFromBottom (150).removeFromTop (54);
        const int bw = row.getWidth() / 8;
        g.setFont (juce::Font (juce::FontOptions (11.0f)).boldened());
        for (int i = 0; i < 8; ++i)
        {
            auto box = juce::Rectangle<int> (row.getX() + i * bw, row.getY(), bw - 10, 54);
            g.setColour (i == 0 ? DjddColours::accent : DjddColours::panelLight);
            g.fillRoundedRectangle (box.toFloat(), 8.0f);
            g.setColour (i == 0 ? DjddColours::background : DjddColours::text);
            g.drawText (blocks[i], box, juce::Justification::centred);
            if (i < 7)
            {
                g.setColour (DjddColours::muted);
                g.drawText (">", box.getRight() - 2, box.getY(), 14, 54,
                            juce::Justification::centred);
            }
        }
    }
}
