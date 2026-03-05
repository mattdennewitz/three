#pragma once
#include "PluginProcessor.h"
#include "ui/ThreeSistersLookAndFeel.h"
#include "ui/FrequencyResponseDisplay.h"

class ThreeSistersEditor : public juce::AudioProcessorEditor
{
public:
    explicit ThreeSistersEditor(ThreeSistersProcessor&);
    ~ThreeSistersEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    ThreeSistersProcessor& processorRef;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ThreeSistersEditor)
};
