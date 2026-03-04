# Phase 2: Core DSP -- SVF and Filter Pair - Research

**Researched:** 2026-03-04
**Domain:** Digital audio DSP -- topology-preserving transform state-variable filter, nonlinear analog modeling
**Confidence:** HIGH

## Summary

This phase implements the foundational DSP building blocks for the Three Sisters plugin: a TPT (topology-preserving transform) state-variable filter based on Andrew Simper's Cytomic equations, with tanh saturation at integrator outputs for analog warmth and self-oscillation limiting, a cascaded filter pair for 4-pole (24dB/oct) response, and exponential parameter smoothing. All code is JUCE-free and header-only for unit testability and inlining on hot paths.

The Cytomic SVF form is the industry standard for virtual analog filter implementation. The equations are well-documented, publicly available, and proven in production audio software. The key technical challenges are: (1) placing tanh saturation correctly at integrator state updates without breaking the TPT zero-delay feedback structure, (2) achieving clean self-oscillation via saturation-based amplitude limiting rather than explicit gain normalization, and (3) verifying frequency response slopes and self-oscillation behavior through automated tests using impulse response analysis and steady-state waveform measurement.

**Primary recommendation:** Implement the Cytomic `SvfLinearTrapOptimised2` equations verbatim for the linear core, then add tanh saturation at the `ic1eq`/`ic2eq` state update points to model OTA integrator compression. Use a simple struct return for simultaneous LP/BP/HP outputs. Cascade two instances in a `FilterPair` wrapper. Keep saturation and smoothing as separate concerns from the SVF math.

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions
- Cytomic TPT form producing simultaneous LP, BP, HP outputs from every process call
- FilterPair class owns and manages both SVF stages internally (encapsulated 4-pole)
- Per-sample processing: `process(float input)` returns `{lp, bp, hp}` struct
- SVF accepts frequency in Hz + sample rate; converts to TPT coefficient `g` internally
- tanh saturation applied at integrator outputs (s1, s2) -- matches OTA integrator behavior in original hardware
- Subtle warmth: unity gain scaling so signals below ~0.5 pass nearly linear, soft clipping only on peaks
- Fixed saturation curve -- not parameterized (no drive knob). Tuned to Three Sisters character
- Use `std::tanh` -- accurate, well-optimized on modern CPUs. Profile later, swap to approximation only if bottleneck
- Amplitude limited by integrator saturation (tanh naturally compresses growing signal) -- no explicit gain normalization
- Input signal modulates the oscillating filter (AM, frequency pulling) -- classic Three Sisters interaction
- Exponential Q-to-resonance mapping for fine control near self-oscillation threshold
- Frequency range: 20 Hz -- 20 kHz (full audible range; oversampling refines high end in Phase 5)
- DSP classes in `src/dsp/` subdirectory, separate from JUCE plugin code
- Header-only implementation for inlining on per-sample hot paths
- DSP tests in `test/dsp/` mirroring source structure
- ParameterSmoother as a separate reusable utility class (not built into SVF)

### Claude's Discretion
- Exact TPT coefficient computation and state update equations
- Denormal protection strategy (flush-to-zero vs. DC offset vs. JUCE ScopedNoDenormals)
- Internal gain staging between cascaded SVF stages
- Test tolerances for frequency response verification
- Parameter smoother time constant (spec says ~5-10ms)

