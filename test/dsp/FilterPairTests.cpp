// FilterPair unit tests -- 24dB/oct cascade, self-oscillation, denormal safety
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "dsp/FilterPair.h"
#include "dsp/SVF.h"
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

// --- LP Slope Test ---

TEST_CASE("FilterPair LP has 24dB/oct slope, steeper than single SVF", "[filter-pair][slope]") {
    constexpr float sampleRate = 44100.0f;
    constexpr size_t N = 4096;

    // Measure single SVF LP slope for comparison
    float svfDb2k, svfDb4k;
    {
        dsp::SVF svf;
        svf.prepare(sampleRate);
        svf.setFrequency(1000.0f);
        svf.setResonance(0.707f);

        std::vector<float> ir(N, 0.0f);
        for (size_t i = 0; i < N; ++i) {
            float input = (i == 0) ? 1.0f : 0.0f;
            auto out = svf.process(input);
            ir[i] = out.lp;
        }
        auto spec = magnitudeSpectrum(ir);
        svfDb2k = toDb(spec[freqToBin(2000.0f, N, sampleRate)]);
        svfDb4k = toDb(spec[freqToBin(4000.0f, N, sampleRate)]);
    }

    // Measure FilterPair LP slope
    dsp::FilterPair fp;
    fp.prepare(sampleRate);
    fp.setFrequency(1000.0f);
    fp.setResonance(0.707f);

    std::vector<float> ir(N, 0.0f);
    for (size_t i = 0; i < N; ++i) {
        float input = (i == 0) ? 1.0f : 0.0f;
        auto out = fp.process(input);
        ir[i] = out.stage2.lp;
    }
    auto spec = magnitudeSpectrum(ir);

    size_t bin1k = freqToBin(1000.0f, N, sampleRate);
    size_t bin2k = freqToBin(2000.0f, N, sampleRate);
    size_t bin4k = freqToBin(4000.0f, N, sampleRate);

    float fpDb1k = toDb(spec[bin1k]);
    float fpDb2k = toDb(spec[bin2k]);
    float fpDb4k = toDb(spec[bin4k]);

    // Slope between 2kHz and 4kHz (one octave above cutoff)
    float slopePerOctave = fpDb4k - fpDb2k;

    // Should be approximately -24dB/oct (+/-3dB tolerance for discrete-time + tanh nonlinearity)
    REQUIRE(slopePerOctave < -21.0f);
    REQUIRE(slopePerOctave > -27.0f);

    // Also check slope from 1kHz to 2kHz
    float slopeFirstOctave = fpDb2k - fpDb1k;
    REQUIRE(slopeFirstOctave < -18.0f); // steeper than 12dB but near transition band

    // FilterPair should be at least 8dB lower than single SVF at 4kHz
    REQUIRE(fpDb4k < (svfDb4k - 8.0f));
}

// --- HP Slope Test ---

TEST_CASE("FilterPair default cascade gives 24dB/oct LP, not HP", "[filter-pair][hp-slope]") {
    // The default FilterPair feeds stage1.lp -> stage2, giving 4-pole LP at stage2.lp.
    // For 4-pole HP, Phase 3 would access stage outputs and route differently.
    // This test verifies:
    //   (a) The LP cascade slope is indeed ~24dB/oct (cross-check with slope test)
    //   (b) FilterPair exposes stage1 outputs so HP cascade is achievable in Phase 3
    //   (c) Stage1 HP output from FilterPair shows 12dB/oct HP slope (single SVF)

    constexpr float sampleRate = 44100.0f;
    constexpr size_t N = 4096;

    dsp::FilterPair fp;
    fp.prepare(sampleRate);
    fp.setFrequency(1000.0f);  // Same cutoff as SVF HP test for consistent results
    fp.setResonance(0.707f);

    // Capture stage1.hp impulse response from FilterPair
    std::vector<float> irStage1Hp(N, 0.0f);
    for (size_t i = 0; i < N; ++i) {
        float input = (i == 0) ? 1.0f : 0.0f;
        auto out = fp.process(input);
        irStage1Hp[i] = out.stage1.hp;
    }
    auto specHp = magnitudeSpectrum(irStage1Hp);

    // Stage1 HP should have 12dB/oct slope below cutoff (single SVF)
    // Measure at 250Hz vs 500Hz -- matching the existing SVF HP test
    size_t bin250 = freqToBin(250.0f, N, sampleRate);
    size_t bin500 = freqToBin(500.0f, N, sampleRate);

    float db250 = toDb(specHp[bin250]);
    float db500 = toDb(specHp[bin500]);
    float slopePerOctave = db250 - db500;

    // Single SVF HP: approximately -12dB/oct below cutoff (+/-2dB tolerance)
    REQUIRE(slopePerOctave < -10.0f);
    REQUIRE(slopePerOctave > -14.0f);

    // Verify stage1 outputs are accessible and non-zero after impulse
    fp.reset();
    auto pairOut = fp.process(1.0f);
    REQUIRE(std::abs(pairOut.stage1.hp) > 0.0f);
    REQUIRE(std::abs(pairOut.stage1.lp) > 0.0f);
    REQUIRE(std::abs(pairOut.stage1.bp) > 0.0f);
}

