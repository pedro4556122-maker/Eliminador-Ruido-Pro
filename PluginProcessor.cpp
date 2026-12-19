#include "PluginProcessor.h"
#include "PluginEditor.h"

EliminadorRuidoProcessor::EliminadorRuidoProcessor()
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMS", createParameterLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout EliminadorRuidoProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterFloat>("hpfFreq", "Corte Graves (Hz)", 30.0f, 220.0f, 85.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("reductionPct", "Limpieza Ruido (%)", 0.0f, 100.0f, 85.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("floorDb", "Piso Ruido (dB)", -90.0f, -24.0f, -68.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("smoothingPct", "Suavizado Espectral (%)", 0.0f, 100.0f, 55.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("protectPct", "Proteccion Voz (%)", 0.0f, 100.0f, 75.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("presenceDb", "Claridad Voz (dB)", -4.0f, 6.0f, 1.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("mixPct", "Mezcla (%)", 0.0f, 100.0f, 100.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("outGainDb", "Salida (dB)", -12.0f, 12.0f, 0.0f));

    return { params.begin(), params.end() };
}

void EliminadorRuidoProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    dsp.prepare(sampleRate, samplesPerBlock, getTotalNumOutputChannels());
}

void EliminadorRuidoProcessor::releaseResources() {}

bool EliminadorRuidoProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto mainOut = layouts.getMainOutputChannelSet();
    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == mainOut;
}

void EliminadorRuidoProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    dsp.process(
        buffer,
        apvts.getRawParameterValue("hpfFreq")->load(),
        apvts.getRawParameterValue("reductionPct")->load(),
        apvts.getRawParameterValue("floorDb")->load(),
        apvts.getRawParameterValue("smoothingPct")->load(),
        apvts.getRawParameterValue("protectPct")->load(),
        apvts.getRawParameterValue("presenceDb")->load(),
        apvts.getRawParameterValue("mixPct")->load(),
        apvts.getRawParameterValue("outGainDb")->load()
    );
}

void EliminadorRuidoProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void EliminadorRuidoProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState && xmlState->hasTagName(apvts.state.getType()))
        apvts.replaceState(juce::ValueTree::fromXml(*xmlState));
}

juce::AudioProcessorEditor* EliminadorRuidoProcessor::createEditor()
{
    return new EliminadorRuidoEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new EliminadorRuidoProcessor();
}