### Deferred Ideas (OUT OF SCOPE)
None -- discussion stayed within phase scope
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|-----------------|
| DSP-01 | Custom TPT (Cytomic) state-variable filter with simultaneous LP/BP/HP outputs | Cytomic `SvfLinearTrapOptimised2` equations provide the exact coefficient computation and per-sample tick. The `processSample` function computes v1 (bandpass), v2 (lowpass), and derives highpass as `v0 - k*v1 - v2`. Return all three in a struct. |
| DSP-02 | Two SVFs cascaded per filter band for 4-pole response | FilterPair encapsulates two SVF instances. For lowpass: feed input to SVF1, take SVF1.lp as input to SVF2, output SVF2.lp = 24dB/oct LP. Same pattern for HP. BP cascade is LP->HP or HP->LP depending on mode (Phase 3 concern). |
| DSP-10 | Self-oscillation produces clean sine waves at cutoff frequencies (tanh saturation in feedback path) | tanh at integrator state updates (`ic1eq`, `ic2eq`) naturally limits amplitude growth. When Q exceeds critical damping threshold, the filter oscillates with amplitude bounded by tanh compression. No explicit gain normalization needed. |
| DSP-11 | Per-sample exponential parameter smoothing on all knob parameters (~5-10ms time constant) | One-pole exponential smoother: `z = z + alpha * (target - z)` where `alpha = 1 - exp(-2*pi / (timeMs * 0.001 * sampleRate))`. Separate ParameterSmoother utility class. |
| DSP-12 | Denormal protection via ScopedNoDenormals in processBlock | JUCE `ScopedNoDenormals` already used in processBlock (Phase 1). Sets FTZ+DAZ bits in MXCSR register. DSP code itself needs no additional protection -- the CPU-level flush handles denormals transparently for all downstream math. |
| DSP-13 | Soft saturation (tanh) at SVF integrator outputs for analog-style gain staging | Apply `std::tanh()` to `ic1eq` and `ic2eq` after each state update. This models OTA integrator compression in the Three Sisters hardware. Signals below ~0.5 pass nearly linearly; peaks are soft-clipped. |
</phase_requirements>

## Standard Stack

### Core

| Component | Version | Purpose | Why Standard |
|-----------|---------|---------|--------------|
| Cytomic SVF equations | SvfLinearTrapOptimised2 (2014, rev. 2016) | TPT state-variable filter core math | Industry standard by Andrew Simper (Cytomic). Used in JUCE's own StateVariableTPTFilter, Ableton, u-he, and countless production plugins. Public domain. |
| `std::tanh` | C++17 `<cmath>` | Integrator saturation | Accurate, well-optimized on modern CPUs (Apple Accelerate on macOS). User explicitly chose this over approximations. |
| Catch2 | v3.7.1 | Unit test framework | Already configured in project CMake. FetchContent from GitHub. |

### Supporting

| Component | Version | Purpose | When to Use |
|-----------|---------|---------|-------------|
| `<cmath>` (std::tan, std::exp, std::tanh) | C++17 standard | Coefficient computation, saturation, smoother | Always -- core math functions for filter coefficients |
| `<cstdint>` / `<cfloat>` | C++17 standard | Type definitions, float limits | Denormal threshold constants if needed |

### Alternatives Considered

| Instead of | Could Use | Tradeoff |
|------------|-----------|----------|
| `std::tanh` | Fast tanh approx `x / (1 + abs(x))` or Pade approximant | ~3-5x faster but less accurate near saturation knee; user explicitly deferred this optimization |
| Header-only SVF | Separate .cpp compilation | Loses guaranteed inlining on per-sample hot path; user chose header-only |
| JUCE dsp::StateVariableTPTFilter | Custom implementation | JUCE version doesn't support tanh saturation or multi-output struct return; custom needed for Three Sisters character |

## Architecture Patterns

### Recommended Project Structure
```
src/
├── dsp/
│   ├── SVF.h              # TPT state-variable filter (header-only)
│   ├── FilterPair.h       # Cascaded 2x SVF for 4-pole response (header-only)
│   └── ParameterSmoother.h # Exponential one-pole parameter smoother (header-only)
├── PluginProcessor.h
├── PluginProcessor.cpp
├── PluginEditor.h
└── PluginEditor.cpp
test/
├── dsp/
│   ├── SVFTests.cpp        # SVF unit tests (frequency response, self-oscillation, saturation)
│   ├── FilterPairTests.cpp # Cascade tests (4-pole slope, gain staging)
│   └── ParameterSmootherTests.cpp # Smoother convergence tests
└── PluginTests.cpp          # Existing Phase 1 tests
```

### Pattern 1: Cytomic TPT SVF with Multi-Output Return

