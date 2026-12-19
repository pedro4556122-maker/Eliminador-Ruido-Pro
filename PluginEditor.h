#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include "PluginProcessor.h"

class EliminadorRuidoEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit EliminadorRuidoEditor(EliminadorRuidoProcessor&);
    ~EliminadorRuidoEditor() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    EliminadorRuidoProcessor& processor;

    struct KnobItem
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    std::array<KnobItem, 8> knobs;
    juce::TextButton learnButton { "Aprender Ruido" };
    juce::TextButton resetButton { "Limpiar Perfil" };

    float reductionDb = 0.0f;
    bool profileActive = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EliminadorRuidoEditor)
};