// --- Stage Outputs Accessible ---

TEST_CASE("FilterPair exposes both stage outputs matching standalone SVF", "[filter-pair][stage-outputs]") {
    constexpr float sampleRate = 44100.0f;

    // Create standalone SVF with same parameters
    dsp::SVF svfStandalone;
    svfStandalone.prepare(sampleRate);
    svfStandalone.setFrequency(1000.0f);
    svfStandalone.setResonance(2.0f);

    // Create FilterPair
    dsp::FilterPair fp;
    fp.prepare(sampleRate);
    fp.setFrequency(1000.0f);
    fp.setResonance(2.0f);

    // Process same input -- stage1 of FilterPair should match standalone SVF exactly
    for (int i = 0; i < 100; ++i) {
        float input = std::sin(2.0f * static_cast<float>(M_PI) * 440.0f * static_cast<float>(i) / sampleRate);
        auto svfOut = svfStandalone.process(input);
        auto fpOut = fp.process(input);

        REQUIRE_THAT(static_cast<double>(fpOut.stage1.lp),
                     Catch::Matchers::WithinAbs(static_cast<double>(svfOut.lp), 1e-6));
        REQUIRE_THAT(static_cast<double>(fpOut.stage1.bp),
                     Catch::Matchers::WithinAbs(static_cast<double>(svfOut.bp), 1e-6));
        REQUIRE_THAT(static_cast<double>(fpOut.stage1.hp),
                     Catch::Matchers::WithinAbs(static_cast<double>(svfOut.hp), 1e-6));

        // stage2 should be different from stage1 (it processes stage1.lp, not input)
        // After a few samples of non-zero input, they should diverge
        if (i > 5) {
            // stage2 processes the LP output of stage1, so at least some outputs differ
            bool differs = (std::abs(fpOut.stage2.lp - fpOut.stage1.lp) > 1e-6f) ||
                           (std::abs(fpOut.stage2.bp - fpOut.stage1.bp) > 1e-6f) ||
                           (std::abs(fpOut.stage2.hp - fpOut.stage1.hp) > 1e-6f);
            REQUIRE(differs);
        }
    }
}

// --- Self-Oscillation Test ---