**What:** Per-sample SVF processing that returns all three filter outputs simultaneously
**When to use:** Every filter computation -- the TPT form inherently computes LP, BP, HP together

**Coefficient computation** (called when frequency or Q changes):
```cpp
// Source: Cytomic SvfLinearTrapOptimised2.pdf / GitHub gist hollance/2891d89c57adc71d9560bcf0e1e55c4b
struct FilterOutput {
    float lp;  // lowpass
    float bp;  // bandpass
    float hp;  // highpass
};

// Coefficient update -- call when freq or Q changes
void setFrequency(float freqHz, float sampleRate) {
    g = std::tan(M_PI * freqHz / sampleRate);
    updateCoefficients();
}

void setQ(float Q) {
    k = 1.0f / Q;  // k = 2 * (1 - damping), or simply 1/Q
    updateCoefficients();
}

void updateCoefficients() {
    a1 = 1.0f / (1.0f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
}
```

**Per-sample processing** (called for every audio sample):
```cpp
// Source: Cytomic SvfLinearTrapOptimised2.pdf
FilterOutput process(float v0) {
    float v3 = v0 - ic2eq;
    float v1 = a1 * ic1eq + a2 * v3;
    float v2 = ic2eq + a2 * ic1eq + a3 * v3;

    // State update with tanh saturation (OTA integrator modeling)
    ic1eq = std::tanh(2.0f * v1 - ic1eq);
    ic2eq = std::tanh(2.0f * v2 - ic2eq);

    return {
        .lp = v2,                    // lowpass output
        .bp = v1,                    // bandpass output
        .hp = v0 - k * v1 - v2      // highpass output
    };
}
```

**Key insight:** The highpass output is computed as `hp = v0 - k*v1 - v2` (input minus damped bandpass minus lowpass). This is a mathematical identity of the SVF -- not a separate filter computation. All three outputs come from the same two integrator evaluations.

### Pattern 2: Cascaded FilterPair for 4-Pole Response

**What:** Two SVF instances in series, encapsulated in a single class
**When to use:** When 24dB/oct slope is needed (Three Sisters uses cascaded pairs per filter band)

```cpp
class FilterPair {
    SVF stage1;
    SVF stage2;

public:
    void setFrequency(float freqHz, float sampleRate) {
        stage1.setFrequency(freqHz, sampleRate);
        stage2.setFrequency(freqHz, sampleRate);
    }

    void setQ(float Q) {
        stage1.setQ(Q);
        stage2.setQ(Q);
    }

    // Returns outputs from BOTH stages -- Phase 3 picks which taps to use
    FilterOutput process(float input) {
        auto out1 = stage1.process(input);
        auto out2 = stage2.process(out1.lp);  // cascade LP for 4-pole LP
        return out2;  // or return both stages for Phase 3 flexibility
    }
};
```

**Important:** The specific cascade routing (LP->LP for lowpass, HP->HP for highpass, HP->LP for bandpass) is a Phase 3 concern. Phase 2 FilterPair should expose both stage outputs so Phase 3 can wire the routing.

### Pattern 3: Exponential One-Pole Parameter Smoother

**What:** Per-sample exponential smoothing to prevent zipper artifacts on parameter changes
**When to use:** Every parameter that changes from the UI/automation (frequency, Q)

```cpp
// Source: musicdsp.org one-pole LPF for smooth parameter changes
class ParameterSmoother {
    float currentValue = 0.0f;
    float targetValue = 0.0f;
    float alpha = 0.0f;  // smoothing coefficient

public:
    void prepare(float timeMs, float sampleRate) {
        alpha = 1.0f - std::exp(-2.0f * M_PI / (timeMs * 0.001f * sampleRate));
    }

    void setTarget(float newTarget) {
        targetValue = newTarget;
    }

    float next() {
        currentValue += alpha * (targetValue - currentValue);
        return currentValue;
    }

    bool isSmoothing() const {
        return std::abs(targetValue - currentValue) > 1e-6f;
    }
};
```

**Time constant guidance:** 5-10ms provides inaudible transitions for frequency and Q changes. At 44.1kHz, 5ms = ~220 samples to converge within 1% of target. The `alpha` coefficient is sample-rate dependent -- recalculate in `prepare()` when sample rate changes.

