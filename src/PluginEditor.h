#pragma once
#include "PluginProcessor.h"
#include "ui/Number3LookAndFeel.h"
#include "ui/FrequencyResponseDisplay.h"

class Number3Editor : public juce::AudioProcessorEditor,
                            public juce::AudioProcessorValueTreeState::Listener
{
public:
    explicit Number3Editor(Number3Processor&);
    ~Number3Editor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    // APVTS listener for discrete parameter button sync
    void parameterChanged(const juce::String& parameterID, float newValue) override;

private:
    Number3Processor& processorRef;

    Number3LookAndFeel lookAndFeel;
    FrequencyResponseDisplay frequencyResponse;

    // Knobs
    juce::Slider freqSlider, spanSlider, qualitySlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> freqAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> spanAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> qualityAttachment;

    // Labels
    juce::Label freqLabel, spanLabel, qualityLabel;

    // Mode buttons
    juce::TextButton modeButtons[2];

    // Output buttons
    juce::TextButton outputButtons[4];

    // Oversample buttons
    juce::TextButton oversampleButtons[3];

    // Helper to set button toggle states from APVTS value
    void updateButtonStates();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Number3Editor)
};
