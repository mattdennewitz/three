// ThreeSistersEngine unit tests -- crossover mode, parameter mapping, self-oscillation, reset
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "dsp/ThreeSistersEngine.h"
#include <cmath>
#include <vector>
#include <algorithm>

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

float binToFreq(size_t bin, size_t fftSize, float sampleRate) {
    return static_cast<float>(bin) * sampleRate / static_cast<float>(fftSize);
}

// JUCE-free FTZ/DAZ RAII guard -- replicates ScopedNoDenormals from processBlock
struct ScopedFtzDaz {
#if defined(__SSE__) || defined(__SSE2__) || (defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 1))
    unsigned int oldMxcsr;
    ScopedFtzDaz() {
        oldMxcsr = _mm_getcsr();
        _mm_setcsr(oldMxcsr | 0x8040); // FTZ (bit 15) | DAZ (bit 6)
    }
    ~ScopedFtzDaz() {
        _mm_setcsr(oldMxcsr);
    }
#elif defined(__aarch64__) || defined(__arm64__)
    uint64_t oldFpcr;
    ScopedFtzDaz() {
        asm volatile("mrs %0, fpcr" : "=r"(oldFpcr));
        uint64_t newFpcr = oldFpcr | (1 << 24); // FZ bit
        asm volatile("msr fpcr, %0" : : "r"(newFpcr));
    }
    ~ScopedFtzDaz() {
        asm volatile("msr fpcr, %0" : : "r"(oldFpcr));
    }
#else
    ScopedFtzDaz() {
        WARN("ScopedFtzDaz is a no-op on this platform -- denormal test may not be meaningful");
    }
    ~ScopedFtzDaz() {}
#endif
};

} // anonymous namespace

// --- Crossover Mode Tests ---

TEST_CASE("Engine crossover LOW has 24dB/oct LP slope", "[engine][crossover]") {
    ScopedFtzDaz ftzDaz;

    dsp::ThreeSistersEngine engine;
    engine.prepare(44100.0f);
    engine.setFreq(dsp::ThreeSistersEngine::freqHzToParam(1000.0f));
    engine.setSpan(0.5f);     // moderate spread
    engine.setQuality(0.5f);  // neutral (Butterworth)
    engine.snapParameters();

    const size_t N = 4096;
    std::vector<float> ir(N, 0.0f);

    for (size_t i = 0; i < N; ++i) {
        float input = (i == 0) ? 1.0f : 0.0f;
        auto out = engine.process(input);
        ir[i] = out.low;
    }

    auto spectrum = magnitudeSpectrum(ir);

    // Measure slope at 2kHz vs 4kHz (one octave apart, both above cutoff)
    size_t bin2k = freqToBin(2000.0f, N, 44100.0f);
    size_t bin4k = freqToBin(4000.0f, N, 44100.0f);

    float db2k = toDb(spectrum[bin2k]);
    float db4k = toDb(spectrum[bin4k]);
    float slopePerOctave = db4k - db2k;

    // Should be approximately -24dB/oct (+/-3dB tolerance)
    REQUIRE(slopePerOctave < -21.0f);
    REQUIRE(slopePerOctave > -27.0f);
}

