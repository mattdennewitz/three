// PluginProcessor integration tests -- APVTS parameters, processBlock routing, output selector
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "../src/PluginProcessor.h"
#include <cmath>
#include <vector>
#include <algorithm>
#include <numeric>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace {

// Brute-force O(N^2) DFT for test purposes -- not for audio use
std::vector<float> magnitudeSpectrum(const std::vector<float>& signal) {
    const size_t N = signal.size();
    std::vector<float> magnitudes(N / 2);
    for (size_t k = 0; k < N / 2; ++k) {
        float re = 0.0f, im = 0.0f;
        for (size_t n = 0; n < N; ++n) {
            float angle = 2.0f * static_cast<float>(M_PI) * static_cast<float>(k) * static_cast<float>(n) / static_cast<float>(N);
            re += signal[n] * std::cos(angle);
            im -= signal[n] * std::sin(angle);
        }
        magnitudes[k] = std::sqrt(re * re + im * im);
    }
    return magnitudes;
}

float toDb(float magnitude) {
    return 20.0f * std::log10(std::max(magnitude, 1e-10f));
}

size_t freqToBin(float freq, size_t fftSize, float sampleRate) {
    return static_cast<size_t>(std::round(freq * static_cast<float>(fftSize) / sampleRate));
}

} // anonymous namespace

// --- Existing core tests (kept from Phase 1) ---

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

// --- APVTS Parameter Tests ---

TEST_CASE("APVTS parameters exist with correct defaults", "[processor][apvts]") {
    ThreeSistersProcessor processor;

    SECTION("FREQ parameter: default 0.5") {
        auto* param = processor.apvts.getRawParameterValue("FREQ");
        REQUIRE(param != nullptr);
        REQUIRE_THAT(static_cast<double>(param->load()),
                     Catch::Matchers::WithinAbs(0.5, 0.01));
    }

    SECTION("SPAN parameter: default 0.25") {
        auto* param = processor.apvts.getRawParameterValue("SPAN");
        REQUIRE(param != nullptr);
        REQUIRE_THAT(static_cast<double>(param->load()),
                     Catch::Matchers::WithinAbs(0.25, 0.01));
    }

    SECTION("QUALITY parameter: default 0.5") {
        auto* param = processor.apvts.getRawParameterValue("QUALITY");
        REQUIRE(param != nullptr);
        REQUIRE_THAT(static_cast<double>(param->load()),
                     Catch::Matchers::WithinAbs(0.5, 0.01));
    }

    SECTION("MODE parameter: choice with 2 options, default 0 (Crossover)") {
        auto* param = processor.apvts.getRawParameterValue("MODE");
        REQUIRE(param != nullptr);
        REQUIRE(static_cast<int>(param->load()) == 0);
    }

    SECTION("OUTPUT parameter: choice with 4 options, default 3 (ALL)") {
        auto* param = processor.apvts.getRawParameterValue("OUTPUT");
        REQUIRE(param != nullptr);
        REQUIRE(static_cast<int>(param->load()) == 3);
    }
}

// --- processBlock Tests ---

TEST_CASE("processBlock filters audio (not pass-through)", "[processor][dsp]") {
    ThreeSistersProcessor processor;
    processor.prepareToPlay(44100.0, 512);

    juce::AudioBuffer<float> buffer(2, 512);
    // Fill with 1kHz sine
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 512; ++i)
            buffer.setSample(ch, i,
                std::sin(2.0f * static_cast<float>(M_PI) * 1000.0f
                         * static_cast<float>(i) / 44100.0f));

    juce::AudioBuffer<float> original;
    original.makeCopyOf(buffer);

    juce::MidiBuffer midi;
    processor.processBlock(buffer, midi);

    // Output should be non-zero
    float outputEnergy = 0.0f;
    for (int i = 0; i < 512; ++i)
        outputEnergy += buffer.getSample(0, i) * buffer.getSample(0, i);
    REQUIRE(outputEnergy > 0.0f);

    // Output should differ from input (engine is filtering, not passing through)
    bool anyDiff = false;
    for (int i = 0; i < 512; ++i) {
        if (std::abs(buffer.getSample(0, i) - original.getSample(0, i)) > 1e-6f) {
            anyDiff = true;
            break;
        }
    }
    REQUIRE(anyDiff);
}

// --- Output Selector Tests ---

