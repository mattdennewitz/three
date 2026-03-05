#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/ThreeSistersEngine.h"
#include "dsp/ParameterSmoother.h"
#include <array>

class ThreeSistersProcessor : public juce::AudioProcessor
{
public:
    ThreeSistersProcessor();
    ~ThreeSistersProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // Dual mono engine instances (one per channel)
    dsp::ThreeSistersEngine engines[2];

    // Cached atomic parameter pointers from APVTS
    std::atomic<float>* freqParam = nullptr;
    std::atomic<float>* spanParam = nullptr;
    std::atomic<float>* qualityParam = nullptr;
    std::atomic<float>* modeParam = nullptr;
    std::atomic<float>* outputParam = nullptr;
    std::atomic<float>* oversampleParam = nullptr;

    // Oversampling: pre-allocated instances for off(1x)/2x/4x
    std::array<juce::dsp::Oversampling<float>, 3> oversamplers;
    int currentOversamplingIndex = 0;

    // Per-channel output gain smoothers for the three band taps (LOW, CENTRE, HIGH)
    dsp::ParameterSmoother outputGain[2][3];

    // Previous output selection for change detection (audio thread only)
    int previousOutput = 3;  // default ALL

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ThreeSistersProcessor)
};
