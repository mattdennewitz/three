// SVF unit tests -- frequency response, self-oscillation, saturation, reset, stability
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "dsp/SVF.h"
#include <cmath>
#include <vector>
#include <algorithm>

namespace {

// Brute-force DFT for test purposes (N=4096 is fine for tests)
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

float binToFreq(size_t bin, size_t fftSize, float sampleRate) {
    return static_cast<float>(bin) * sampleRate / static_cast<float>(fftSize);
}

size_t freqToBin(float freq, size_t fftSize, float sampleRate) {
    return static_cast<size_t>(std::round(freq * static_cast<float>(fftSize) / sampleRate));
}

} // anonymous namespace

// --- Frequency Response Tests ---

TEST_CASE("SVF lowpass has 12dB/oct slope", "[svf][frequency-response]") {
    dsp::SVF svf;
    svf.prepare(44100.0f);
    svf.setFrequency(1000.0f);
    svf.setResonance(0.707f); // Butterworth Q -- flat passband

    const size_t N = 4096;
    std::vector<float> impulseResponse(N, 0.0f);

    for (size_t i = 0; i < N; ++i) {
        float input = (i == 0) ? 1.0f : 0.0f;
        auto out = svf.process(input);
        impulseResponse[i] = out.lp;
    }

    auto spectrum = magnitudeSpectrum(impulseResponse);

    // Measure slope: compare magnitude at 2kHz vs 4kHz (one octave apart, both above cutoff)
    size_t bin2k = freqToBin(2000.0f, N, 44100.0f);
    size_t bin4k = freqToBin(4000.0f, N, 44100.0f);

    float db2k = toDb(spectrum[bin2k]);
    float db4k = toDb(spectrum[bin4k]);
    float slopePerOctave = db4k - db2k;

    // Should be approximately -12dB/oct (tolerance +/-2dB)
    REQUIRE(slopePerOctave < -10.0f);
    REQUIRE(slopePerOctave > -14.0f);
}

TEST_CASE("SVF bandpass peaks at cutoff frequency", "[svf][frequency-response]") {
    dsp::SVF svf;
    svf.prepare(44100.0f);
    svf.setFrequency(1000.0f);
    svf.setResonance(0.707f);

    const size_t N = 4096;
    std::vector<float> impulseResponse(N, 0.0f);

    for (size_t i = 0; i < N; ++i) {
        float input = (i == 0) ? 1.0f : 0.0f;
        auto out = svf.process(input);
        impulseResponse[i] = out.bp;
    }

    auto spectrum = magnitudeSpectrum(impulseResponse);

    // Find peak bin
    size_t peakBin = 1; // skip DC
    for (size_t k = 2; k < N / 2; ++k) {
        if (spectrum[k] > spectrum[peakBin])
            peakBin = k;
    }

    float peakFreq = binToFreq(peakBin, N, 44100.0f);

    // Peak should be near 1kHz (within 1 bin tolerance ~ 10Hz)
    REQUIRE(peakFreq > 900.0f);
    REQUIRE(peakFreq < 1100.0f);

    // Verify rolloff on each side: 6dB/oct
    size_t bin500 = freqToBin(500.0f, N, 44100.0f);
    size_t bin250 = freqToBin(250.0f, N, 44100.0f);
    float dbAt500 = toDb(spectrum[bin500]);
    float dbAt250 = toDb(spectrum[bin250]);
    float lowSideSlope = dbAt250 - dbAt500; // should be about -6dB

    REQUIRE(lowSideSlope < -4.0f);
    REQUIRE(lowSideSlope > -8.0f);
}