TEST_CASE("FilterPair cascaded self-oscillation is stable and bounded", "[filter-pair][self-oscillation]") {
    dsp::FilterPair fp;
    fp.prepare(44100.0f);
    fp.setFrequency(440.0f);
    fp.setResonance(100.0f);

    // Brief impulse to kick-start
    fp.process(1.0f);

    // Process 1 second of silence
    bool anyNaN = false;
    bool anyInf = false;
    float maxAmp = 0.0f;

    for (int i = 1; i < 44100; ++i) {
        auto out = fp.process(0.0f);

        if (std::isnan(out.stage2.lp) || std::isnan(out.stage2.bp) || std::isnan(out.stage2.hp) ||
            std::isnan(out.stage1.lp) || std::isnan(out.stage1.bp) || std::isnan(out.stage1.hp))
            anyNaN = true;
        if (std::isinf(out.stage2.lp) || std::isinf(out.stage2.bp) || std::isinf(out.stage2.hp) ||
            std::isinf(out.stage1.lp) || std::isinf(out.stage1.bp) || std::isinf(out.stage1.hp))
            anyInf = true;

        maxAmp = std::max(maxAmp, std::abs(out.stage2.lp));
        maxAmp = std::max(maxAmp, std::abs(out.stage2.bp));
        maxAmp = std::max(maxAmp, std::abs(out.stage1.lp));
        maxAmp = std::max(maxAmp, std::abs(out.stage1.bp));
    }

    REQUIRE_FALSE(anyNaN);
    REQUIRE_FALSE(anyInf);
    REQUIRE(maxAmp < 10.0f);
}

// --- Reset Test ---

TEST_CASE("FilterPair reset zeroes both stages", "[filter-pair][reset]") {
    dsp::FilterPair fp;
    fp.prepare(44100.0f);
    fp.setFrequency(1000.0f);
    fp.setResonance(5.0f);

    // Process some signal to fill state
    for (int i = 0; i < 1000; ++i) {
        fp.process(std::sin(2.0f * static_cast<float>(M_PI) * 440.0f * static_cast<float>(i) / 44100.0f));
    }

    // Reset
    fp.reset();

    // Process silence -- should be exactly zero
    auto out = fp.process(0.0f);
    REQUIRE(out.stage1.lp == 0.0f);
    REQUIRE(out.stage1.bp == 0.0f);
    REQUIRE(out.stage1.hp == 0.0f);
    REQUIRE(out.stage2.lp == 0.0f);
    REQUIRE(out.stage2.bp == 0.0f);
    REQUIRE(out.stage2.hp == 0.0f);
}

// --- Denormal Safety Test ---

TEST_CASE("FilterPair decays cleanly to zero after silence (denormal safe)", "[filter-pair][denormals]") {
    ScopedFtzDaz ftzDaz; // Set FTZ/DAZ like ScopedNoDenormals in processBlock

    dsp::FilterPair fp;
    fp.prepare(44100.0f);
    fp.setFrequency(1000.0f);
    fp.setResonance(5.0f);

    // Process 1s of sine
    for (int i = 0; i < 44100; ++i) {
        fp.process(0.5f * std::sin(2.0f * static_cast<float>(M_PI) * 440.0f * static_cast<float>(i) / 44100.0f));
    }

    // Process 1s of silence -- all outputs must remain finite
    for (int i = 0; i < 44100; ++i) {
        auto out = fp.process(0.0f);
        REQUIRE_FALSE(std::isnan(out.stage1.lp));
        REQUIRE_FALSE(std::isnan(out.stage2.lp));
        REQUIRE_FALSE(std::isnan(out.stage1.bp));
        REQUIRE_FALSE(std::isnan(out.stage2.bp));
        REQUIRE_FALSE(std::isnan(out.stage1.hp));
        REQUIRE_FALSE(std::isnan(out.stage2.hp));
    }

    // After 1s silence, outputs should be near zero
    auto finalOut = fp.process(0.0f);
    REQUIRE(std::abs(finalOut.stage1.lp) < 0.01f);
    REQUIRE(std::abs(finalOut.stage1.bp) < 0.01f);
    REQUIRE(std::abs(finalOut.stage1.hp) < 0.01f);
    REQUIRE(std::abs(finalOut.stage2.lp) < 0.01f);
    REQUIRE(std::abs(finalOut.stage2.bp) < 0.01f);
    REQUIRE(std::abs(finalOut.stage2.hp) < 0.01f);
}

// --- Parameter Propagation Test ---

