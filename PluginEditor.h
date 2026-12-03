#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include "PluginProcessor.h"

class UzTuneEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit UzTuneEditor (UzTuneProcessor&);
    ~UzTuneEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void setupKnob (juce::Slider&, juce::Label&, const juce::String& text, const juce::String& suffix);

    UzTuneProcessor& proc;

    juce::ComboBox keyBox, scaleBox;
    juce::Label    keyLabel, scaleLabel;
    juce::Slider   retuneKnob, amountKnob, refKnob;
    juce::Label    retuneLabel, amountLabel, refLabel;

    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<ComboAtt>  keyAtt, scaleAtt;
    std::unique_ptr<SliderAtt> retuneAtt, amountAtt, refAtt;

    float shownDetected = -1.0f, shownTarget = -1.0f;
    juce::Rectangle<int> tunerArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UzTuneEditor)
};