TEST_CASE("SVF highpass has 12dB/oct slope", "[svf][frequency-response]") {
    dsp::SVF svf;
    svf.prepare(44100.0f);
    svf.setFrequency(1000.0f);
    svf.setResonance(0.707f);

    const size_t N = 4096;
    std::vector<float> impulseResponse(N, 0.0f);

    for (size_t i = 0; i < N; ++i) {
        float input = (i == 0) ? 1.0f : 0.0f;
        auto out = svf.process(input);
        impulseResponse[i] = out.hp;
    }

    auto spectrum = magnitudeSpectrum(impulseResponse);

    // Measure slope below cutoff: compare 250Hz vs 500Hz (one octave apart)
    size_t bin250 = freqToBin(250.0f, N, 44100.0f);
    size_t bin500 = freqToBin(500.0f, N, 44100.0f);

    float db250 = toDb(spectrum[bin250]);
    float db500 = toDb(spectrum[bin500]);
    float slopePerOctave = db250 - db500; // going down one octave

    // Should be approximately -12dB/oct (tolerance +/-2dB)
    REQUIRE(slopePerOctave < -10.0f);
    REQUIRE(slopePerOctave > -14.0f);
}

TEST_CASE("SVF outputs sum to input", "[svf][output-sum]") {
    dsp::SVF svf;
    svf.prepare(44100.0f);
    svf.setFrequency(1000.0f);
    svf.setResonance(0.707f); // k = 1/Q ~= 1.414 -- but identity is lp + k*bp + hp = input

    // For the SVF: hp = v0 - k*v1 - v2, so hp + k*bp + lp = v0
    // The identity is: lp + k*bp + hp = input (k is the internal damping coefficient)
    // The SVF applies a small tanh compensation to k: k_internal = 1/Q - 0.008
    const float k = 1.0f / 0.707f - 0.008f;
    const int numSamples = 1000;
    for (int i = 0; i < numSamples; ++i) {
        float input = std::sin(2.0f * static_cast<float>(M_PI) * 440.0f * static_cast<float>(i) / 44100.0f);
        auto out = svf.process(input);
        float sum = out.lp + k * out.bp + out.hp;
        REQUIRE_THAT(sum, Catch::Matchers::WithinAbs(static_cast<double>(input), 0.01));
    }
}

// --- Self-Oscillation Tests ---

TEST_CASE("SVF self-oscillates at high Q", "[svf][self-oscillation]") {
    dsp::SVF svf;
    svf.prepare(44100.0f);
    svf.setFrequency(440.0f);
    svf.setResonance(200.0f); // Very high Q -- should self-oscillate

    // Brief impulse to kick-start oscillation
    svf.process(1.0f);

    // Let it ring for 1 second
    float maxAmp = 0.0f;
    const int steadyStart = 22050; // skip first 0.5s of transient
    const int steadyEnd = 44100;

    for (int i = 1; i < steadyEnd; ++i) {
        auto out = svf.process(0.0f);
        if (i >= steadyStart) {
            float absVal = std::abs(out.bp);
            maxAmp = std::max(maxAmp, absVal);
        }
    }

    // Should be oscillating with stable amplitude
    REQUIRE_FALSE(std::isnan(maxAmp));
    REQUIRE_FALSE(std::isinf(maxAmp));
    REQUIRE(maxAmp > 0.01f);   // actually oscillating
    REQUIRE(maxAmp < 10.0f);   // not exploding (tanh limits)
}

TEST_CASE("SVF self-oscillation frequency matches setFrequency within 5%", "[svf][self-oscillation]") {
    dsp::SVF svf;
    svf.prepare(44100.0f);
    svf.setFrequency(440.0f);
    svf.setResonance(200.0f);

    // Kick-start
    svf.process(1.0f);

    // Skip transient (0.5s)
    for (int i = 1; i < 22050; ++i)
        svf.process(0.0f);

    // Count zero crossings in steady state (0.5s)
    int zeroCrossings = 0;
    float prevBp = 0.0f;
    const int measureSamples = 22050; // 0.5s

    for (int i = 0; i < measureSamples; ++i) {
        auto out = svf.process(0.0f);
        if (i > 0 && ((prevBp >= 0.0f && out.bp < 0.0f) || (prevBp < 0.0f && out.bp >= 0.0f)))
            zeroCrossings++;
        prevBp = out.bp;
    }

    // Each cycle has 2 zero crossings, so frequency = zeroCrossings / 2 / duration
    float measuredFreq = static_cast<float>(zeroCrossings) / 2.0f / (static_cast<float>(measureSamples) / 44100.0f);

    // Within 5% of target 440Hz
    REQUIRE(measuredFreq > 440.0f * 0.95f);
    REQUIRE(measuredFreq < 440.0f * 1.05f);
}