### Anti-Patterns to Avoid

- **Computing coefficients per-sample when parameters haven't changed:** The `g`, `k`, `a1`, `a2`, `a3` coefficients only need recomputation when frequency or Q actually changes. Use the smoother's `isSmoothing()` to gate coefficient updates.
- **Applying saturation to filter outputs instead of integrator states:** The Three Sisters character comes from OTA integrators saturating internally, not from output clipping. Saturation must be at `ic1eq`/`ic2eq` state updates.
- **Using double precision for per-sample processing:** The plugin processes `float` (32-bit) audio. Using `double` in the hot path wastes cache bandwidth and SIMD width. Coefficient computation can use double if needed, but per-sample math should be float.
- **Recalculating `tan()` per sample:** `std::tan` is expensive. Only call it when the smoothed frequency value actually changes (which during smoothing is every sample -- but once converged, skip it).

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| SVF filter math | Custom difference equations from scratch | Cytomic SvfLinearTrapOptimised2 equations | Proven zero-delay feedback topology. Hand-derived equations risk instability at high frequencies, wrong resonance behavior, or phase errors. |
| Parameter smoothing | Linear interpolation or sample-counting ramps | Exponential one-pole smoother | Linear ramps have discontinuous derivatives (audible at transitions). Exponential is the industry standard -- smooth, asymptotic, single multiply per sample. |
| Denormal protection in DSP code | Manual tiny-value addition or if-checks | JUCE ScopedNoDenormals (already in processBlock) | CPU-level FTZ/DAZ is zero-cost and handles all math operations uniformly. Manual checks add branches in the hot path. |
| Frequency response testing | Manual dB calculations from output samples | Impulse response -> FFT -> magnitude spectrum | Trying to verify slopes by feeding single frequencies is fragile and slow. An impulse response captures the complete frequency response in one pass. |

**Key insight:** The Cytomic equations are the "don't hand-roll" item for this phase. They encode decades of DSP research into a handful of multiplies and adds. The temptation to derive SVF equations from first principles leads to subtle bugs (especially around frequency warping and zero-delay feedback).

## Common Pitfalls

### Pitfall 1: Frequency Warping at High Frequencies
**What goes wrong:** The `g = tan(pi * f / fs)` coefficient warps toward infinity as frequency approaches Nyquist. At 20kHz with fs=44.1kHz, g = tan(0.4535 * pi) = ~7.7, which amplifies numerical errors.
**Why it happens:** The bilinear transform (trapezoidal integration) compresses the entire analog frequency axis into [0, Nyquist]. Near Nyquist, small frequency changes produce large coefficient changes.
**How to avoid:** Clamp the frequency parameter to stay well below Nyquist (e.g., `min(freqHz, sampleRate * 0.49)`). The user specified 20Hz-20kHz range, which is safe at 44.1kHz+ but should still be clamped defensively. Phase 5 oversampling will improve high-frequency accuracy.
**Warning signs:** Filter instability, NaN outputs, or wildly incorrect frequency response when cutoff is set near 20kHz at 44.1kHz sample rate.

### Pitfall 2: Saturation Placement Breaking Zero-Delay Feedback
**What goes wrong:** Applying tanh to the wrong signal (e.g., to v1/v2 before state update, or to the output signals) changes the filter's transfer function in unintended ways, potentially causing instability or loss of resonance.
**Why it happens:** The Cytomic SVF equations assume a specific signal flow. Nonlinearities must be placed where the analog circuit has them (integrator internal state) to preserve the feedback topology.
**How to avoid:** Apply `std::tanh()` only to the state update values: `ic1eq = std::tanh(2.0f * v1 - ic1eq)` and `ic2eq = std::tanh(2.0f * v2 - ic2eq)`. This is equivalent to the OTA integrator output saturating.
**Warning signs:** Filter sounds thin or lifeless (saturation too aggressive), or self-oscillation is unstable (saturation in wrong place).