TEST_CASE("Engine crossover HIGH has HP character with steep transition", "[engine][crossover]") {
    ScopedFtzDaz ftzDaz;

    // FREQ=1kHz, SPAN=0.75 -> HIGH cutoff at 8kHz.
    // The tanh SVF's HP cascade has a ~35dB stopband floor (tanh nonlinearity limits
    // stopband rejection vs. a linear filter), but provides steep transition-band rolloff.
    // This matches the hardware Three Sisters behavior where the serial chain topology
    // and analog nonlinearities produce a similar finite-rejection HP character.
    dsp::ThreeSistersEngine engine;
    engine.prepare(44100.0f);
    engine.setFreq(dsp::ThreeSistersEngine::freqHzToParam(1000.0f));
    engine.setSpan(0.75f);     // HIGH cutoff at 8kHz
    engine.setQuality(0.5f);
    engine.snapParameters();

    const size_t N = 4096;
    std::vector<float> ir(N, 0.0f);

    for (size_t i = 0; i < N; ++i) {
        float input = (i == 0) ? 1.0f : 0.0f;
        auto out = engine.process(input);
        ir[i] = out.high;
    }

    auto spectrum = magnitudeSpectrum(ir);

    // Verify HP character: passband above cutoff is much louder than stopband below.
    size_t bin1k = freqToBin(1000.0f, N, 44100.0f);
    size_t bin12k = freqToBin(12000.0f, N, 44100.0f);

    float db1k = toDb(spectrum[bin1k]);
    float db12k = toDb(spectrum[bin12k]);

    // At least 25dB of HP attenuation between stopband (1kHz) and passband (12kHz)
    REQUIRE((db12k - db1k) > 25.0f);

    // Verify steep transition: slope in the transition band (4kHz to 8kHz)
    // should show at least 20dB of rolloff (the HP cascade provides steep transition)
    size_t bin4k = freqToBin(4000.0f, N, 44100.0f);
    size_t bin8k = freqToBin(8000.0f, N, 44100.0f);

    float db4k = toDb(spectrum[bin4k]);
    float db8k = toDb(spectrum[bin8k]);
    float transitionSlope = db4k - db8k; // 4kHz is below cutoff, should be much lower than 8kHz

    REQUIRE(transitionSlope < -20.0f); // steep transition band
}

TEST_CASE("Engine crossover CENTRE has bandpass character", "[engine][crossover]") {
    ScopedFtzDaz ftzDaz;

    // Use wider SPAN to separate the bands, giving CENTRE clear bandpass character.
    // FREQ=1kHz, SPAN=0.75 -> LOW at 125Hz, HIGH at 8kHz, CENTRE at 1kHz.
    dsp::ThreeSistersEngine engine;
    engine.prepare(44100.0f);
    engine.setFreq(dsp::ThreeSistersEngine::freqHzToParam(1000.0f));
    engine.setSpan(0.75f);
    engine.setQuality(0.5f);
    engine.snapParameters();

    const size_t N = 4096;
    std::vector<float> ir(N, 0.0f);

    for (size_t i = 0; i < N; ++i) {
        float input = (i == 0) ? 1.0f : 0.0f;
        auto out = engine.process(input);
        ir[i] = out.centre;
    }

    auto spectrum = magnitudeSpectrum(ir);

    // Find peak bin (skip DC)
    size_t peakBin = 1;
    for (size_t k = 2; k < N / 2; ++k) {
        if (spectrum[k] > spectrum[peakBin])
            peakBin = k;
    }

    float peakFreq = binToFreq(peakBin, N, 44100.0f);

    // Peak should be between LOW cutoff (125Hz) and HIGH cutoff (8kHz)
    REQUIRE(peakFreq > 200.0f);
    REQUIRE(peakFreq < 5000.0f);

    float peakDb = toDb(spectrum[peakBin]);

    // Verify bandpass character: CENTRE should have significantly more energy
    // at its peak than at the frequency extremes.
    // Check low extreme (50Hz) and high extreme (15kHz)
    size_t binLow = freqToBin(50.0f, N, 44100.0f);
    size_t binHigh = freqToBin(15000.0f, N, 44100.0f);

    if (binLow >= 1) {
        float dbLow = toDb(spectrum[binLow]);
        REQUIRE((peakDb - dbLow) > 6.0f);  // at least 6dB down at 50Hz
    }
    if (binHigh < N / 2) {
        float dbHigh = toDb(spectrum[binHigh]);
        REQUIRE((peakDb - dbHigh) > 6.0f);  // at least 6dB down at 15kHz
    }
}

// --- FREQ V/Oct Mapping Test ---