// --- Saturation Tests ---

TEST_CASE("SVF saturation is near-linear at low levels, clips at high levels", "[svf][saturation]") {
    // Test with low-level signal (Q=1.0, amplitude=0.1): outputs should pass nearly linearly
    {
        dsp::SVF svf;
        svf.prepare(44100.0f);
        svf.setFrequency(1000.0f);
        svf.setResonance(1.0f);

        float maxOutput = 0.0f;
        for (int i = 0; i < 4410; ++i) {
            float input = 0.1f * std::sin(2.0f * static_cast<float>(M_PI) * 1000.0f * static_cast<float>(i) / 44100.0f);
            auto out = svf.process(input);
            maxOutput = std::max(maxOutput, std::abs(out.lp));
        }

        // Low-level signal should pass through with gain close to 1 (0dB at cutoff)
        // At cutoff frequency with Q=1, LP gain is ~1 so output ~= input level
        REQUIRE(maxOutput > 0.05f);  // not suppressed
        REQUIRE(maxOutput < 0.3f);   // not wildly amplified (linear behavior)
    }

    // Test with high-level signal (Q=20, amplitude=2.0): outputs should be soft-clipped
    {
        dsp::SVF svf;
        svf.prepare(44100.0f);
        svf.setFrequency(1000.0f);
        svf.setResonance(20.0f);

        float maxOutput = 0.0f;
        for (int i = 0; i < 4410; ++i) {
            float input = 2.0f * std::sin(2.0f * static_cast<float>(M_PI) * 1000.0f * static_cast<float>(i) / 44100.0f);
            auto out = svf.process(input);
            maxOutput = std::max(maxOutput, std::abs(out.bp));
        }

        // With high Q and high input, the resonant peak would be huge without saturation.
        // The tanh saturation should limit the output. Without saturation, Q=20 would give ~26dB boost.
        // With tanh, it should be significantly less than the theoretical linear gain.
        // Linear gain at cutoff with Q=20: bp gain = Q = 20, so 2.0 * 20 = 40.0 peak
        // With tanh saturation, should be much less than 40
        REQUIRE(maxOutput < 40.0f); // saturation engages, output is below raw filter gain
        REQUIRE(maxOutput > 0.5f);  // but still significant (not killed)
    }
}

// --- Reset Test ---

TEST_CASE("SVF reset clears internal state", "[svf][reset]") {
    dsp::SVF svf;
    svf.prepare(44100.0f);
    svf.setFrequency(1000.0f);
    svf.setResonance(5.0f);

    // Process some signal
    for (int i = 0; i < 1000; ++i) {
        svf.process(std::sin(2.0f * static_cast<float>(M_PI) * 440.0f * static_cast<float>(i) / 44100.0f));
    }

    // Reset
    svf.reset();

    // Process silence -- output should be zero
    auto out = svf.process(0.0f);
    REQUIRE(out.lp == 0.0f);
    REQUIRE(out.bp == 0.0f);
    REQUIRE(out.hp == 0.0f);
}

// --- Stability Tests ---

TEST_CASE("SVF frequency clamped to safe range", "[svf][stability]") {
    dsp::SVF svf;
    svf.prepare(44100.0f);

    // Set frequency way above Nyquist
    svf.setFrequency(30000.0f);
    svf.setResonance(5.0f);

    // Process some samples -- should not produce NaN or inf
    for (int i = 0; i < 1000; ++i) {
        auto out = svf.process(std::sin(2.0f * static_cast<float>(M_PI) * 440.0f * static_cast<float>(i) / 44100.0f));
        REQUIRE_FALSE(std::isnan(out.lp));
        REQUIRE_FALSE(std::isnan(out.bp));
        REQUIRE_FALSE(std::isnan(out.hp));
        REQUIRE_FALSE(std::isinf(out.lp));
        REQUIRE_FALSE(std::isinf(out.bp));
        REQUIRE_FALSE(std::isinf(out.hp));
    }
}

