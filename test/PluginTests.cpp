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

TEST_CASE("Processor reports zero latency when oversampling off", "[processor]") {
    ThreeSistersProcessor processor;
    processor.prepareToPlay(44100.0, 512);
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

TEST_CASE("Output selector CENTRE attenuates lows and highs", "[processor][output]") {
    ThreeSistersProcessor processor;
    processor.prepareToPlay(44100.0, 4096);

    // Set FREQ to ~632Hz (param 0.5), OUTPUT to CENTRE (1)
    processor.apvts.getParameter("FREQ")->setValueNotifyingHost(0.5f);
    processor.apvts.getParameter("OUTPUT")->setValueNotifyingHost(1.0f / 3.0f);

    const int blockSize = 4096;
    juce::MidiBuffer midi;

    for (int b = 0; b < 4; ++b) {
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

    // CENTRE (bandpass): mid-band energy should exceed both low and high bands
    float lowEnergy = 0.0f, midEnergy = 0.0f, highEnergy = 0.0f;
    size_t bin100 = freqToBin(100.0f, blockSize, 44100.0f);
    size_t bin300 = freqToBin(300.0f, blockSize, 44100.0f);
    size_t bin1500 = freqToBin(1500.0f, blockSize, 44100.0f);
    size_t bin4k = freqToBin(4000.0f, blockSize, 44100.0f);

    for (size_t k = 1; k < bin100 && k < spectrum.size(); ++k)
        lowEnergy += spectrum[k] * spectrum[k];
    for (size_t k = bin300; k < bin1500 && k < spectrum.size(); ++k)
        midEnergy += spectrum[k] * spectrum[k];
    for (size_t k = bin4k; k < spectrum.size(); ++k)
        highEnergy += spectrum[k] * spectrum[k];

    REQUIRE(midEnergy > lowEnergy * 2.0f);
    REQUIRE(midEnergy > highEnergy * 2.0f);
}

TEST_CASE("Output selector ALL produces broadband output", "[processor][output]") {
    ThreeSistersProcessor processor;
    processor.prepareToPlay(44100.0, 4096);

    // Default OUTPUT is ALL (3)
    const int blockSize = 4096;
    juce::MidiBuffer midi;

    for (int b = 0; b < 4; ++b) {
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

    // ALL mode should have energy in both low and high regions (broadband)
    float lowEnergy = 0.0f, highEnergy = 0.0f;
    size_t bin300 = freqToBin(300.0f, blockSize, 44100.0f);
    size_t bin3k = freqToBin(3000.0f, blockSize, 44100.0f);

    for (size_t k = 1; k < bin300 && k < spectrum.size(); ++k)
        lowEnergy += spectrum[k] * spectrum[k];
    for (size_t k = bin3k; k < spectrum.size(); ++k)
        highEnergy += spectrum[k] * spectrum[k];

    // Both low and high regions should have non-trivial energy
    REQUIRE(lowEnergy > 1e-6f);
    REQUIRE(highEnergy > 1e-6f);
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

// ============================================================================
// --- State Persistence Tests (INT-04) ---
// ============================================================================

TEST_CASE("getStateInformation produces data", "[state]") {
    ThreeSistersProcessor processor;
    juce::MemoryBlock destData;
    processor.getStateInformation(destData);
    REQUIRE(destData.getSize() > 0);
}

TEST_CASE("State round-trip preserves parameters", "[state]") {
    // Save state with non-default parameter values
    juce::MemoryBlock savedState;
    {
        ThreeSistersProcessor processor;
        processor.apvts.getParameter("FREQ")->setValueNotifyingHost(0.8f);
        processor.apvts.getParameter("SPAN")->setValueNotifyingHost(0.6f);
        processor.apvts.getParameter("QUALITY")->setValueNotifyingHost(0.9f);
        processor.apvts.getParameter("MODE")->setValueNotifyingHost(1.0f);      // Formant
        processor.apvts.getParameter("OUTPUT")->setValueNotifyingHost(1.0f / 3.0f);  // CENTRE

        processor.getStateInformation(savedState);
    }

    // Restore onto a fresh processor
    {
        ThreeSistersProcessor processor;
        processor.setStateInformation(savedState.getData(), static_cast<int>(savedState.getSize()));

        auto* freq = processor.apvts.getRawParameterValue("FREQ");
        auto* span = processor.apvts.getRawParameterValue("SPAN");
        auto* quality = processor.apvts.getRawParameterValue("QUALITY");
        auto* mode = processor.apvts.getRawParameterValue("MODE");
        auto* output = processor.apvts.getRawParameterValue("OUTPUT");

        REQUIRE_THAT(static_cast<double>(freq->load()),
                     Catch::Matchers::WithinAbs(0.8, 0.01));
        REQUIRE_THAT(static_cast<double>(span->load()),
                     Catch::Matchers::WithinAbs(0.6, 0.01));
        REQUIRE_THAT(static_cast<double>(quality->load()),
                     Catch::Matchers::WithinAbs(0.9, 0.01));
        REQUIRE(static_cast<int>(mode->load()) == 1);     // Formant
        REQUIRE(static_cast<int>(output->load()) == 1);    // CENTRE
    }
}

TEST_CASE("Saved state contains version", "[state]") {
    ThreeSistersProcessor processor;
    juce::MemoryBlock destData;
    processor.getStateInformation(destData);

    // Parse the binary back to XML
    std::unique_ptr<juce::XmlElement> xml(
        juce::AudioProcessor::getXmlFromBinary(destData.getData(),
                                                static_cast<int>(destData.getSize())));
    REQUIRE(xml != nullptr);
    REQUIRE(xml->hasAttribute("pluginVersion"));
    REQUIRE(xml->getIntAttribute("pluginVersion", 0) == 1);
}

TEST_CASE("setStateInformation handles corrupt data", "[state]") {
    ThreeSistersProcessor processor;
    processor.prepareToPlay(44100.0, 512);

    // Garbage bytes -- should not crash
    const char garbage[] = { 0x00, 0x01, static_cast<char>(0xFF),
                             static_cast<char>(0xFE), 0x42, 0x13, 0x37 };
    processor.setStateInformation(garbage, sizeof(garbage));

    // Params should remain at defaults
    REQUIRE_THAT(static_cast<double>(processor.apvts.getRawParameterValue("FREQ")->load()),
                 Catch::Matchers::WithinAbs(0.5, 0.01));
}

TEST_CASE("setStateInformation handles empty data", "[state]") {
    ThreeSistersProcessor processor;
    processor.prepareToPlay(44100.0, 512);

    // Zero-size data -- should not crash
    processor.setStateInformation(nullptr, 0);

    // Params should remain at defaults
    REQUIRE_THAT(static_cast<double>(processor.apvts.getRawParameterValue("FREQ")->load()),
                 Catch::Matchers::WithinAbs(0.5, 0.01));
}

TEST_CASE("Forward compatibility: unknown params ignored", "[state]") {
    // Save state from current processor
    juce::MemoryBlock savedState;
    {
        ThreeSistersProcessor processor;
        processor.apvts.getParameter("FREQ")->setValueNotifyingHost(0.7f);
        processor.getStateInformation(savedState);
    }

    // Parse XML, add an unknown attribute, re-serialize
    std::unique_ptr<juce::XmlElement> xml(
        juce::AudioProcessor::getXmlFromBinary(savedState.getData(),
                                                static_cast<int>(savedState.getSize())));
    REQUIRE(xml != nullptr);

    // Add a fake future parameter
    xml->setAttribute("FUTURE_PARAM_XYZ", 42.0);

    juce::MemoryBlock modifiedState;
    juce::AudioProcessor::copyXmlToBinary(*xml, modifiedState);

    // Restore onto fresh processor -- should not crash, known params correct
    ThreeSistersProcessor processor;
    processor.setStateInformation(modifiedState.getData(),
                                   static_cast<int>(modifiedState.getSize()));

    REQUIRE_THAT(static_cast<double>(processor.apvts.getRawParameterValue("FREQ")->load()),
                 Catch::Matchers::WithinAbs(0.7, 0.01));
}

TEST_CASE("Forward compatibility: missing params get defaults", "[state]") {
    // Create minimal valid XML with only FREQ set
    ThreeSistersProcessor tempProc;
    auto state = tempProc.apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    REQUIRE(xml != nullptr);

    // Set FREQ to a non-default value in the XML
    // APVTS stores params as child elements, find and modify FREQ
    tempProc.apvts.getParameter("FREQ")->setValueNotifyingHost(0.3f);
    auto modifiedState = tempProc.apvts.copyState();
    std::unique_ptr<juce::XmlElement> modXml(modifiedState.createXml());

    // Remove SPAN, QUALITY, MODE, OUTPUT children from the XML to simulate missing params
    // First, serialize just the state with modified FREQ
    juce::MemoryBlock stateData;
    modXml->setAttribute("pluginVersion", 1);

    // Remove all parameter sub-elements except FREQ to simulate a future version
    // that was saved without these params
    for (int i = modXml->getNumChildElements() - 1; i >= 0; --i) {
        auto* child = modXml->getChildElement(i);
        // APVTS stores params in PARAM child elements with id attribute
        if (child != nullptr) {
            juce::String paramId = child->getStringAttribute("id");
            if (paramId == "SPAN" || paramId == "QUALITY" || paramId == "MODE" || paramId == "OUTPUT") {
                modXml->removeChildElement(child, true);
            }
        }
    }

    juce::AudioProcessor::copyXmlToBinary(*modXml, stateData);

    // Restore onto fresh processor
    ThreeSistersProcessor processor;
    processor.setStateInformation(stateData.getData(),
                                   static_cast<int>(stateData.getSize()));

    // FREQ should be restored to the modified value
    REQUIRE_THAT(static_cast<double>(processor.apvts.getRawParameterValue("FREQ")->load()),
                 Catch::Matchers::WithinAbs(0.3, 0.05));

    // Other params should be at their defaults (APVTS fills missing with defaults)
    REQUIRE_THAT(static_cast<double>(processor.apvts.getRawParameterValue("SPAN")->load()),
                 Catch::Matchers::WithinAbs(0.25, 0.05));
    REQUIRE_THAT(static_cast<double>(processor.apvts.getRawParameterValue("QUALITY")->load()),
                 Catch::Matchers::WithinAbs(0.5, 0.05));
}

// ============================================================================
// --- Sample Rate Consistency Tests (DSP-15) ---
// ============================================================================

namespace {

// Helper: compute impulse response at a given sample rate through the processor
// Returns the impulse response as a vector of floats
// outputChoice: 0=LOW, 1=CENTRE, 2=HIGH, 3=ALL (default)
std::vector<float> getImpulseResponse(double sampleRate, int fftSize,
                                       float freqParam = 0.5f,
                                       float qualityParam = 0.5f,
                                       int outputChoice = 3) {
    ThreeSistersProcessor processor;
    processor.apvts.getParameter("FREQ")->setValueNotifyingHost(freqParam);
    processor.apvts.getParameter("QUALITY")->setValueNotifyingHost(qualityParam);
    // Set output: for 4-choice param, normalised = index / 3.0
    if (outputChoice != 3)
        processor.apvts.getParameter("OUTPUT")->setValueNotifyingHost(
            static_cast<float>(outputChoice) / 3.0f);
    // MODE defaults to Crossover (0)

    processor.prepareToPlay(sampleRate, fftSize);

    juce::MidiBuffer midi;

    // Settle: process several blocks of silence to let smoothers converge
    for (int b = 0; b < 8; ++b) {
        juce::AudioBuffer<float> settle(2, fftSize);
        settle.clear();
        processor.processBlock(settle, midi);
    }

    // Process impulse
    juce::AudioBuffer<float> buffer(2, fftSize);
    buffer.clear();
    buffer.setSample(0, 0, 1.0f);
    buffer.setSample(1, 0, 1.0f);
    processor.processBlock(buffer, midi);

    std::vector<float> ir(static_cast<size_t>(fftSize));
    for (int i = 0; i < fftSize; ++i)
        ir[static_cast<size_t>(i)] = buffer.getSample(0, i);

    return ir;
}

// Find peak frequency bin in a spectrum within a given frequency range
float findPeakFrequency(const std::vector<float>& spectrum, float sampleRate,
                         size_t fftSize, float minFreq, float maxFreq) {
    size_t minBin = std::max(size_t(1), freqToBin(minFreq, fftSize, sampleRate));
    size_t maxBin = std::min(spectrum.size() - 1, freqToBin(maxFreq, fftSize, sampleRate));

    size_t peakBin = minBin;
    float peakMag = 0.0f;
    for (size_t k = minBin; k <= maxBin; ++k) {
        if (spectrum[k] > peakMag) {
            peakMag = spectrum[k];
            peakBin = k;
        }
    }

    return static_cast<float>(peakBin) * sampleRate / static_cast<float>(fftSize);
}

} // anonymous namespace

TEST_CASE("Cutoff frequency consistent across sample rates", "[samplerate][dsp15]") {
    // FREQ=0.5 maps to ~632Hz (20 * 2^(0.5*9.96578))
    // Using CENTRE output (bandpass) for a clear spectral peak
    const float freqParam = 0.5f;
    const int fftSize = 8192;  // larger FFT for better freq resolution

    // Collect peak frequencies at each sample rate
    const double sampleRates[] = { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 };
    std::vector<float> peakFreqs;

    for (double sr : sampleRates) {
        INFO("Sample rate: " << sr);
        // outputChoice=1 = CENTRE (bandpass) for clear peak
        auto ir = getImpulseResponse(sr, fftSize, freqParam, 0.5f, 1);
        auto spectrum = magnitudeSpectrum(ir);

        // Find peak in the expected range (200Hz - 3000Hz for ~632Hz center)
        float peakHz = findPeakFrequency(spectrum, static_cast<float>(sr),
                                          static_cast<size_t>(fftSize), 200.0f, 3000.0f);
        INFO("Peak frequency: " << peakHz << " Hz");
        peakFreqs.push_back(peakHz);
    }

    // All peak frequencies should be within 5% of each other
    float refPeak = peakFreqs[0];
    for (size_t i = 1; i < peakFreqs.size(); ++i) {
        INFO("Comparing rate " << sampleRates[i] << " peak " << peakFreqs[i]
             << " to reference " << refPeak);
        float ratio = peakFreqs[i] / refPeak;
        REQUIRE(ratio > 0.95f);
        REQUIRE(ratio < 1.05f);
    }
}

TEST_CASE("Filter slope consistent at different sample rates", "[samplerate][dsp15]") {
    // Compare filter rolloff slope between 44100 and 96000
    // Using CENTRE output (bandpass) to measure rolloff clearly
    const float freqParam = 0.5f;  // ~632Hz center
    const int fftSize = 8192;

    // outputChoice=1 = CENTRE (bandpass)
    auto irLow = getImpulseResponse(44100.0, fftSize, freqParam, 0.5f, 1);
    auto irHigh = getImpulseResponse(96000.0, fftSize, freqParam, 0.5f, 1);

    auto specLow = magnitudeSpectrum(irLow);
    auto specHigh = magnitudeSpectrum(irHigh);

    // Expected center frequency: ~632Hz
    float centerHz = dsp::ThreeSistersEngine::paramToFreqHz(freqParam);
    float twiceCenter = centerHz * 2.0f;

    // Measure dB at center and at 2x center for each rate
    size_t binCenter44 = freqToBin(centerHz, static_cast<size_t>(fftSize), 44100.0f);
    size_t binTwice44 = freqToBin(twiceCenter, static_cast<size_t>(fftSize), 44100.0f);
    size_t binCenter96 = freqToBin(centerHz, static_cast<size_t>(fftSize), 96000.0f);
    size_t binTwice96 = freqToBin(twiceCenter, static_cast<size_t>(fftSize), 96000.0f);

    float dbCenter44 = toDb(specLow[std::min(binCenter44, specLow.size() - 1)]);
    float dbTwice44 = toDb(specLow[std::min(binTwice44, specLow.size() - 1)]);
    float dbCenter96 = toDb(specHigh[std::min(binCenter96, specHigh.size() - 1)]);
    float dbTwice96 = toDb(specHigh[std::min(binTwice96, specHigh.size() - 1)]);

    // Rolloff from center to 2x center
    float rolloff44 = dbCenter44 - dbTwice44;
    float rolloff96 = dbCenter96 - dbTwice96;

    INFO("44.1k rolloff at 2x center: " << rolloff44 << " dB");
    INFO("96k rolloff at 2x center: " << rolloff96 << " dB");

    // Both should show positive rolloff (center louder than 2x for bandpass)
    REQUIRE(rolloff44 > 0.0f);
    REQUIRE(rolloff96 > 0.0f);
    // and the rolloff should be within 3dB of each other (consistent slope)
    REQUIRE(std::abs(rolloff44 - rolloff96) < 3.0f);
}

// ============================================================================
// --- Additional Coverage Tests ---
// ============================================================================

TEST_CASE("setStateInformation rejects valid XML with wrong tag", "[state]") {
    ThreeSistersProcessor processor;
    processor.prepareToPlay(44100.0, 512);

    juce::XmlElement wrongTag("WRONG_TAG");
    wrongTag.setAttribute("FREQ", 0.9);
    juce::MemoryBlock block;
    juce::AudioProcessor::copyXmlToBinary(wrongTag, block);

    processor.setStateInformation(block.getData(), static_cast<int>(block.getSize()));

    // FREQ should remain at default
    REQUIRE_THAT(static_cast<double>(processor.apvts.getRawParameterValue("FREQ")->load()),
                 Catch::Matchers::WithinAbs(0.5, 0.01));
}

// ============================================================================
// --- Oversampling Tests (INT-05) ---
// ============================================================================

TEST_CASE("OVERSAMPLE parameter exists with default Off", "[processor][oversampling]") {
    ThreeSistersProcessor processor;
    auto* param = processor.apvts.getRawParameterValue("OVERSAMPLE");
    REQUIRE(param != nullptr);
    REQUIRE(static_cast<int>(param->load()) == 0);  // Off
}

TEST_CASE("Oversampling Off: cutoff frequency matches expected value", "[processor][oversampling][dsp]") {
    // FREQ=0.5, CENTRE output -- same test as existing sample rate consistency
    // This verifies that oversampling Off doesn't change behavior
    const int fftSize = 8192;

    // outputChoice=1 = CENTRE (bandpass) for clear peak
    auto ir = getImpulseResponse(44100.0, fftSize, 0.5f, 0.5f, 1);
    auto spectrum = magnitudeSpectrum(ir);

    float peakHz = findPeakFrequency(spectrum, 44100.0f,
                                      static_cast<size_t>(fftSize), 200.0f, 3000.0f);

    // Expected ~632Hz (20 * 2^(0.5*9.96578))
    REQUIRE(peakHz > 400.0f);
    REQUIRE(peakHz < 1000.0f);
}

TEST_CASE("Oversampling 2x: cutoff frequency matches expected value", "[processor][oversampling][dsp]") {
    const int fftSize = 8192;

    ThreeSistersProcessor processor;
    processor.apvts.getParameter("FREQ")->setValueNotifyingHost(0.5f);
    processor.apvts.getParameter("OUTPUT")->setValueNotifyingHost(1.0f / 3.0f);  // CENTRE
    // Set OVERSAMPLE to 2x (index 1). For 3 choices: normalised = 1/2 = 0.5
    processor.apvts.getParameter("OVERSAMPLE")->setValueNotifyingHost(0.5f);

    processor.prepareToPlay(44100.0, fftSize);

    juce::MidiBuffer midi;
    for (int b = 0; b < 8; ++b) {
        juce::AudioBuffer<float> settle(2, fftSize);
        settle.clear();
        processor.processBlock(settle, midi);
    }

    juce::AudioBuffer<float> buffer(2, fftSize);
    buffer.clear();
    buffer.setSample(0, 0, 1.0f);
    buffer.setSample(1, 0, 1.0f);
    processor.processBlock(buffer, midi);

    std::vector<float> ir(static_cast<size_t>(fftSize));
    for (int i = 0; i < fftSize; ++i)
        ir[static_cast<size_t>(i)] = buffer.getSample(0, i);

    auto spectrum = magnitudeSpectrum(ir);
    float peakHz = findPeakFrequency(spectrum, 44100.0f,
                                      static_cast<size_t>(fftSize), 200.0f, 3000.0f);

    // Should be ~632Hz (same as without oversampling -- engine at 2x rate, then downsampled)
    REQUIRE(peakHz > 400.0f);
    REQUIRE(peakHz < 1000.0f);
}

TEST_CASE("Oversampling 4x: cutoff frequency matches expected value", "[processor][oversampling][dsp]") {
    const int fftSize = 8192;

    ThreeSistersProcessor processor;
    processor.apvts.getParameter("FREQ")->setValueNotifyingHost(0.5f);
    processor.apvts.getParameter("OUTPUT")->setValueNotifyingHost(1.0f / 3.0f);  // CENTRE
    // Set OVERSAMPLE to 4x (index 2). For 3 choices: normalised = 2/2 = 1.0
    processor.apvts.getParameter("OVERSAMPLE")->setValueNotifyingHost(1.0f);

    processor.prepareToPlay(44100.0, fftSize);

    juce::MidiBuffer midi;
    for (int b = 0; b < 8; ++b) {
        juce::AudioBuffer<float> settle(2, fftSize);
        settle.clear();
        processor.processBlock(settle, midi);
    }

    juce::AudioBuffer<float> buffer(2, fftSize);
    buffer.clear();
    buffer.setSample(0, 0, 1.0f);
    buffer.setSample(1, 0, 1.0f);
    processor.processBlock(buffer, midi);

    std::vector<float> ir(static_cast<size_t>(fftSize));
    for (int i = 0; i < fftSize; ++i)
        ir[static_cast<size_t>(i)] = buffer.getSample(0, i);

    auto spectrum = magnitudeSpectrum(ir);
    float peakHz = findPeakFrequency(spectrum, 44100.0f,
                                      static_cast<size_t>(fftSize), 200.0f, 3000.0f);

    // Should be ~632Hz (same as without oversampling -- engine at 4x rate, then downsampled)
    REQUIRE(peakHz > 400.0f);
    REQUIRE(peakHz < 1000.0f);
}

TEST_CASE("Oversampling parameter round-trips through state", "[processor][oversampling][state]") {
    juce::MemoryBlock savedState;
    {
        ThreeSistersProcessor processor;
        // Set OVERSAMPLE to 4x (index 2)
        processor.apvts.getParameter("OVERSAMPLE")->setValueNotifyingHost(1.0f);
        processor.getStateInformation(savedState);
    }

    {
        ThreeSistersProcessor processor;
        // Default should be Off (0)
        REQUIRE(static_cast<int>(processor.apvts.getRawParameterValue("OVERSAMPLE")->load()) == 0);

        processor.setStateInformation(savedState.getData(), static_cast<int>(savedState.getSize()));

        // After restore, should be 4x (2)
        REQUIRE(static_cast<int>(processor.apvts.getRawParameterValue("OVERSAMPLE")->load()) == 2);
    }
}

TEST_CASE("Latency is non-zero when oversampling active", "[processor][oversampling]") {
    ThreeSistersProcessor processor;

    SECTION("2x oversampling reports latency") {
        processor.apvts.getParameter("OVERSAMPLE")->setValueNotifyingHost(0.5f);
        processor.prepareToPlay(44100.0, 512);
        REQUIRE(processor.getLatencySamples() > 0);
    }

    SECTION("4x oversampling reports latency") {
        processor.apvts.getParameter("OVERSAMPLE")->setValueNotifyingHost(1.0f);
        processor.prepareToPlay(44100.0, 512);
        REQUIRE(processor.getLatencySamples() > 0);
    }
}

TEST_CASE("Latency is zero when oversampling off", "[processor][oversampling]") {
    ThreeSistersProcessor processor;
    // Default OVERSAMPLE = Off (0)
    processor.prepareToPlay(44100.0, 512);
    REQUIRE(processor.getLatencySamples() == 0);
}

TEST_CASE("processBlock with oversampling active does not crash", "[processor][oversampling]") {
    ThreeSistersProcessor processor;

    SECTION("2x oversampling") {
        processor.apvts.getParameter("OVERSAMPLE")->setValueNotifyingHost(0.5f);
        processor.prepareToPlay(44100.0, 512);

        juce::AudioBuffer<float> buffer(2, 512);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 512; ++i)
                buffer.setSample(ch, i,
                    0.5f * std::sin(2.0f * static_cast<float>(M_PI) * 440.0f
                                    * static_cast<float>(i) / 44100.0f));

        juce::MidiBuffer midi;
        processor.processBlock(buffer, midi);

        // Should produce non-zero output
        float energy = 0.0f;
        for (int i = 0; i < 512; ++i)
            energy += buffer.getSample(0, i) * buffer.getSample(0, i);
        REQUIRE(energy > 1e-6f);
    }

    SECTION("4x oversampling") {
        processor.apvts.getParameter("OVERSAMPLE")->setValueNotifyingHost(1.0f);
        processor.prepareToPlay(44100.0, 512);

        juce::AudioBuffer<float> buffer(2, 512);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 512; ++i)
                buffer.setSample(ch, i,
                    0.5f * std::sin(2.0f * static_cast<float>(M_PI) * 440.0f
                                    * static_cast<float>(i) / 44100.0f));

        juce::MidiBuffer midi;
        processor.processBlock(buffer, midi);

        // Should produce non-zero output
        float energy = 0.0f;
        for (int i = 0; i < 512; ++i)
            energy += buffer.getSample(0, i) * buffer.getSample(0, i);
        REQUIRE(energy > 1e-6f);
    }
}

TEST_CASE("Restored state affects processBlock output", "[state][dsp]") {
    const int blockSize = 4096;
    juce::MidiBuffer midi;

    // Helper to get spectral peak from a processor
    auto getPeakFreq = [&](ThreeSistersProcessor& proc) {
        proc.prepareToPlay(44100.0, blockSize);

        for (int b = 0; b < 8; ++b) {
            juce::AudioBuffer<float> settle(2, blockSize);
            settle.clear();
            proc.processBlock(settle, midi);
        }

        juce::AudioBuffer<float> buf(2, blockSize);
        buf.clear();
        buf.setSample(0, 0, 1.0f);
        buf.setSample(1, 0, 1.0f);
        proc.processBlock(buf, midi);

        std::vector<float> ir(blockSize);
        for (int i = 0; i < blockSize; ++i)
            ir[i] = buf.getSample(0, i);

        auto spectrum = magnitudeSpectrum(ir);
        return findPeakFrequency(spectrum, 44100.0f,
                                  static_cast<size_t>(blockSize), 50.0f, 10000.0f);
    };

    // Save state with FREQ set high (~0.9) and OUTPUT=CENTRE
    juce::MemoryBlock savedState;
    {
        ThreeSistersProcessor proc;
        proc.apvts.getParameter("FREQ")->setValueNotifyingHost(0.9f);
        proc.apvts.getParameter("OUTPUT")->setValueNotifyingHost(1.0f / 3.0f);
        proc.getStateInformation(savedState);
    }

    // Restore onto fresh processor and verify DSP uses restored params
    ThreeSistersProcessor restored;
    restored.setStateInformation(savedState.getData(), static_cast<int>(savedState.getSize()));
    float restoredPeak = getPeakFreq(restored);

    // Default FREQ processor for comparison
    ThreeSistersProcessor defaultProc;
    defaultProc.apvts.getParameter("OUTPUT")->setValueNotifyingHost(1.0f / 3.0f);
    float defaultPeak = getPeakFreq(defaultProc);

    // Restored peak should be significantly higher than default (0.9 vs 0.5 FREQ)
    INFO("Restored peak: " << restoredPeak << " Hz, Default peak: " << defaultPeak << " Hz");
    REQUIRE(restoredPeak > defaultPeak * 1.5f);
}
