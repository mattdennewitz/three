#include "PluginProcessor.h"
#include "PluginEditor.h"

ThreeSistersProcessor::ThreeSistersProcessor()
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createParameterLayout()),
      oversamplers {{
          { 2, 0, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false },
          { 2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false },
          { 2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false }
      }}
{
    freqParam      = apvts.getRawParameterValue("FREQ");
    spanParam      = apvts.getRawParameterValue("SPAN");
    qualityParam   = apvts.getRawParameterValue("QUALITY");
    modeParam      = apvts.getRawParameterValue("MODE");
    outputParam    = apvts.getRawParameterValue("OUTPUT");
    oversampleParam = apvts.getRawParameterValue("OVERSAMPLE");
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

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"OVERSAMPLE", 1},
        "Oversampling",
        juce::StringArray{"Off", "2x", "4x"},
        0));  // default: Off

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

void ThreeSistersProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    // Read current oversampling selection
    currentOversamplingIndex = static_cast<int>(oversampleParam->load());

    // Initialize all oversamplers (pre-allocate buffers)
    for (auto& os : oversamplers)
        os.initProcessing(static_cast<size_t>(samplesPerBlock));

    // Compute effective sample rate: 1x, 2x, or 4x
    int factor = 1 << currentOversamplingIndex;  // 1, 2, or 4
    float effectiveRate = static_cast<float>(sampleRate) * static_cast<float>(factor);

    for (auto& engine : engines) {
        engine.prepare(effectiveRate);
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

    // Prepare output gain smoothers (~5ms crossfade) at base sample rate
    auto fs = static_cast<float>(sampleRate);
    for (int ch = 0; ch < 2; ++ch)
        for (int tap = 0; tap < 3; ++tap)
            outputGain[ch][tap].prepare(5.0f, fs);

    // Read current OUTPUT selection and set gain targets
    int currentOutput = static_cast<int>(outputParam->load());
    for (int ch = 0; ch < 2; ++ch) {
        for (int tap = 0; tap < 3; ++tap) {
            // ALL (3): all three taps active; otherwise only the selected tap
            float target = (currentOutput == 3 || tap == currentOutput) ? 1.0f : 0.0f;
            outputGain[ch][tap].setTarget(target);
            outputGain[ch][tap].snapToTarget();
        }
    }
    previousOutput = currentOutput;

    // Report oversampling latency to host
    setLatencySamples(static_cast<int>(
        std::round(oversamplers[static_cast<size_t>(currentOversamplingIndex)].getLatencyInSamples())));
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
    if (numSamples == 0)
        return;

    const int numChannels = std::min(buffer.getNumChannels(), 2);

    // Check if oversampling changed
    int osIndex = static_cast<int>(oversampleParam->load());
    if (osIndex != currentOversamplingIndex) {
        currentOversamplingIndex = osIndex;
        prepareToPlay(getSampleRate(), getBlockSize());
        return;  // Skip this buffer during reconfiguration
    }

    // Read parameters via cached atomic pointers (lock-free, realtime safe)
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
            for (int tap = 0; tap < 3; ++tap) {
                float target = (output == 3 || tap == output) ? 1.0f : 0.0f;
                outputGain[ch][tap].setTarget(target);
            }
        }
        previousOutput = output;
    }

    if (currentOversamplingIndex == 0) {
        // No oversampling -- per-channel, per-sample processing (existing path)
        for (int ch = 0; ch < numChannels; ++ch) {
            auto* channelData = buffer.getWritePointer(ch);

            for (int i = 0; i < numSamples; ++i) {
                float input = channelData[i];

                dsp::EngineOutput engineOut = engines[ch].process(input);

                float out = outputGain[ch][0].next() * engineOut.low
                          + outputGain[ch][1].next() * engineOut.centre
                          + outputGain[ch][2].next() * engineOut.high;

                channelData[i] = out;
            }
        }
    } else {
        // Oversampling path
        juce::dsp::AudioBlock<float> block(buffer);
        auto osBlock = oversamplers[static_cast<size_t>(currentOversamplingIndex)]
                           .processSamplesUp(block);

        const int osNumSamples = static_cast<int>(osBlock.getNumSamples());
        for (int ch = 0; ch < numChannels; ++ch) {
            auto* channelData = osBlock.getChannelPointer(static_cast<size_t>(ch));

            for (int i = 0; i < osNumSamples; ++i) {
                dsp::EngineOutput engineOut = engines[ch].process(channelData[i]);

                channelData[i] = outputGain[ch][0].next() * engineOut.low
                               + outputGain[ch][1].next() * engineOut.centre
                               + outputGain[ch][2].next() * engineOut.high;
            }
        }

        oversamplers[static_cast<size_t>(currentOversamplingIndex)]
            .processSamplesDown(block);
    }

    // Clear any extra output channels
    for (auto i = numChannels; i < getTotalNumOutputChannels(); ++i)
        buffer.clear(i, 0, numSamples);
}

bool ThreeSistersProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* ThreeSistersProcessor::createEditor()
{
    return new ThreeSistersEditor(*this);
}

void ThreeSistersProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    if (xml == nullptr)
    {
        jassertfalse;
        return;
    }
    xml->setAttribute("pluginVersion", 1);
    copyXmlToBinary(*xml, destData);
}

void ThreeSistersProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
        return;

    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml == nullptr)
    {
        DBG("Three Sisters: setStateInformation failed -- could not parse XML from "
            + juce::String(sizeInBytes) + " bytes");
        jassertfalse;
        return;
    }
    if (!xml->hasTagName(apvts.state.getType()))
    {
        DBG("Three Sisters: setStateInformation failed -- expected tag '"
            + apvts.state.getType().toString() + "' but got '" + xml->getTagName() + "'");
        jassertfalse;
        return;
    }

    // Version stored in XML for future migration (see getStateInformation)
    int version = xml->getIntAttribute("pluginVersion", 1);
    jassert(version >= 1);
    juce::ignoreUnused(version);

    auto newState = juce::ValueTree::fromXml(*xml);
    if (!newState.isValid())
    {
        DBG("Three Sisters: setStateInformation failed -- XML did not produce a valid ValueTree");
        jassertfalse;
        return;
    }
    apvts.replaceState(newState);
}

// Plugin instantiation
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ThreeSistersProcessor();
}
