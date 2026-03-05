#include "PluginProcessor.h"
#include "PluginEditor.h"

ThreeSistersProcessor::ThreeSistersProcessor()
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createParameterLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout
ThreeSistersProcessor::createParameterLayout()
{
    // Stub: empty layout for RED phase (tests will fail on parameter lookups)
    return {};
}

ThreeSistersProcessor::~ThreeSistersProcessor() {}

const juce::String ThreeSistersProcessor::getName() const { return JucePlugin_Name; }
bool ThreeSistersProcessor::acceptsMidi() const { return false; }
bool ThreeSistersProcessor::producesMidi() const { return false; }
bool ThreeSistersProcessor::isMidiEffect() const { return false; }
double ThreeSistersProcessor::getTailLengthSeconds() const { return 0.0; }
int ThreeSistersProcessor::getNumPrograms() { return 1; }
int ThreeSistersProcessor::getCurrentProgram() { return 0; }
void ThreeSistersProcessor::setCurrentProgram(int) {}
const juce::String ThreeSistersProcessor::getProgramName(int) { return {}; }
void ThreeSistersProcessor::changeProgramName(int, const juce::String&) {}

void ThreeSistersProcessor::prepareToPlay(double, int)
{
    // Nothing to prepare for pass-through
}

void ThreeSistersProcessor::releaseResources() {}

bool ThreeSistersProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    if (layouts.getMainInputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    return true;
}

void ThreeSistersProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                          juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused(midiMessages);

    // Pass-through: JUCE provides input in the same buffer as output.
    // Clear any extra output channels.
    for (auto i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear(i, 0, buffer.getNumSamples());
}

bool ThreeSistersProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* ThreeSistersProcessor::createEditor()
{
    return new ThreeSistersEditor(*this);
}

void ThreeSistersProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    // No parameters to save in Phase 1
    juce::ignoreUnused(destData);
}

void ThreeSistersProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    // No parameters to restore in Phase 1
    juce::ignoreUnused(data, sizeInBytes);
}

// Plugin instantiation
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ThreeSistersProcessor();
}