### Pitfall 3: Self-Oscillation Requiring Exact Q Threshold
**What goes wrong:** Filter either never self-oscillates (Q too low) or immediately blows up (Q too high) with no usable sweet spot.
**Why it happens:** In the Cytomic SVF, self-oscillation occurs when `k` approaches 0 (Q approaches infinity). The tanh saturation must kick in before amplitude diverges. If saturation is too aggressive, oscillation is suppressed. If too mild, oscillation overshoots before saturating.
**How to avoid:** The exponential Q-to-resonance mapping provides fine control near the oscillation threshold. Test with Q values from 0.5 (gentle resonance) up to 100+ (strong self-oscillation). The tanh on ic1eq/ic2eq provides soft limiting that should produce stable oscillation for `k` values near 0 (Q > ~20).
**Warning signs:** Need to tune Q to exact decimal values to get oscillation -- the usable range should be broad.

### Pitfall 4: Denormal Stalls After Signal Decays
**What goes wrong:** After a signal stops, filter state variables decay toward zero through denormal range (1e-38 to 1e-45), causing 10-100x CPU slowdown per sample.
**Why it happens:** Without FTZ/DAZ, the CPU switches to microcode for denormalized float operations.
**How to avoid:** `juce::ScopedNoDenormals` in processBlock sets FTZ+DAZ for the entire processing scope, flushing denormals to zero in hardware. The tanh saturation also helps since `tanh(very_small) ~= very_small` doesn't prevent denormals, but FTZ handles it.
**Warning signs:** CPU meter spikes when the filter is processing silence after a signal stops. Test by processing 1 second of signal then 1 second of silence and measuring processing time.

### Pitfall 5: Cascaded Stages Amplifying Resonance Artifacts
**What goes wrong:** Two cascaded SVFs with the same Q create a sharper resonance peak than expected, because each stage contributes its own resonance. At high Q, the combined resonance can exceed the tanh saturation range, causing distortion or instability.
**Why it happens:** Two second-order sections in series multiply their resonance effects. A Q of 10 per stage gives an effective sharpness much higher than Q=10 for a single 4th-order design.
**How to avoid:** Consider applying a Q scaling factor for the cascaded pair. One common approach: use `Q_per_stage = sqrt(Q_desired)` so the combined response approximates a 4th-order Butterworth at Q=0.707. However, for the Three Sisters character with its musical resonance, the user may prefer identical Q on both stages. This is a tuning decision -- start with same-Q and adjust if self-oscillation becomes uncontrollable.
**Warning signs:** Cascaded filter has much more ringing than expected at moderate Q values.

## Code Examples

### Complete SVF Header (Skeleton)

```cpp
// src/dsp/SVF.h
// Source: Based on Cytomic SvfLinearTrapOptimised2.pdf (Andrew Simper, public domain)
#pragma once

#include <cmath>

namespace dsp {

struct FilterOutput {
    float lp = 0.0f;
    float bp = 0.0f;
    float hp = 0.0f;
};

class SVF {
public:
    void prepare(float sampleRate) {
        fs = sampleRate;
        reset();
    }

    void setFrequency(float freqHz) {
        // Clamp to safe range (below Nyquist)
        freq = std::max(20.0f, std::min(freqHz, fs * 0.49f));
        g = std::tan(static_cast<float>(M_PI) * freq / fs);
        updateCoefficients();
    }

    void setResonance(float Q) {
        k = 1.0f / std::max(Q, 0.5f);  // k = 1/Q; clamp Q >= 0.5
        updateCoefficients();
    }

    FilterOutput process(float v0) {
        float v3 = v0 - ic2eq;
        float v1 = a1 * ic1eq + a2 * v3;
        float v2 = ic2eq + a2 * ic1eq + a3 * v3;

        // Integrator state update with tanh saturation (OTA modeling)
        ic1eq = std::tanh(2.0f * v1 - ic1eq);
        ic2eq = std::tanh(2.0f * v2 - ic2eq);

        return {
            .lp = v2,
            .bp = v1,
            .hp = v0 - k * v1 - v2
        };
    }

    void reset() {
        ic1eq = 0.0f;
        ic2eq = 0.0f;
    }

private:
    void updateCoefficients() {
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    float fs = 44100.0f;
    float freq = 1000.0f;
    float g = 0.0f, k = 1.0f;
    float a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
    float ic1eq = 0.0f, ic2eq = 0.0f;
};

} // namespace dsp
```