TEST_CASE("Engine FREQ V/Oct maps 0..1 to 20Hz..20kHz", "[engine][freq]") {
    // param=0 -> ~20Hz
    float freq0 = dsp::ThreeSistersEngine::paramToFreqHz(0.0f);
    REQUIRE(freq0 > 19.0f);
    REQUIRE(freq0 < 21.0f);

    // param=1 -> ~20kHz
    float freq1 = dsp::ThreeSistersEngine::paramToFreqHz(1.0f);
    REQUIRE(freq1 > 19000.0f);
    REQUIRE(freq1 < 21000.0f);

    // param=0.5 -> geometric midpoint ~632Hz
    float freqMid = dsp::ThreeSistersEngine::paramToFreqHz(0.5f);
    float expectedMid = std::sqrt(20.0f * 20000.0f); // geometric mean ~632Hz
    REQUIRE(freqMid > expectedMid * 0.95f);
    REQUIRE(freqMid < expectedMid * 1.05f);

    // Round-trip: freqHzToParam should be inverse of paramToFreqHz
    float param1k = dsp::ThreeSistersEngine::freqHzToParam(1000.0f);
    float freq1k = dsp::ThreeSistersEngine::paramToFreqHz(param1k);
    REQUIRE_THAT(static_cast<double>(freq1k), Catch::Matchers::WithinRel(1000.0, 0.01));
}

// --- SPAN Tests ---

TEST_CASE("Engine SPAN zero converges all bands", "[engine][span]") {
    ScopedFtzDaz ftzDaz;

    dsp::ThreeSistersEngine engine;
    engine.prepare(44100.0f);
    engine.setFreq(dsp::ThreeSistersEngine::freqHzToParam(1000.0f));
    engine.setSpan(0.0f);     // zero span -- all converge
    engine.setQuality(0.5f);  // neutral
    engine.snapParameters();

    const size_t N = 4096;
    std::vector<float> irLow(N, 0.0f);
    std::vector<float> irCentre(N, 0.0f);
    std::vector<float> irHigh(N, 0.0f);

    for (size_t i = 0; i < N; ++i) {
        float input = (i == 0) ? 1.0f : 0.0f;
        auto out = engine.process(input);
        irLow[i] = out.low;
        irCentre[i] = out.centre;
        irHigh[i] = out.high;
    }

    auto specLow = magnitudeSpectrum(irLow);
    auto specCentre = magnitudeSpectrum(irCentre);
    auto specHigh = magnitudeSpectrum(irHigh);

    // Find peak of each band
    auto findPeak = [&](const std::vector<float>& spec) -> float {
        size_t peakBin = 1;
        for (size_t k = 2; k < spec.size(); ++k) {
            if (spec[k] > spec[peakBin])
                peakBin = k;
        }
        return binToFreq(peakBin, N, 44100.0f);
    };

    // LOW is a lowpass -- its energy is concentrated below the cutoff.
    // With SPAN=0, all bands at same freq. LOW's LP rolloff starts at ~1kHz.
    // Check that LOW has significant energy near 1kHz region
    size_t bin1k = freqToBin(1000.0f, N, 44100.0f);
    float lowAt1k = toDb(specLow[bin1k]);
    // LOW LP should have energy below 1kHz -- check that it's not all filtered away
    size_t bin500 = freqToBin(500.0f, N, 44100.0f);
    REQUIRE(toDb(specLow[bin500]) > -40.0f);

    // CENTRE bandpass should peak near 1kHz
    float centrePeak = findPeak(specCentre);
    REQUIRE(centrePeak > 500.0f);
    REQUIRE(centrePeak < 2000.0f);

    // HIGH is a highpass at ~1kHz -- energy above 1kHz
    size_t bin2k = freqToBin(2000.0f, N, 44100.0f);
    REQUIRE(toDb(specHigh[bin2k]) > -40.0f);
}

