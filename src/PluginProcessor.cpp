#include "PluginProcessor.h"
#include "PluginEditor.h"

ThreeSistersProcessor::ThreeSistersProcessor()
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createParameterLayout())
{
    freqParam    = apvts.getRawParameterValue("FREQ");
    spanParam    = apvts.getRawParameterValue("SPAN");
    qualityParam = apvts.getRawParameterValue("QUALITY");
    modeParam    = apvts.getRawParameterValue("MODE");
    outputParam  = apvts.getRawParameterValue("OUTPUT");
}

ThreeSistersProcessor::~ThreeSistersProcessor() {}

juce::AudioProcessorValueTreeState::ParameterLayout
ThreeSistersProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"FREQ", 1},
        "Frequency",
        juce::NormalisableRange<float>(0.0f, 1.0f),
        0.5f));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"SPAN", 1},
        "Span",
        juce::NormalisableRange<float>(0.0f, 1.0f),
        0.25f));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"QUALITY", 1},
        "Quality",
        juce::NormalisableRange<float>(0.0f, 1.0f),
        0.5f));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"MODE", 1},
        "Mode",
        juce::StringArray{"Crossover", "Formant"},
        0));  // default: Crossover

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"OUTPUT", 1},
        "Output",
        juce::StringArray{"LOW", "CENTRE", "HIGH", "ALL"},
        3));  // default: ALL

    return layout;
}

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

void ThreeSistersProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/)
{
    auto fs = static_cast<float>(sampleRate);

    for (auto& engine : engines) {
        engine.prepare(fs);
        engine.reset();
    }

    // Read current APVTS values and set on engines
    float freq    = freqParam->load();
    float span    = spanParam->load();
    float quality = qualityParam->load();
    float mode    = modeParam->load();

    for (auto& engine : engines) {
        engine.setFreq(freq);
        engine.setSpan(span);
        engine.setQuality(quality);
        engine.setMode(mode);
        engine.snapParameters();
    }

    // Prepare output gain smoothers (~5ms crossfade)
    for (int ch = 0; ch < 2; ++ch)
        for (int tap = 0; tap < 4; ++tap)
            outputGain[ch][tap].prepare(5.0f, fs);

    // Read current OUTPUT selection and set gain targets
    int currentOutput = static_cast<int>(outputParam->load());
    for (int ch = 0; ch < 2; ++ch) {
        for (int tap = 0; tap < 4; ++tap) {
            float target = 0.0f;
            if (currentOutput == 3) {
                // ALL: low + centre + high (taps 0,1,2 active; tap 3 = ALL not used directly)
                target = (tap < 3) ? 1.0f : 0.0f;
            } else {
                target = (tap == currentOutput) ? 1.0f : 0.0f;
            }
            outputGain[ch][tap].setTarget(target);
            outputGain[ch][tap].snapToTarget();
        }
    }
    previousOutput = currentOutput;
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

    const int numSamples = buffer.getNumSamples();
    const int numChannels = std::min(buffer.getNumChannels(), 2);

    // Read all parameters from APVTS (atomic loads -- realtime safe)
    float freq    = freqParam->load();
    float span    = spanParam->load();
    float quality = qualityParam->load();
    float mode    = modeParam->load();
    int   output  = static_cast<int>(outputParam->load());

    // Set engine targets (engine's internal smoothers handle interpolation)
    for (int ch = 0; ch < numChannels; ++ch) {
        engines[ch].setFreq(freq);
        engines[ch].setSpan(span);
        engines[ch].setQuality(quality);
        engines[ch].setMode(mode);
    }

    // Update output gain targets if output selection changed
    if (output != previousOutput) {
        for (int ch = 0; ch < numChannels; ++ch) {
            for (int tap = 0; tap < 4; ++tap) {
                float target = 0.0f;
                if (output == 3) {
                    // ALL: sum of low + centre + high
                    target = (tap < 3) ? 1.0f : 0.0f;
                } else {
                    target = (tap == output) ? 1.0f : 0.0f;
                }
                outputGain[ch][tap].setTarget(target);
            }
        }
        previousOutput = output;
    }

    // Per-channel, per-sample processing
    for (int ch = 0; ch < numChannels; ++ch) {
        auto* channelData = buffer.getWritePointer(ch);

        for (int i = 0; i < numSamples; ++i) {
            float input = channelData[i];

            // Process through engine
            dsp::EngineOutput engineOut = engines[ch].process(input);

            // 4-tap weighted output: gains[0]*low + gains[1]*centre + gains[2]*high + gains[3]*all
            // Note: tap 3 (ALL) is engine.all = low+centre+high, but we implement ALL
            // as gains[0..2] = 1.0 so the sum is computed as individual taps.
            // Tap 3 gain is always 0 -- ALL mode sets taps 0,1,2 to 1.0 instead.
            float out = outputGain[ch][0].next() * engineOut.low
                      + outputGain[ch][1].next() * engineOut.centre
                      + outputGain[ch][2].next() * engineOut.high;

            channelData[i] = out;
        }
    }

    // Clear any extra output channels
    for (auto i = numChannels; i < getTotalNumOutputChannels(); ++i)
        buffer.clear(i, 0, numSamples);
}

bool ThreeSistersProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* ThreeSistersProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor(*this);
}

void ThreeSistersProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    xml->setAttribute("pluginVersion", 1);
    copyXmlToBinary(*xml, destData);
}

void ThreeSistersProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml == nullptr)
        return;
    if (!xml->hasTagName(apvts.state.getType()))
        return;

    // Read version for future migration logic
    // int version = xml->getIntAttribute("pluginVersion", 1);

    apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

// Plugin instantiation
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ThreeSistersProcessor();
}