### Testing: Frequency Response via Impulse Response

```cpp
// test/dsp/SVFTests.cpp
// Technique: Feed impulse, capture output, FFT, measure slope
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "../../src/dsp/SVF.h"
#include <cmath>
#include <vector>
#include <complex>

namespace {

// Minimal DFT for test purposes (no external FFT library needed)
// For N=4096 this takes ~16M operations -- fine for tests, not for audio
std::vector<float> magnitudeSpectrum(const std::vector<float>& signal) {
    const size_t N = signal.size();
    std::vector<float> magnitudes(N / 2);
    for (size_t k = 0; k < N / 2; ++k) {
        float re = 0.0f, im = 0.0f;
        for (size_t n = 0; n < N; ++n) {
            float angle = 2.0f * M_PI * k * n / N;
            re += signal[n] * std::cos(angle);
            im -= signal[n] * std::sin(angle);
        }
        magnitudes[k] = std::sqrt(re * re + im * im);
    }
    return magnitudes;
}

float binToFreq(size_t bin, size_t fftSize, float sampleRate) {
    return static_cast<float>(bin) * sampleRate / static_cast<float>(fftSize);
}

float toDb(float magnitude) {
    return 20.0f * std::log10(std::max(magnitude, 1e-10f));
}

} // anonymous namespace

TEST_CASE("SVF lowpass has 12dB/oct slope", "[svf][frequency-response]") {
    dsp::SVF svf;
    svf.prepare(44100.0f);
    svf.setFrequency(1000.0f);
    svf.setResonance(0.707f);  // Butterworth Q -- flat passband

    const size_t N = 4096;
    std::vector<float> impulseResponse(N, 0.0f);

    // Generate impulse response
    for (size_t i = 0; i < N; ++i) {
        float input = (i == 0) ? 1.0f : 0.0f;
        auto out = svf.process(input);
        impulseResponse[i] = out.lp;
    }

    auto spectrum = magnitudeSpectrum(impulseResponse);

    // Measure slope: compare magnitude at 2kHz vs 4kHz (one octave above cutoff)
    // Expected: -12dB/oct for a 2-pole lowpass
    size_t bin2k = static_cast<size_t>(2000.0f * N / 44100.0f);
    size_t bin4k = static_cast<size_t>(4000.0f * N / 44100.0f);

    float db2k = toDb(spectrum[bin2k]);
    float db4k = toDb(spectrum[bin4k]);
    float slopePerOctave = db4k - db2k;

    // Should be approximately -12dB/oct (tolerance for discrete-time effects)
    REQUIRE(slopePerOctave < -10.0f);
    REQUIRE(slopePerOctave > -14.0f);
}

TEST_CASE("SVF self-oscillates at high Q", "[svf][self-oscillation]") {
    dsp::SVF svf;
    svf.prepare(44100.0f);
    svf.setFrequency(440.0f);
    svf.setResonance(200.0f);  // Very high Q -- should self-oscillate

    // Feed brief impulse to kick-start oscillation
    svf.process(1.0f);

    // Let it ring for 1 second
    float maxAmp = 0.0f;
    float minAmp = 1e10f;
    const int steadyStart = 22050;  // skip first 0.5s of transient
    const int steadyEnd = 44100;

    for (int i = 1; i < steadyEnd; ++i) {
        auto out = svf.process(0.0f);
        if (i >= steadyStart) {
            float absVal = std::abs(out.bp);
            maxAmp = std::max(maxAmp, absVal);
            minAmp = std::min(minAmp, absVal);  // envelope, not instantaneous
        }
    }

    // Should be oscillating with stable amplitude (no NaN, no runaway)
    REQUIRE_FALSE(std::isnan(maxAmp));
    REQUIRE_FALSE(std::isinf(maxAmp));
    REQUIRE(maxAmp > 0.01f);      // actually oscillating
    REQUIRE(maxAmp < 10.0f);      // not exploding (tanh limits to ~1)
}
```