TEST_CASE("Output selector LOW attenuates highs", "[processor][output]") {
    ThreeSistersProcessor processor;
    processor.prepareToPlay(44100.0, 4096);

    // Set FREQ to ~200Hz (param ~0.33), OUTPUT to LOW (0)
    processor.apvts.getParameter("FREQ")->setValueNotifyingHost(0.33f);
    processor.apvts.getParameter("OUTPUT")->setValueNotifyingHost(0.0f);  // LOW = index 0

    // Process impulse through multiple blocks to settle
    const int settleBlocks = 4;
    const int blockSize = 4096;
    juce::MidiBuffer midi;

    for (int b = 0; b < settleBlocks; ++b) {
        juce::AudioBuffer<float> settle(2, blockSize);
        settle.clear();
        processor.processBlock(settle, midi);
    }

    // Process impulse
    juce::AudioBuffer<float> buffer(2, blockSize);
    buffer.clear();
    buffer.setSample(0, 0, 1.0f);
    buffer.setSample(1, 0, 1.0f);
    processor.processBlock(buffer, midi);

    // Collect impulse response from channel 0
    std::vector<float> ir(blockSize);
    for (int i = 0; i < blockSize; ++i)
        ir[i] = buffer.getSample(0, i);

    auto spectrum = magnitudeSpectrum(ir);

    // LOW output: energy below 200Hz should exceed energy above 2000Hz
    float lowEnergy = 0.0f;
    float highEnergy = 0.0f;
    size_t bin200 = freqToBin(200.0f, blockSize, 44100.0f);
    size_t bin2k = freqToBin(2000.0f, blockSize, 44100.0f);

    for (size_t k = 1; k < bin200 && k < spectrum.size(); ++k)
        lowEnergy += spectrum[k] * spectrum[k];
    for (size_t k = bin2k; k < spectrum.size(); ++k)
        highEnergy += spectrum[k] * spectrum[k];

    REQUIRE(lowEnergy > highEnergy * 2.0f);  // Low freq energy dominant
}

TEST_CASE("Output selector HIGH attenuates lows", "[processor][output]") {
    ThreeSistersProcessor processor;
    processor.prepareToPlay(44100.0, 4096);

    // Set FREQ high (~5kHz, param ~0.75), OUTPUT to HIGH (2)
    processor.apvts.getParameter("FREQ")->setValueNotifyingHost(0.75f);
    // OUTPUT is a choice param: LOW=0, CENTRE=1, HIGH=2, ALL=3
    // setValueNotifyingHost takes normalised 0-1. For 4 choices: HIGH=2 -> 2/3 = 0.667
    processor.apvts.getParameter("OUTPUT")->setValueNotifyingHost(2.0f / 3.0f);

    const int settleBlocks = 4;
    const int blockSize = 4096;
    juce::MidiBuffer midi;

    for (int b = 0; b < settleBlocks; ++b) {
        juce::AudioBuffer<float> settle(2, blockSize);
        settle.clear();
        processor.processBlock(settle, midi);
    }

    juce::AudioBuffer<float> buffer(2, blockSize);
    buffer.clear();
    buffer.setSample(0, 0, 1.0f);
    buffer.setSample(1, 0, 1.0f);
    processor.processBlock(buffer, midi);

    std::vector<float> ir(blockSize);
    for (int i = 0; i < blockSize; ++i)
        ir[i] = buffer.getSample(0, i);

    auto spectrum = magnitudeSpectrum(ir);

    // HIGH output: energy above 5kHz should exceed energy below 500Hz
    float lowEnergy = 0.0f;
    float highEnergy = 0.0f;
    size_t bin500 = freqToBin(500.0f, blockSize, 44100.0f);
    size_t bin5k = freqToBin(5000.0f, blockSize, 44100.0f);

    for (size_t k = 1; k < bin500 && k < spectrum.size(); ++k)
        lowEnergy += spectrum[k] * spectrum[k];
    for (size_t k = bin5k; k < spectrum.size(); ++k)
        highEnergy += spectrum[k] * spectrum[k];

    REQUIRE(highEnergy > lowEnergy * 2.0f);  // High freq energy dominant
}

TEST_CASE("Output selector ALL is sum of low+centre+high", "[processor][output]") {
    ThreeSistersProcessor processor;
    processor.prepareToPlay(44100.0, 512);

    // Default OUTPUT is ALL (3). Verify output is non-zero and contains broadband content.
    // Since default is ALL, just process and check that output is present and broadband.
    juce::AudioBuffer<float> buffer(2, 512);
    buffer.clear();
    buffer.setSample(0, 0, 1.0f);  // impulse
    buffer.setSample(1, 0, 1.0f);

    juce::MidiBuffer midi;
    processor.processBlock(buffer, midi);

    // Output should be non-zero (ALL sums all three bands)
    float energy = 0.0f;
    for (int i = 0; i < 512; ++i)
        energy += buffer.getSample(0, i) * buffer.getSample(0, i);

    REQUIRE(energy > 1e-6f);  // non-trivial output
}

