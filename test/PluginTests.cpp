#include <catch2/catch_test_macros.hpp>
#include "../src/PluginProcessor.h"

TEST_CASE("Processor instantiates", "[processor]") {
    ThreeSistersProcessor processor;
    REQUIRE(processor.getName() == "Three Sisters");
}

TEST_CASE("Processor defaults to stereo I/O", "[processor]") {
    ThreeSistersProcessor processor;
    REQUIRE(processor.getTotalNumInputChannels() == 2);
    REQUIRE(processor.getTotalNumOutputChannels() == 2);
}

TEST_CASE("Processor reports zero latency", "[processor]") {
    ThreeSistersProcessor processor;
    REQUIRE(processor.getLatencySamples() == 0);
}

TEST_CASE("Processor reports zero tail", "[processor]") {
    ThreeSistersProcessor processor;
    REQUIRE(processor.getTailLengthSeconds() == 0.0);
}

TEST_CASE("processBlock passes audio through unmodified", "[processor][dsp]") {
    ThreeSistersProcessor processor;
    processor.prepareToPlay(44100.0, 512);

    juce::AudioBuffer<float> buffer(2, 512);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 512; ++i)
            buffer.setSample(ch, i, static_cast<float>(i) / 512.0f);

    juce::AudioBuffer<float> expected;
    expected.makeCopyOf(buffer);

    juce::MidiBuffer midi;
    processor.processBlock(buffer, midi);

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 512; ++i)
            REQUIRE(buffer.getSample(ch, i) == expected.getSample(ch, i));
}

TEST_CASE("Bus layout support", "[processor]") {
    ThreeSistersProcessor processor;

    SECTION("accepts stereo in / stereo out") {
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add(juce::AudioChannelSet::stereo());
        layout.outputBuses.add(juce::AudioChannelSet::stereo());
        REQUIRE(processor.isBusesLayoutSupported(layout));
    }
    SECTION("rejects mono input") {
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add(juce::AudioChannelSet::mono());
        layout.outputBuses.add(juce::AudioChannelSet::stereo());
        REQUIRE_FALSE(processor.isBusesLayoutSupported(layout));
    }
    SECTION("rejects mono output") {
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add(juce::AudioChannelSet::stereo());
        layout.outputBuses.add(juce::AudioChannelSet::mono());
        REQUIRE_FALSE(processor.isBusesLayoutSupported(layout));
    }
}