### Testing: Denormal Protection

```cpp
TEST_CASE("No CPU spike processing silence after signal", "[svf][denormals]") {
    dsp::SVF svf;
    svf.prepare(44100.0f);
    svf.setFrequency(1000.0f);
    svf.setResonance(5.0f);

    // Process some signal to populate state variables
    for (int i = 0; i < 4410; ++i)
        svf.process(0.5f * std::sin(2.0f * M_PI * 440.0f * i / 44100.0f));

    // Now process silence -- state decays toward zero
    // With FTZ/DAZ (set by ScopedNoDenormals in processBlock), this should
    // NOT cause CPU spikes. We can't easily test CPU time in a unit test,
    // but we can verify outputs are finite and near zero.
    float maxOutput = 0.0f;
    for (int i = 0; i < 44100; ++i) {
        auto out = svf.process(0.0f);
        REQUIRE_FALSE(std::isnan(out.lp));
        maxOutput = std::max(maxOutput, std::abs(out.lp));
    }

    // After 1 second of silence, output should be effectively zero
    // (tanh saturation means state can't stay in denormal range long)
    REQUIRE(maxOutput < 0.01f);
}
```

## State of the Art

| Old Approach | Current Approach | When Changed | Impact |
|--------------|------------------|--------------|--------|
| Chamberlin SVF (forward Euler) | Cytomic TPT SVF (trapezoidal) | ~2012 (Simper papers) | Trapezoidal integration is unconditionally stable, has correct frequency response up to Nyquist, and preserves the analog topology's zero-delay feedback. Forward Euler is unstable at high frequencies. |
| Biquad filters for per-sample processing | TPT SVF form | ~2012-2015 | SVFs provide simultaneous multi-output (LP/BP/HP), better modulation behavior, and more natural nonlinearity insertion points vs. biquads. |
| Hard clipping for self-oscillation limiting | Smooth saturation (tanh) at integrator states | Ongoing | tanh preserves waveform quality during self-oscillation, producing cleaner sines vs. the harsh harmonics of hard clipping. |
| Per-block parameter updates | Per-sample exponential smoothing | Standard practice | Eliminates zipper artifacts when automating cutoff/resonance. One-pole exponential is computationally trivial (~1 multiply + 1 add per sample per parameter). |
| Manual denormal checks (if-branches, DC offset) | CPU FTZ/DAZ flags (ScopedNoDenormals) | SSE2 era (~2001+) | Zero runtime cost, handles all floating point operations uniformly. DC offset trick can interact with filter behavior; if-branches add pipeline stalls. |

**Deprecated/outdated:**
- Chamberlin SVF: Unstable at high frequencies, incorrect frequency warping. Do not use for new implementations.
- Bilinear-transformed biquad with coefficient smoothing: Works but biquads don't naturally expose multi-output or provide clean nonlinearity insertion points.

## Open Questions

1. **Q scaling for cascaded stages**
   - What we know: Two cascaded SVFs with identical Q produce a sharper combined resonance than a single 4th-order filter at that Q. The Three Sisters hardware uses two OTA SVFs in series per band.
   - What's unclear: Whether the hardware applies the same Q to both stages, or whether it scales Q between stages. This affects how resonance/self-oscillation behaves in the 4-pole configuration.
   - Recommendation: Start with identical Q on both stages (matching the simplest hardware interpretation). Compare against actual Three Sisters hardware. If cascaded self-oscillation is too aggressive, try `Q_per_stage = sqrt(Q_overall)` as a Butterworth-like scaling.

2. **FilterPair output struct design for Phase 3 flexibility**
   - What we know: Phase 3 needs different cascade taps for different modes (LP->LP for lowpass, HP->HP for highpass, HP->LP or individual stage outputs for bandpass/formant).
   - What's unclear: Exactly which output combinations Phase 3 will need.
   - Recommendation: Design FilterPair to expose both stage1 and stage2 FilterOutput structs. Phase 3 can then select which taps to use without modifying the Phase 2 classes.

