#pragma once
#include "PluginProcessor.h"
#include "ui/ThreeSistersLookAndFeel.h"
#include "ui/FrequencyResponseDisplay.h"

class ThreeSistersEditor : public juce::AudioProcessorEditor,
                            public juce::AudioProcessorValueTreeState::Listener
{
public:
    explicit ThreeSistersEditor(ThreeSistersProcessor&);
    ~ThreeSistersEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    // APVTS listener for discrete parameter button sync
    void parameterChanged(const juce::String& parameterID, float newValue) override;

private:
    ThreeSistersProcessor& processorRef;

    ThreeSistersLookAndFeel lookAndFeel;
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

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ThreeSistersEditor)
};
