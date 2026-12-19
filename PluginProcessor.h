#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "NoiseRemoverDSP.h"

class EliminadorRuidoProcessor : public juce::AudioProcessor
{
public:
    EliminadorRuidoProcessor();
    ~EliminadorRuidoProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Eliminador Ruido Pro"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    juce::AudioProcessorValueTreeState apvts;

    void triggerLearnNoise() { dsp.captureNoiseProfile(); }
    void triggerResetNoise() { dsp.clearNoiseProfile(); }
    float getReductionDb() const noexcept { return dsp.getReductionDb(); }
    bool hasNoiseProfile() const noexcept { return dsp.hasProfile(); }

private:
    NoiseRemoverDSP dsp;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EliminadorRuidoProcessor)
};