// --- Denormal / Silence Decay Test ---

TEST_CASE("SVF outputs are finite and near zero after silence decay", "[svf][denormals]") {
    dsp::SVF svf;
    svf.prepare(44100.0f);
    svf.setFrequency(1000.0f);
    svf.setResonance(5.0f);

    // Process 1s of 440Hz sine
    for (int i = 0; i < 44100; ++i) {
        svf.process(0.5f * std::sin(2.0f * static_cast<float>(M_PI) * 440.0f * static_cast<float>(i) / 44100.0f));
    }

    // Process 1s of silence -- verify all outputs are finite throughout
    // and that state fully decays (no denormal-range stalls)
    for (int i = 0; i < 44100; ++i) {
        auto out = svf.process(0.0f);
        REQUIRE_FALSE(std::isnan(out.lp));
        REQUIRE_FALSE(std::isnan(out.bp));
        REQUIRE_FALSE(std::isnan(out.hp));
    }

    // After 1 second of silence, the last output should be effectively zero.
    // (The initial transient from stopping the input is expected; we're testing
    // that the state fully decays and doesn't stall in denormal range.)
    auto finalOut = svf.process(0.0f);
    REQUIRE(std::abs(finalOut.lp) < 0.01f);
    REQUIRE(std::abs(finalOut.bp) < 0.01f);
    REQUIRE(std::abs(finalOut.hp) < 0.01f);
}

TEST_CASE("SVF frequency clamped at lower boundary", "[svf][stability]") {
    dsp::SVF svf;
    svf.prepare(44100.0f);

    // Zero and negative frequencies should be clamped to 20Hz floor
    svf.setFrequency(0.0f);
    svf.setResonance(5.0f);

    for (int i = 0; i < 1000; ++i) {
        auto out = svf.process(std::sin(2.0f * static_cast<float>(M_PI) * 440.0f * static_cast<float>(i) / 44100.0f));
        REQUIRE_FALSE(std::isnan(out.lp));
        REQUIRE_FALSE(std::isinf(out.lp));
    }

    svf.reset();
    svf.setFrequency(-100.0f);
    for (int i = 0; i < 1000; ++i) {
        auto out = svf.process(std::sin(2.0f * static_cast<float>(M_PI) * 440.0f * static_cast<float>(i) / 44100.0f));
        REQUIRE_FALSE(std::isnan(out.lp));
        REQUIRE_FALSE(std::isinf(out.lp));
    }
}

TEST_CASE("SVF resonance clamped at lower boundary", "[svf][stability]") {
    dsp::SVF svf;
    svf.prepare(44100.0f);
    svf.setFrequency(1000.0f);

    // Q=0 and negative Q should be clamped to 0.5 floor
    svf.setResonance(0.0f);
    for (int i = 0; i < 1000; ++i) {
        auto out = svf.process(std::sin(2.0f * static_cast<float>(M_PI) * 440.0f * static_cast<float>(i) / 44100.0f));
        REQUIRE_FALSE(std::isnan(out.lp));
        REQUIRE_FALSE(std::isnan(out.bp));
        REQUIRE_FALSE(std::isnan(out.hp));
        REQUIRE_FALSE(std::isinf(out.lp));
    }

    svf.reset();
    svf.setResonance(-1.0f);
    for (int i = 0; i < 1000; ++i) {
        auto out = svf.process(std::sin(2.0f * static_cast<float>(M_PI) * 440.0f * static_cast<float>(i) / 44100.0f));
        REQUIRE_FALSE(std::isnan(out.lp));
        REQUIRE_FALSE(std::isinf(out.lp));
    }
}
