#include "PluginEditor.h"

EliminadorRuidoEditor::EliminadorRuidoEditor(EliminadorRuidoProcessor& p)
    : AudioProcessorEditor(&p), processor(p)
{
    struct ParamMeta { const char* id; const char* title; };
    const std::array<ParamMeta, 8> meta {{
        { "hpfFreq",      "Corte Graves" },
        { "reductionPct", "Limpieza Ruido" },
        { "floorDb",      "Piso Ruido" },
        { "smoothingPct", "Suavizado" },
        { "protectPct",   "Proteccion Voz" },
        { "presenceDb",   "Claridad Voz" },
        { "mixPct",       "Mezcla" },
        { "outGainDb",    "Salida" }
    }};

    for (size_t i = 0; i < knobs.size(); ++i)
    {
        auto& item = knobs[i];
        item.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        item.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 72, 18);
        item.slider.setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(0xff22c55e));
        item.slider.setColour(juce::Slider::thumbColourId, juce::Colour(0xfff8fafc));
        addAndMakeVisible(item.slider);

        item.label.setText(meta[i].title, juce::dontSendNotification);
        item.label.setJustificationType(juce::Justification::centred);
        item.label.setColour(juce::Label::textColourId, juce::Colour(0xffe2e8f0));
        addAndMakeVisible(item.label);

        item.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            processor.apvts, meta[i].id, item.slider);
    }

    learnButton.onClick = [this]() { processor.triggerLearnNoise(); };
    resetButton.onClick = [this]() { processor.triggerResetNoise(); };
    addAndMakeVisible(learnButton);
    addAndMakeVisible(resetButton);

    setSize(720, 410);
    startTimerHz(24);
}

void EliminadorRuidoEditor::timerCallback()
{
    reductionDb = processor.getReductionDb();
    profileActive = processor.hasNoiseProfile();
    repaint();
}

void EliminadorRuidoEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff0b1120));

    g.setColour(juce::Colour(0xff1e293b));
    g.fillRoundedRectangle(16.0f, 12.0f, static_cast<float>(getWidth() - 32), 50.0f, 8.0f);

    g.setColour(juce::Colours::white);
    g.setFont(juce::FontOptions(19.0f, juce::Font::bold));
    g.drawText("ELIMINADOR RUIDO PRO  |  Sustracción Espectral Quirúrgica", 28, 18, 480, 38, juce::Justification::centredLeft);

    g.setFont(juce::FontOptions(12.5f));
    g.setColour(profileActive ? juce::Colour(0xff4ade80) : juce::Colour(0xfffbbf24));
    g.drawText(profileActive ? "Perfil activo" : "Modo auto", getWidth() - 230, 14, 200, 20, juce::Justification::centredRight);

    g.setColour(juce::Colour(0xffcbd5e1));
    g.drawText("Reduccion: " + juce::String(reductionDb, 1) + " dB", getWidth() - 230, 34, 200, 20, juce::Justification::centredRight);
}

void EliminadorRuidoEditor::resized()
{
    const int cols = 4;
    const int rows = 2;
    const int marginX = 20;
    const int startY = 78;
    const int bottomBarH = 44;
    const int cellW = (getWidth() - marginX * 2) / cols;
    const int cellH = (getHeight() - startY - bottomBarH - 22) / rows;

    for (int i = 0; i < static_cast<int>(knobs.size()); ++i)
    {
        const int r = i / cols;
        const int c = i % cols;
        const int x = marginX + c * cellW;
        const int y = startY + r * cellH;

        knobs[i].label.setBounds(x, y, cellW, 20);
        knobs[i].slider.setBounds(x + 8, y + 22, cellW - 16, cellH - 28);
    }

    const int btnY = getHeight() - bottomBarH - 10;
    learnButton.setBounds(20, btnY, 160, 34);
    resetButton.setBounds(192, btnY, 150, 34);
}