3. **Coefficient update frequency during parameter smoothing**
   - What we know: The SVF coefficients (g, k, a1, a2, a3) involve a `tan()` call which is relatively expensive. During smoothing, the frequency changes every sample.
   - What's unclear: Whether calling `tan()` per sample during smoothing transitions (which last ~5-10ms = ~220-440 samples) causes measurable CPU load.
   - Recommendation: Implement the straightforward approach first (recompute coefficients every sample when smoothing). Profile. If `tan()` is a bottleneck during automation sweeps, consider: (a) reducing smoother update rate to every N samples, or (b) using a fast `tan()` approximation during smoothing only.

## Sources

### Primary (HIGH confidence)
- [Cytomic Technical Papers](https://cytomic.com/technical-papers/) - SvfLinearTrapOptimised2.pdf: complete TPT SVF equations (public domain, Andrew Simper)
- [Cytomic SVF C++ implementation (GitHub Gist)](https://gist.github.com/hollance/2891d89c57adc71d9560bcf0e1e55c4b) - Complete working C++ port of the Cytomic equations with coefficient computation, per-sample processing, and all filter types
- [Mannequins Three Sisters Technical Maps](https://github.com/whimsicalraps/Mannequins-Technical-Maps/blob/main/three-sisters/three-sisters.md) - Official hardware documentation: cascade topology, crossover/formant modes, FREQ/SPAN/QUALITY behavior
- [musicdsp.org: 1-pole LPF for smooth parameter changes](https://www.musicdsp.org/en/latest/Filters/257-1-pole-lpf-for-smooth-parameter-changes.html) - Standard exponential smoother formula with sample-rate-compensated coefficient
- [JUCE ScopedNoDenormals documentation](https://docs.juce.com/master/classScopedNoDenormals.html) - RAII denormal protection using FTZ+DAZ CPU flags

### Secondary (MEDIUM confidence)
- [The Art of VA Filter Design (Vadim Zavalishin, Native Instruments)](https://www.native-instruments.com/fileadmin/ni_media/downloads/pdf/VAFilterDesign_1.1.1.pdf) - Comprehensive textbook on TPT/zero-delay-feedback filter design; freely available
- [KVR Forum: Self-oscillating State Variable Filter](https://www.kvraudio.com/forum/viewtopic.php?t=333894) - Community discussion on tanh saturation placement for self-oscillation
- [KVR Forum: SVF filter saturation in feedback path](https://www.kvraudio.com/forum/viewtopic.php?p=7669081) - DK-method and integrator saturation approaches
- [EarLevel Engineering: Evaluating filter frequency response](https://www.earlevel.com/main/2016/12/01/evaluating-filter-frequency-response/) - Impulse response / FFT technique for measuring filter slopes
- [EarLevel Engineering: A one-pole filter](https://www.earlevel.com/main/2012/12/15/a-one-pole-filter/) - One-pole exponential smoother design rationale

### Tertiary (LOW confidence)
- [KVR Forum: State Variable Filter -24dB version?](https://www.kvraudio.com/forum/viewtopic.php?t=263202) - Community discussion on cascading SVFs for 4-pole; Q scaling approaches vary between implementations. Needs validation against hardware.

## Metadata

**Confidence breakdown:**
- Standard stack: HIGH - Cytomic SVF equations are public domain with verified C++ implementations; well-understood and widely deployed
- Architecture: HIGH - Header-only DSP in src/dsp/ with Catch2 tests is a straightforward, proven pattern; project structure follows user decisions from CONTEXT.md
- Pitfalls: HIGH - Frequency warping, saturation placement, and denormal issues are well-documented in DSP literature with clear mitigation strategies
- Cascaded Q behavior: MEDIUM - The exact Q scaling between stages depends on the hardware behavior which may need empirical tuning

**Research date:** 2026-03-04
**Valid until:** 2026-04-04 (stable domain -- DSP fundamentals don't change rapidly)