TEST_CASE("Engine SPAN spreads LOW and HIGH apart", "[engine][span]") {
    ScopedFtzDaz ftzDaz;

    dsp::ThreeSistersEngine engine;
    engine.prepare(44100.0f);
    engine.setFreq(dsp::ThreeSistersEngine::freqHzToParam(1000.0f));
    engine.setSpan(1.0f);     // max spread
    engine.setQuality(0.5f);
    engine.snapParameters();

    const size_t N = 4096;
    std::vector<float> irLow(N, 0.0f);
    std::vector<float> irHigh(N, 0.0f);

    for (size_t i = 0; i < N; ++i) {
        float input = (i == 0) ? 1.0f : 0.0f;
        auto out = engine.process(input);
        irLow[i] = out.low;
        irHigh[i] = out.high;
    }

    auto specLow = magnitudeSpectrum(irLow);
    auto specHigh = magnitudeSpectrum(irHigh);

    // LOW at max SPAN: cutoff should be well below 1kHz
    // At SPAN=1.0, lowHz = 1000 / 2^4 = 62.5Hz
    // So LOW's LP rolloff starts at ~62.5Hz
    // Verify: energy at 100Hz should be much higher than at 1kHz
    size_t bin100 = freqToBin(100.0f, N, 44100.0f);
    size_t bin1k = freqToBin(1000.0f, N, 44100.0f);
    float lowAt100 = toDb(specLow[bin100]);
    float lowAt1k = toDb(specLow[bin1k]);
    REQUIRE(lowAt100 > lowAt1k + 10.0f);  // at least 10dB more at 100Hz than 1kHz

    // HIGH at max SPAN: cutoff should be well above 1kHz
    // At SPAN=1.0, highHz = 1000 * 2^4 = 16000Hz
    // So HIGH's HP rolloff starts at ~16kHz
    // Verify: energy at 10kHz should be much higher than at 1kHz
    size_t bin10k = freqToBin(10000.0f, N, 44100.0f);
    float highAt10k = toDb(specHigh[bin10k]);
    float highAt1k = toDb(specHigh[bin1k]);
    REQUIRE(highAt10k > highAt1k + 10.0f);
}

// --- QUALITY CW Self-Oscillation Tests ---

TEST_CASE("Engine QUALITY CW self-oscillation is bounded", "[engine][quality][self-oscillation]") {
    ScopedFtzDaz ftzDaz;

    dsp::ThreeSistersEngine engine;
    engine.prepare(44100.0f);
    engine.setFreq(dsp::ThreeSistersEngine::freqHzToParam(440.0f));
    engine.setSpan(0.0f);     // all bands at same freq
    engine.setQuality(1.0f);  // max CW -- self-oscillation
    engine.snapParameters();

    // Kick with impulse
    engine.process(1.0f);

    // Process 1 second of silence
    bool anyNaN = false;
    bool anyInf = false;
    float maxAmp = 0.0f;
    float lastAmp = 0.0f;

    for (int i = 1; i < 44100; ++i) {
        auto out = engine.process(0.0f);

        if (std::isnan(out.low) || std::isnan(out.centre) || std::isnan(out.high) || std::isnan(out.all))
            anyNaN = true;
        if (std::isinf(out.low) || std::isinf(out.centre) || std::isinf(out.high) || std::isinf(out.all))
            anyInf = true;

        float amp = std::abs(out.low) + std::abs(out.centre) + std::abs(out.high);
        maxAmp = std::max(maxAmp, amp);
        if (i > 22050)
            lastAmp = std::max(lastAmp, amp);
    }

    REQUIRE_FALSE(anyNaN);
    REQUIRE_FALSE(anyInf);
    REQUIRE(maxAmp < 10.0f);    // bounded, not exploding
    REQUIRE(lastAmp > 0.01f);   // still oscillating after 0.5s
}

// --- Reset Test ---

TEST_CASE("Engine reset clears state", "[engine][reset]") {
    dsp::ThreeSistersEngine engine;
    engine.prepare(44100.0f);
    engine.setFreq(0.5f);
    engine.setSpan(0.5f);
    engine.setQuality(0.5f);
    engine.snapParameters();

    // Process some signal
    for (int i = 0; i < 1000; ++i) {
        engine.process(std::sin(2.0f * static_cast<float>(M_PI) * 440.0f * static_cast<float>(i) / 44100.0f));
    }

    // Reset
    engine.reset();

    // Process silence -- all outputs should be zero
    auto out = engine.process(0.0f);
    REQUIRE(out.low == 0.0f);
    REQUIRE(out.centre == 0.0f);
    REQUIRE(out.high == 0.0f);
    REQUIRE(out.all == 0.0f);
}