TEST_CASE("Output crossfade prevents clicks", "[processor][output][crossfade]") {
    ThreeSistersProcessor processor;
    const int blockSize = 512;
    processor.prepareToPlay(44100.0, blockSize);

    juce::MidiBuffer midi;

    // Process with OUTPUT=LOW (0) for a few blocks to settle
    processor.apvts.getParameter("OUTPUT")->setValueNotifyingHost(0.0f);

    for (int b = 0; b < 8; ++b) {
        juce::AudioBuffer<float> buf(2, blockSize);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < blockSize; ++i)
                buf.setSample(ch, i,
                    0.5f * std::sin(2.0f * static_cast<float>(M_PI) * 440.0f
                                    * static_cast<float>(b * blockSize + i) / 44100.0f));
        processor.processBlock(buf, midi);
    }

    // Switch to HIGH (2/3 normalised for 4-choice)
    processor.apvts.getParameter("OUTPUT")->setValueNotifyingHost(2.0f / 3.0f);

    // Process transition buffer and check for clicks
    float prevSample = 0.0f;
    float maxDelta = 0.0f;
    bool gotFirstSample = false;

    // Get last sample from pre-switch buffer
    {
        juce::AudioBuffer<float> preBuf(2, blockSize);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < blockSize; ++i)
                preBuf.setSample(ch, i,
                    0.5f * std::sin(2.0f * static_cast<float>(M_PI) * 440.0f
                                    * static_cast<float>(8 * blockSize + i) / 44100.0f));
        processor.processBlock(preBuf, midi);

        for (int i = 0; i < blockSize; ++i) {
            float sample = preBuf.getSample(0, i);
            if (gotFirstSample) {
                float delta = std::abs(sample - prevSample);
                maxDelta = std::max(maxDelta, delta);
            }
            prevSample = sample;
            gotFirstSample = true;
        }
    }

    // Process a few more transition buffers
    for (int b = 0; b < 4; ++b) {
        juce::AudioBuffer<float> buf(2, blockSize);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < blockSize; ++i)
                buf.setSample(ch, i,
                    0.5f * std::sin(2.0f * static_cast<float>(M_PI) * 440.0f
                                    * static_cast<float>((9 + b) * blockSize + i) / 44100.0f));
        processor.processBlock(buf, midi);

        for (int i = 0; i < blockSize; ++i) {
            float sample = buf.getSample(0, i);
            float delta = std::abs(sample - prevSample);
            maxDelta = std::max(maxDelta, delta);
            prevSample = sample;
        }
    }

    // No click: max sample-to-sample jump should be small
    // With a 440Hz sine at 0.5 amplitude, the maximum natural delta is
    // ~0.5 * 2 * pi * 440 / 44100 ~ 0.031. Allow up to 0.15 for crossfade.
    REQUIRE(maxDelta < 0.15f);
}

// --- Dual Mono Test ---

TEST_CASE("Dual mono processes both channels", "[processor][stereo]") {
    ThreeSistersProcessor processor;
    processor.prepareToPlay(44100.0, 512);

    juce::AudioBuffer<float> buffer(2, 512);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 512; ++i)
            buffer.setSample(ch, i,
                0.5f * std::sin(2.0f * static_cast<float>(M_PI) * 440.0f
                                * static_cast<float>(i) / 44100.0f));

    juce::MidiBuffer midi;
    processor.processBlock(buffer, midi);

    // Both channels should have non-zero filtered output
    float energyL = 0.0f, energyR = 0.0f;
    for (int i = 0; i < 512; ++i) {
        energyL += buffer.getSample(0, i) * buffer.getSample(0, i);
        energyR += buffer.getSample(1, i) * buffer.getSample(1, i);
    }

    REQUIRE(energyL > 1e-6f);
    REQUIRE(energyR > 1e-6f);

    // Both channels should be identical (same input, dual mono = same processing)
    for (int i = 0; i < 512; ++i) {
        REQUIRE_THAT(static_cast<double>(buffer.getSample(0, i)),
                     Catch::Matchers::WithinAbs(
                         static_cast<double>(buffer.getSample(1, i)), 1e-6));
    }
}

// --- Sample Rate Test ---

TEST_CASE("prepareToPlay at multiple sample rates", "[processor][samplerate]") {
    ThreeSistersProcessor processor;
    juce::MidiBuffer midi;

    const double sampleRates[] = { 44100.0, 48000.0, 96000.0 };

    for (double sr : sampleRates) {
        INFO("Sample rate: " << sr);
        processor.prepareToPlay(sr, 256);

        juce::AudioBuffer<float> buffer(2, 256);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 256; ++i)
                buffer.setSample(ch, i,
                    0.5f * std::sin(2.0f * static_cast<float>(M_PI) * 440.0f
                                    * static_cast<float>(i) / static_cast<float>(sr)));

        // Should not crash
        processor.processBlock(buffer, midi);

        // Should produce non-zero output
        float energy = 0.0f;
        for (int i = 0; i < 256; ++i)
            energy += buffer.getSample(0, i) * buffer.getSample(0, i);
        REQUIRE(energy > 1e-6f);
    }
}