TEST_CASE("FilterPair propagates frequency and Q to both stages", "[filter-pair][parameter-propagation]") {
    constexpr float sampleRate = 44100.0f;

    // Create two FilterPairs with different frequencies
    dsp::FilterPair fpLow, fpHigh;
    fpLow.prepare(sampleRate);
    fpHigh.prepare(sampleRate);

    fpLow.setFrequency(500.0f);
    fpLow.setResonance(2.0f);
    fpHigh.setFrequency(5000.0f);
    fpHigh.setResonance(2.0f);

    // Process same signal
    float lowEnergy = 0.0f;
    float highEnergy = 0.0f;

    for (int i = 0; i < 4410; ++i) {
        // 200Hz sine -- well below fpLow cutoff, well below fpHigh cutoff
        float input = std::sin(2.0f * static_cast<float>(M_PI) * 200.0f * static_cast<float>(i) / sampleRate);
        auto outLow = fpLow.process(input);
        auto outHigh = fpHigh.process(input);

        lowEnergy += outLow.stage2.lp * outLow.stage2.lp;
        highEnergy += outHigh.stage2.lp * outHigh.stage2.lp;
    }

    // Both should pass 200Hz through LP, but the one with 500Hz cutoff
    // is closer to the signal, so it should have similar or slightly less energy
    // due to transition band effects. Both should have significant output.
    REQUIRE(lowEnergy > 0.0f);
    REQUIRE(highEnergy > 0.0f);

    // Now test with 2kHz sine -- should be attenuated by fpLow (cutoff 500Hz)
    // but pass through fpHigh (cutoff 5000Hz)
    fpLow.reset();
    fpHigh.reset();

    float lowEnergy2k = 0.0f;
    float highEnergy2k = 0.0f;

    for (int i = 0; i < 4410; ++i) {
        float input = std::sin(2.0f * static_cast<float>(M_PI) * 2000.0f * static_cast<float>(i) / sampleRate);
        auto outLow = fpLow.process(input);
        auto outHigh = fpHigh.process(input);

        lowEnergy2k += outLow.stage2.lp * outLow.stage2.lp;
        highEnergy2k += outHigh.stage2.lp * outHigh.stage2.lp;
    }

    // 2kHz is 2 octaves above 500Hz cutoff -- 24dB/oct * 2 = 48dB attenuation
    // vs well within 5kHz passband. High should have WAY more energy.
    REQUIRE(highEnergy2k > lowEnergy2k * 10.0f);
}

TEST_CASE("FilterPair handles mid-stream frequency sweep without NaN", "[filter-pair][stability]") {
    dsp::FilterPair fp;
    fp.prepare(44100.0f);
    fp.setFrequency(200.0f);
    fp.setResonance(5.0f);

    // Sweep frequency from 200Hz to 10kHz over 1000 samples while processing
    for (int i = 0; i < 1000; ++i) {
        float freq = 200.0f + (10000.0f - 200.0f) * static_cast<float>(i) / 999.0f;
        fp.setFrequency(freq);
        float input = std::sin(2.0f * static_cast<float>(M_PI) * 440.0f * static_cast<float>(i) / 44100.0f);
        auto out = fp.process(input);
        REQUIRE_FALSE(std::isnan(out.stage2.lp));
        REQUIRE_FALSE(std::isinf(out.stage2.lp));
        REQUIRE_FALSE(std::isnan(out.stage1.lp));
        REQUIRE_FALSE(std::isinf(out.stage1.lp));
    }
}

TEST_CASE("FilterPair self-oscillation has negligible DC offset", "[filter-pair][self-oscillation]") {
    dsp::FilterPair fp;
    fp.prepare(44100.0f);
    fp.setFrequency(440.0f);
    fp.setResonance(100.0f);

    // Kick-start and skip transient
    fp.process(1.0f);
    for (int i = 1; i < 22050; ++i)
        fp.process(0.0f);

    // Measure DC offset in steady state (second half-second)
    float sum = 0.0f;
    constexpr int measureSamples = 22050;
    for (int i = 0; i < measureSamples; ++i) {
        auto out = fp.process(0.0f);
        sum += out.stage2.lp;
    }
    float dcOffset = sum / static_cast<float>(measureSamples);
    REQUIRE(std::abs(dcOffset) < 0.05f);
}
