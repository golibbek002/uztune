#include "PluginProcessor.h"
#include "PluginEditor.h"

UzTuneProcessor::UzTuneProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "UZTUNE", createLayout())
{
    pKey    = apvts.getRawParameterValue ("key");
    pScale  = apvts.getRawParameterValue ("scale");
    pRetune = apvts.getRawParameterValue ("retune");
    pAmount = apvts.getRawParameterValue ("amount");
    pRef    = apvts.getRawParameterValue ("ref");
}

juce::AudioProcessorValueTreeState::ParameterLayout UzTuneProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    const StringArray keys { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    StringArray scales;
    for (int i = 0; i < uz::kNumScales; ++i)
        scales.add (uz::kScales[i].name);

    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "key", 1 },   "Key",   keys,   0));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "scale", 1 }, "Scale", scales, 1));

    p.push_back (std::make_unique<AudioParameterFloat> (
        ParameterID { "retune", 1 }, "Retune Speed",
        NormalisableRange<float> (0.0f, 400.0f, 0.1f, 0.4f), 30.0f,
        AudioParameterFloatAttributes().withLabel ("ms")));

    p.push_back (std::make_unique<AudioParameterFloat> (
        ParameterID { "amount", 1 }, "Amount",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
        AudioParameterFloatAttributes().withLabel ("%")));

    p.push_back (std::make_unique<AudioParameterFloat> (
        ParameterID { "ref", 1 }, "Reference A4",
        NormalisableRange<float> (415.0f, 466.0f, 0.1f), 440.0f,
        AudioParameterFloatAttributes().withLabel ("Hz")));

    return { p.begin(), p.end() };
}

void UzTuneProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate, juce::jlimit (1, 2, getTotalNumInputChannels()));
    setLatencySamples (engine.latencySamples()); // lets FL Studio compensate the delay
}

bool UzTuneProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in  = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    return in == out && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void UzTuneProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    for (int c = numIn; c < numOut; ++c)
        buffer.clear (c, 0, buffer.getNumSamples());

    uz::TuneParams p;
    p.key      = (int) pKey->load();
    p.scale    = (int) pScale->load();
    p.retuneMs = pRetune->load();
    p.amount   = pAmount->load() * 0.01f;
    p.refA     = pRef->load();
    engine.setParams (p);

    engine.process (buffer.getArrayOfWritePointers(), juce::jmin (numIn, 2), buffer.getNumSamples());
}

juce::AudioProcessorEditor* UzTuneProcessor::createEditor()
{
    return new UzTuneEditor (*this);
}

void UzTuneProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void UzTuneProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

// This creates new instances of the plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new UzTuneProcessor();
}
