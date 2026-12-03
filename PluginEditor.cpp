#include "PluginEditor.h"

namespace
{
const juce::Colour kBg      (0xff14161b);
const juce::Colour kPanel   (0xff1d2027);
const juce::Colour kAccent  (0xff3ddc97);
const juce::Colour kWarn    (0xffffb454);
const juce::Colour kTextDim (0xff8b93a1);

juce::String midiToName (int midi)
{
    return juce::String (uz::noteName (midi)) + juce::String (midi / 12 - 1);
}
} // namespace

UzTuneEditor::UzTuneEditor (UzTuneProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setSize (560, 390);

    // key / scale drop-downs
    for (int i = 0; i < 12; ++i)
        keyBox.addItem (uz::noteName (i), i + 1);
    for (int i = 0; i < uz::kNumScales; ++i)
        scaleBox.addItem (uz::kScales[i].name, i + 1);

    keyLabel.setText ("Key", juce::dontSendNotification);
    scaleLabel.setText ("Scale", juce::dontSendNotification);
    for (auto* l : { &keyLabel, &scaleLabel })
    {
        l->setColour (juce::Label::textColourId, kTextDim);
        l->setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (*l);
    }
    addAndMakeVisible (keyBox);
    addAndMakeVisible (scaleBox);

    setupKnob (retuneKnob, retuneLabel, "Retune speed", " ms");
    setupKnob (amountKnob, amountLabel, "Amount", " %");
    setupKnob (refKnob,    refLabel,    "A4 pitch", " Hz");

    keyAtt    = std::make_unique<ComboAtt>  (proc.apvts, "key",    keyBox);
    scaleAtt  = std::make_unique<ComboAtt>  (proc.apvts, "scale",  scaleBox);
    retuneAtt = std::make_unique<SliderAtt> (proc.apvts, "retune", retuneKnob);
    amountAtt = std::make_unique<SliderAtt> (proc.apvts, "amount", amountKnob);
    refAtt    = std::make_unique<SliderAtt> (proc.apvts, "ref",    refKnob);

    startTimerHz (30);
}

UzTuneEditor::~UzTuneEditor()
{
    stopTimer();
}

void UzTuneEditor::setupKnob (juce::Slider& s, juce::Label& l, const juce::String& text, const juce::String& suffix)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 20);
    s.setTextValueSuffix (suffix);
    s.setColour (juce::Slider::rotarySliderFillColourId, kAccent);
    s.setColour (juce::Slider::thumbColourId, juce::Colours::white);
    s.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
    s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (s);

    l.setText (text, juce::dontSendNotification);
    l.setJustificationType (juce::Justification::centred);
    l.setColour (juce::Label::textColourId, kTextDim);
    addAndMakeVisible (l);
}

void UzTuneEditor::timerCallback()
{
    const float d = proc.engine.detectedMidi.load();
    const float t = proc.engine.targetMidi.load();
    if (std::abs (d - shownDetected) > 0.005f || std::abs (t - shownTarget) > 0.01f)
    {
        shownDetected = d;
        shownTarget   = t;
        repaint (tunerArea);
    }
}

void UzTuneEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBg);

    g.setColour (juce::Colours::white);
    g.setFont (juce::Font (juce::FontOptions (22.0f, juce::Font::bold)));
    g.drawText ("UzTune", 20, 12, 200, 28, juce::Justification::centredLeft);
    g.setColour (kTextDim);
    g.setFont (juce::Font (juce::FontOptions (13.0f)));
    g.drawText ("automatic pitch correction to a musical scale", 120, 16, 360, 22, juce::Justification::centredLeft);

    // ---- tuner panel
    g.setColour (kPanel);
    g.fillRoundedRectangle (tunerArea.toFloat(), 10.0f);

    const bool active = shownDetected >= 0.0f && shownTarget >= 0.0f;
    auto area = tunerArea.reduced (14, 10);

    g.setColour (kTextDim);
    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    g.drawText ("TARGET NOTE", area.removeFromTop (16), juce::Justification::centredLeft);

    g.setColour (active ? juce::Colours::white : kTextDim);
    g.setFont (juce::Font (juce::FontOptions (46.0f, juce::Font::bold)));
    g.drawText (active ? midiToName ((int) shownTarget) : juce::String ("--"),
                area.removeFromTop (54), juce::Justification::centredLeft);

    const float cents = active ? (shownDetected - shownTarget) * 100.0f : 0.0f;
    g.setFont (juce::Font (juce::FontOptions (14.0f)));
    g.setColour (active ? (std::abs (cents) < 10.0f ? kAccent : kWarn) : kTextDim);
    const int centsInt = juce::roundToInt (cents);
    g.drawText (active ? "singer: " + midiToName ((int) std::round (shownDetected)) + "  (" + (centsInt > 0 ? "+" : "") + juce::String (centsInt) + " cents)"
                       : juce::String ("waiting for a voice..."),
                area.removeFromTop (22), juce::Justification::centredLeft);

    // cents bar  -50 ... +50
    auto bar = area.removeFromBottom (26).reduced (0, 6).toFloat();
    g.setColour (juce::Colour (0xff2a2e38));
    g.fillRoundedRectangle (bar, 4.0f);
    g.setColour (kTextDim);
    g.fillRect (bar.getCentreX() - 1.0f, bar.getY() - 3.0f, 2.0f, bar.getHeight() + 6.0f);
    if (active)
    {
        const float x = bar.getCentreX() + juce::jlimit (-50.0f, 50.0f, cents) / 50.0f * (bar.getWidth() * 0.5f);
        g.setColour (std::abs (cents) < 10.0f ? kAccent : kWarn);
        g.fillEllipse (x - 6.0f, bar.getCentreY() - 6.0f, 12.0f, 12.0f);
    }
}

void UzTuneEditor::resized()
{
    auto r = getLocalBounds().reduced (20);
    r.removeFromTop (34);

    // left: tuner panel, right: key + scale
    auto left = r.removeFromLeft (r.getWidth() * 55 / 100);
    tunerArea = left.removeFromTop (140);

    r.removeFromLeft (16);
    auto row1 = r.removeFromTop (34);
    keyLabel.setBounds (row1.removeFromLeft (52));
    keyBox.setBounds (row1);
    r.removeFromTop (10);
    auto row2 = r.removeFromTop (34);
    scaleLabel.setBounds (row2.removeFromLeft (52));
    scaleBox.setBounds (row2);

    // bottom: three knobs
    auto knobs = getLocalBounds().reduced (20).removeFromBottom (150);
    const int w = knobs.getWidth() / 3;
    const std::pair<juce::Slider*, juce::Label*> cells[] = { { &retuneKnob, &retuneLabel },
                                                              { &amountKnob, &amountLabel },
                                                              { &refKnob,    &refLabel } };
    for (const auto& pr : cells)
    {
        auto cell = knobs.removeFromLeft (w);
        pr.second->setBounds (cell.removeFromTop (20));
        pr.first->setBounds (cell);
    }
}
