#include "PluginEditor.h"

ThreeSistersEditor::ThreeSistersEditor(ThreeSistersProcessor& p)
    : AudioProcessorEditor(&p), processorRef(p)
{
    setSize(400, 300);
}

ThreeSistersEditor::~ThreeSistersEditor() {}

void ThreeSistersEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colours::darkgrey);
    g.setColour(juce::Colours::white);
    g.setFont(juce::FontOptions(20.0f));
    g.drawFittedText("Three Sisters", getLocalBounds(), juce::Justification::centred, 1);
}

void ThreeSistersEditor::resized() {}
