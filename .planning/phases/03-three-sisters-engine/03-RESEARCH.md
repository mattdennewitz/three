# Phase 3: Three Sisters Engine - Research

**Researched:** 2026-03-04
**Domain:** Multi-band filter engine with mode switching, parameter mapping, and notch behavior
**Confidence:** HIGH

## Summary

Phase 3 builds the `ThreeSistersEngine` -- a three-band filter processor that composes three `FilterPair` instances with two modes (crossover and formant), three macro parameters (FREQ, SPAN, QUALITY), and click-free mode switching. The existing `SVF`, `FilterPair`, and `ParameterSmoother` classes from Phase 2 provide all the building blocks; Phase 3 is primarily a routing and parameter-mapping layer on top of them.

The central technical challenge is the **multimode output mixing** approach for QUALITY's bipolar behavior. The Cytomic SVF architecture already supports computing any filter response (LP, BP, HP, notch, allpass) as a linear combination of the same internal state variables `v1` and `v2` via three mix coefficients `m0, m1, m2`. This means the QUALITY CCW notch behavior does NOT require a separate allpass filter or subtraction network -- it can be achieved by smoothly interpolating the output mix coefficients from the standard response toward the notch response (`m0=1, m1=-k, m2=0`). This approach is computationally efficient, click-free by nature (coefficient smoothing), and consistent with how the hardware Three Sisters implements its complementary mixing.

The second key insight from the official Whimsical Raps technical documentation is the **CENTRE band derivation** in crossover mode: CENTRE is NOT a simple bandpass. In the hardware, CENTRE's first SVF uses a highpass at LOW's cutoff frequency, and the second SVF uses a lowpass at HIGH's cutoff frequency. This creates a variable-width bandpass whose width is controlled by SPAN. The serial chain decision from CONTEXT.md (Input -> LOW -> residual -> CENTRE -> residual -> HIGH) is a simplification that will produce characteristic coloration. Both approaches are valid for the "inspired by" design philosophy.

**Primary recommendation:** Implement `ThreeSistersEngine` as a header-only class in `src/dsp/` composing three `FilterPair` instances, with per-band output mixing via `m0/m1/m2` coefficients for QUALITY's bipolar behavior, `ParameterSmoother` for all parameters including mode crossfade, and two distinct routing functions (crossover serial chain vs. formant parallel).

<user_constraints>

## User Constraints (from CONTEXT.md)

### Locked Decisions
- "Inspired by" Three Sisters -- use as starting point, optimize for plugin context
- Clean digital approach -- no analog artifact modeling (drift, noise, component variation)
- The tanh saturation already in the SVF provides sufficient warmth and character
- Serial filter chain in crossover mode: Input -> LOW -> residual -> CENTRE -> residual -> HIGH
- Coloration at crossover points is acceptable -- this is a creative filter, not a transparent crossover
- Bands do NOT need to sum to flat/unity
- Formant mode: fully independent parallel bandpass filters (no inter-band coupling)
- Three parallel 12dB/oct bandpass filters at independent frequencies
- FREQ range: 20Hz -- 20kHz, true V/Oct exponential mapping
- SPAN active in both modes, pushes LOW and HIGH in opposite directions around FREQ
- Zero SPAN = all three bands converge to FREQ
- QUALITY bipolar: center = neutral, CW = resonance up to self-oscillation, CCW = notch/complementary
- Single continuous knob (not unipolar + mode toggle)
- Per-band notch at each filter band's own cutoff frequency
- Deep notch at max CCW (-20dB or deeper)
- Exponential curve for notch: subtle near center, dramatic toward max CCW

### Claude's Discretion
- SPAN mapping curve and range (how far LOW/HIGH spread at max SPAN)
- Notch implementation approach (allpass subtraction vs phase cancellation vs other)
- CENTRE band derivation in crossover mode (residual vs explicit bandpass)
- Mode crossfade duration and curve shape
- Exact spacing and typography in any output formatting

### Deferred Ideas (OUT OF SCOPE)
None -- discussion stayed within phase scope

</user_constraints>

<phase_requirements>

## Phase Requirements

| ID | Description | Research Support |
|----|-------------|-----------------|
| DSP-03 | Crossover mode -- LOW as 24dB/oct LP, HIGH as 24dB/oct HP, CENTRE as bandpass | Serial chain routing: stage1->stage2 LP cascade for LOW, HP cascade for HIGH, residual-based CENTRE derivation. FilterPair already supports LP cascade; HP cascade uses stage1.hp -> stage2.hp routing. |
| DSP-04 | Formant mode -- all three filters operate as 12dB/oct bandpass | Parallel routing: each FilterPair processes input independently, output = stage1.bp (single SVF bandpass = 12dB/oct). Independent frequency per band via FREQ +/- SPAN. |
| DSP-05 | Click-free crossfade when switching between crossover and formant modes | Equal-power crossfade using ParameterSmoother on a 0-1 blend parameter. Process BOTH topologies simultaneously during transition, mix outputs. 10-20ms crossfade duration. |
| DSP-06 | FREQ knob shifts all three cutoffs in parallel with V/Oct mapping | Exponential mapping: `freq = 20 * 2^(param * NUM_OCTAVES)` where NUM_OCTAVES = ~10 (20Hz to 20kHz). ParameterSmoother on the FREQ parameter before exponentiation. |
| DSP-07 | SPAN pushes LOW and HIGH cutoffs in opposite directions around FREQ | LOW_freq = FREQ / 2^SPAN, HIGH_freq = FREQ * 2^SPAN. Symmetrical in log-frequency space. CENTRE stays at FREQ. Range: 0 to ~4 octaves at max SPAN. |
| DSP-08 | QUALITY CW -- resonance from zero up to self-oscillation | Map QUALITY 0.5..1.0 to Q range 0.5..200. Exponential curve: `Q = 0.5 * pow(400, (quality - 0.5) * 2)`. Existing SVF self-oscillation (tanh compensation) handles the rest. |
| DSP-09 | QUALITY CCW -- complementary/notch filter behavior | Multimode output mixing: interpolate `m0, m1, m2` coefficients from bandpass/LP/HP toward notch response as QUALITY goes from 0.5 toward 0. Notch mix: `m0=1, m1=-k, m2=0`. Exponential depth curve for dramatic deepening at extremes. |
| DSP-14 | Stable output at all parameter extremes -- no NaN, inf, silence, or explosion | SVF already clamps freq to [20Hz, 0.49*fs] and Q to [0.5, inf). Engine must ensure SPAN doesn't push frequencies outside SVF safe range. Brute-force parameter sweep tests at all corners. |

</phase_requirements>

## Standard Stack

### Core
| Component | Source | Purpose | Why Standard |
|-----------|--------|---------|--------------|
| `SVF` | src/dsp/SVF.h | 2-pole TPT filter with tanh saturation | Already built and tested in Phase 2 |
| `FilterPair` | src/dsp/FilterPair.h | 2x cascaded SVF for 4-pole response | Already built and tested in Phase 2 |
| `ParameterSmoother` | src/dsp/ParameterSmoother.h | Exponential one-pole parameter smoothing | Already built and tested in Phase 2 |
| Catch2 v3.7.1 | FetchContent | Unit test framework | Already configured in CMakeLists.txt |

### Supporting
| Component | Purpose | When to Use |
|-----------|---------|-------------|
| `FilterOutput` struct | {lp, bp, hp} triple | Already used by SVF -- three-output pattern |
| `FilterPairOutput` struct | {stage1, stage2} pair | Access individual stage outputs for routing |
| `ScopedFtzDaz` test fixture | FTZ/DAZ RAII for denormal testing | Already in FilterPairTests.cpp -- reuse in engine tests |

### Alternatives Considered
| Instead of | Could Use | Tradeoff |
|------------|-----------|----------|
| Multimode m0/m1/m2 mixing for notch | Separate allpass filter (input - 2*BP) | Allpass subtraction requires additional signal path; m0/m1/m2 mixing is zero-cost since it reuses existing SVF state |
| ParameterSmoother for mode crossfade | Dedicated crossfade ramp generator | Smoother is simpler and already proven; a ramp would need new code for no benefit |
| Residual-based CENTRE in crossover | Explicit dual-frequency bandpass (HP at fLow -> LP at fHigh) | Explicit BP is closer to hardware but contradicts the locked serial-chain decision; residual approach gives characteristic Three Sisters coloration |

## Architecture Patterns

### Recommended Project Structure
```
src/dsp/
├── SVF.h                    # [exists] 2-pole TPT SVF
├── FilterPair.h             # [exists] 2x cascaded SVF
├── ParameterSmoother.h      # [exists] Exponential smoother
└── ThreeSistersEngine.h     # [NEW] Three-band engine

test/dsp/
├── SVFTests.cpp             # [exists]
├── FilterPairTests.cpp      # [exists]
├── ParameterSmootherTests.cpp # [exists]
└── ThreeSistersEngineTests.cpp # [NEW]
```

### Pattern 1: FilterPair Needs Flexible Routing
**What:** The current `FilterPair::process()` hardcodes LP cascade (stage1.lp -> stage2). Phase 3 needs HP cascade (stage1.hp -> stage2) and BP tap (stage1.bp only).
**When to use:** Any time a FilterPair must operate in a mode other than 24dB/oct LP.
**Approach:** Either (a) add routing modes to FilterPair, (b) expose stage SVFs publicly for direct access, or (c) build the engine using raw SVF pairs instead of FilterPair. Option (b) is simplest -- add `SVF& getStage1()` / `SVF& getStage2()` accessors, or make stages public. The engine then calls `stage1.process()` and `stage2.process()` with explicit routing per mode.

**Recommendation:** Modify `FilterPair` to accept a routing enum or expose stages, since `FilterPairOutput` already exposes both stage outputs but the inter-stage routing is fixed. The cleanest approach: add a `processWithRouting(float input, RoutingMode mode)` method or simply use raw SVF pairs in the engine.

### Pattern 2: Multimode Output Mixing (m0/m1/m2)
**What:** The Cytomic SVF computes `output = m0*v0 + m1*v1 + m2*v2` where different coefficient sets produce different filter types.
**When to use:** For QUALITY CCW notch behavior and any future morphing.

Known coefficient sets (from Cytomic/Andrew Simper):
```
Lowpass:  m0=0,  m1=0,   m2=1
Bandpass: m0=0,  m1=1,   m2=0     (note: this is v1, the "unit bandpass")
Highpass: m0=1,  m1=-k,  m2=-1
Notch:    m0=1,  m1=-k,  m2=0     (= HP + LP = input - k*BP)
Allpass:  m0=1,  m1=-2k, m2=0     (= input - 2*k*BP)
```

**Implementation note:** The current SVF returns `{lp=v2, bp=v1, hp=v0-k*v1-v2}` but does NOT expose v0 (the input sample) or the internal k coefficient. To support multimode mixing, the engine needs either:
- (a) SVF exposes `getK()` and the caller computes `notch = lp + hp` (since notch = LP + HP for the SVF identity), or
- (b) SVF gains a `processMultimode(float input, float m0, float m1, float m2)` method, or
- (c) The engine computes notch from the existing outputs: `notch = out.lp + out.hp` (mathematically equivalent to `m0=1, m1=-k, m2=0` when applied post-hoc).

**Recommendation:** Option (c) is simplest and requires NO SVF changes. For the Cytomic SVF, `lp + hp = v2 + (v0 - k*v1 - v2) = v0 - k*v1`, which IS the notch response. The engine interpolates: `output = lerp(normalOutput, notchOutput, notchDepth)`.

### Pattern 3: Per-Sample Dual-Path Processing for Mode Crossfade
**What:** During mode transitions, process input through BOTH crossover and formant topologies, then crossfade outputs.
**When to use:** Whenever the mode switch is not fully settled.
**Why necessary:** Filter states diverge between modes. Simply switching coefficients causes discontinuities. Running both and crossfading ensures each filter path has settled state.

```cpp
// Pseudocode for mode crossfade
float blend = modeSmoother.next();  // 0 = crossover, 1 = formant
auto crossoverOut = processCrossover(input);
auto formantOut = processFormant(input);
output = crossoverOut * (1 - blend) + formantOut * blend;
```

**Optimization:** When blend == 0.0 or 1.0 (no transition), skip the inactive path entirely. The ParameterSmoother's `isSmoothing()` method enables this check.

### Pattern 4: V/Oct Exponential Frequency Mapping
**What:** FREQ parameter maps linearly (0..1) to logarithmic frequency (20Hz..20kHz).
**Formula:** `freqHz = 20.0f * std::pow(2.0f, param * NUM_OCTAVES)` where `NUM_OCTAVES = log2(20000/20) = ~9.97`.
**Why V/Oct:** Each unit of parameter change = one octave of frequency change, matching musical perception. A knob turn at 100Hz sweeps the same musical interval as at 5kHz.

### Anti-Patterns to Avoid
- **Linear frequency mapping:** Equal Hz increments produce unmusical behavior (tiny bass range, huge treble range). Always use exponential/V/Oct.
- **Smoothing after exponentiation:** Smooth the linear parameter BEFORE applying `pow(2, x)`, not after. Smoothing exponential values produces asymmetric ramps.
- **Recomputing filter coefficients only on parameter change:** The SVF's `setFrequency()` recomputes `g` via `tan()`. Call it every sample during smoothing, but skip when parameters are settled (use `isSmoothing()` guard).
- **Single-path mode switch:** Never instantaneously swap routing without crossfade. Even a 1-sample discontinuity produces audible clicks.
- **Shared FilterPair between modes:** Each mode needs its OWN filter state. If crossover and formant share FilterPair instances, one mode's state corrupts the other during transitions. Use 6 FilterPairs (3 per mode) OR 3 FilterPairs with dual-path processing that maintains separate SVF states.

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| Parameter smoothing | Custom interpolation | `ParameterSmoother` | Edge cases (convergence threshold, snap-to-target) already solved |
| Denormal protection | Manual epsilon addition | `ScopedFtzDaz` / FTZ hardware flag | Platform-specific; already handled |
| Self-oscillation limiting | Manual amplitude capping | SVF's tanh saturation | Feedback path saturation is self-limiting by design |
| Notch filter | Separate allpass subtraction path | `out.lp + out.hp` from existing SVF | Mathematical identity of the Cytomic SVF; zero additional computation |
| Frequency clamping | Manual bounds per use site | SVF's built-in `std::max(20, std::min(freq, fs*0.49))` | Already handles Nyquist and sub-audio clamping |

**Key insight:** The entire notch behavior (DSP-09) can be achieved with ZERO new DSP primitives. The SVF already computes LP, BP, and HP simultaneously. Notch = LP + HP. The only new work is the interpolation between the normal output and the notch output, controlled by QUALITY CCW.

## Common Pitfalls

### Pitfall 1: Filter State Corruption During Mode Switch
**What goes wrong:** Switching from crossover to formant mode changes which SVF outputs are used and how filters are chained. If filters carry state from one topology into another, the first few samples produce garbage.
**Why it happens:** In crossover mode, stage2 sees stage1.lp as input. In formant mode, stage2 sees a completely different signal. The stored `ic1eq/ic2eq` in stage2 are "tuned" to the wrong input.
**How to avoid:** Run both topologies during crossfade so each has continuous, coherent state. After crossfade completes, the now-inactive topology will naturally decay. On next activation, it starts from silence (or reset it explicitly).
**Warning signs:** Clicks, pops, or brief tonal artifacts when toggling mode switch.

### Pitfall 2: SPAN Pushing Frequencies Past Nyquist or Below 20Hz
**What goes wrong:** At extreme SPAN with high FREQ, `FREQ * 2^SPAN` exceeds Nyquist. At extreme SPAN with low FREQ, `FREQ / 2^SPAN` drops below the SVF's 20Hz floor.
**Why it happens:** Exponential SPAN spreading can produce very large frequency ratios.
**How to avoid:** The SVF already clamps internally to [20Hz, 0.49*fs], but rely on this defensively -- also clamp at the engine level before calling `setFrequency()` to avoid wasting CPU on `tan()` of extreme values.
**Warning signs:** Filter response stops changing at extremes (clamped), or sounds "stuck" at the boundary.

### Pitfall 3: Exponential Parameter Smoothing in Wrong Domain
**What goes wrong:** Smoothing frequency in Hz (linear domain) produces perceptually asymmetric sweeps -- fast at high frequencies, slow at low frequencies.
**Why it happens:** A 1000Hz step from 100->1100 Hz is 3+ octaves, but 1000->2000 Hz is only 1 octave. Linear smoothing treats both equally.
**How to avoid:** Smooth the FREQ parameter in its **linear 0..1 domain** (which maps to log-frequency via V/Oct), then apply the exponential conversion. This produces perceptually uniform sweeps.
**Warning signs:** Frequency sweeps sound "faster" at high frequencies than low ones.

### Pitfall 4: Notch Depth Causing Phase Cancellation Artifacts
**What goes wrong:** Deep notches at high Q produce narrow, sharp phase inversions that interact with adjacent frequencies and create "ringing" or "phaser-like" sweep artifacts.
**Why it happens:** A notch is a sharp magnitude dip paired with rapid phase rotation. When Q is high AND notch is deep, the transition band is extremely narrow.
**How to avoid:** Tie notch depth to QUALITY independently of resonance. CCW QUALITY should increase notch depth but keep Q moderate (the requirement says CCW = notch, not CCW = high-Q notch). Use exponential curve so the deep notch region is only at the extreme.
**Warning signs:** Sweeping QUALITY CCW produces "swooshy" phaser effects instead of clean notch deepening.

### Pitfall 5: Dual-Path Processing Doubles CPU During Transitions
**What goes wrong:** Processing both crossover and formant paths simultaneously doubles the filter computation.
**Why it happens:** Each path uses 3 FilterPairs (6 SVFs total), so dual-path = 12 SVFs.
**How to avoid:** Only process both paths when `modeSmoother.isSmoothing()` returns true. When settled, skip the inactive path entirely. Typical mode switches are rare events -- the CPU spike is brief (~10ms) and acceptable.
**Warning signs:** Sustained high CPU when mode knob is not being touched (indicates smoother never converges -- check threshold).

### Pitfall 6: Self-Oscillation Behavior Changing Between Modes
**What goes wrong:** Self-oscillating filters (QUALITY CW extreme) produce different amplitudes or frequencies when switching between crossover and formant modes, causing audible glitches.
**Why it happens:** In crossover mode, the serial chain feeds one filter's output into the next, creating coupled resonance. In formant mode, filters are independent. The same Q setting produces different effective resonance.
**How to avoid:** Accept this as a feature, not a bug -- the character difference between modes IS the point. Ensure the crossfade handles it gracefully (equal-power or similar energy-preserving curve).
**Warning signs:** Mode switch during self-oscillation causes amplitude spikes or drops.

## Code Examples

### ThreeSistersEngine Class Skeleton
```cpp
// Source: Project patterns from SVF.h, FilterPair.h
#pragma once
#include "SVF.h"
#include "ParameterSmoother.h"
#include <cmath>
#include <algorithm>

namespace dsp {

struct EngineOutput {
    float low = 0.0f;
    float centre = 0.0f;
    float high = 0.0f;
    float all = 0.0f;   // sum of all three
};

class ThreeSistersEngine {
public:
    void prepare(float sampleRate) {
        fs = sampleRate;
        // Prepare 6 SVFs (2 per band)
        for (auto& svf : lowSvf)  svf.prepare(sampleRate);
        for (auto& svf : centreSvf) svf.prepare(sampleRate);
        for (auto& svf : highSvf) svf.prepare(sampleRate);
        // Prepare smoothers
        freqSmoother.prepare(7.0f, sampleRate);  // ~7ms
        spanSmoother.prepare(7.0f, sampleRate);
        qualitySmoother.prepare(7.0f, sampleRate);
        modeSmoother.prepare(15.0f, sampleRate);  // ~15ms for mode crossfade
    }

    void setFreq(float normalised01) { freqSmoother.setTarget(normalised01); }
    void setSpan(float normalised01) { spanSmoother.setTarget(normalised01); }
    void setQuality(float bipolarNeg1to1) { qualitySmoother.setTarget(bipolarNeg1to1); }
    void setMode(float mode01) { modeSmoother.setTarget(mode01); }  // 0=crossover, 1=formant

    EngineOutput process(float input) {
        // 1. Smooth parameters
        float freq01 = freqSmoother.next();
        float span01 = spanSmoother.next();
        float quality = qualitySmoother.next();
        float modeBlend = modeSmoother.next();

        // 2. Compute per-band frequencies from FREQ + SPAN
        float centreHz = 20.0f * std::pow(2.0f, freq01 * 9.97f);
        float spanOctaves = span01 * 4.0f;  // max 4 octaves spread
        float lowHz = centreHz / std::pow(2.0f, spanOctaves);
        float highHz = centreHz * std::pow(2.0f, spanOctaves);

        // 3. Compute Q and notch depth from QUALITY
        float q, notchDepth;
        if (quality >= 0.0f) {
            q = 0.5f * std::pow(400.0f, quality);  // 0->0.5, 1->200
            notchDepth = 0.0f;
        } else {
            q = 0.707f;  // neutral Q during notch
            notchDepth = std::pow(std::abs(quality), 0.5f);  // exponential curve
        }

        // 4. Update filter coefficients
        // ... setFrequency/setResonance on all SVFs ...

        // 5. Process both paths if transitioning, else active path only
        EngineOutput out;
        if (modeBlend < 1e-5f) {
            out = processCrossover(input, notchDepth);
        } else if (modeBlend > 1.0f - 1e-5f) {
            out = processFormant(input, notchDepth);
        } else {
            auto co = processCrossover(input, notchDepth);
            auto fm = processFormant(input, notchDepth);
            float a = 1.0f - modeBlend;
            float b = modeBlend;
            out.low    = co.low * a    + fm.low * b;
            out.centre = co.centre * a + fm.centre * b;
            out.high   = co.high * a   + fm.high * b;
        }
        out.all = out.low + out.centre + out.high;
        return out;
    }

private:
    SVF lowSvf[2], centreSvf[2], highSvf[2];
    ParameterSmoother freqSmoother, spanSmoother, qualitySmoother, modeSmoother;
    float fs = 44100.0f;
    // ... processCrossover(), processFormant(), applyNotch() ...
};

} // namespace dsp
```

### V/Oct Frequency Mapping
```cpp
// Source: Standard V/Oct convention (1V = 1 octave)
// Maps a 0..1 parameter to 20Hz..20kHz exponentially
inline float paramToFreqHz(float param01) {
    constexpr float minFreq = 20.0f;
    constexpr float numOctaves = 9.96578f;  // log2(20000/20)
    return minFreq * std::pow(2.0f, param01 * numOctaves);
}
```

### SPAN Frequency Spreading
```cpp
// Source: Three Sisters hardware behavior (Whimsical Raps technical map)
// CF_LOW = FREQ / 2^SPAN, CF_HIGH = FREQ * 2^SPAN
inline void computeBandFrequencies(float centreHz, float spanOctaves,
                                     float& lowHz, float& highHz) {
    float spreadFactor = std::pow(2.0f, spanOctaves);
    lowHz = centreHz / spreadFactor;
    highHz = centreHz * spreadFactor;
    // CENTRE stays at centreHz
}
```

### Notch from Existing SVF Outputs
```cpp
// Source: Cytomic SVF identity -- notch = LP + HP
// No new DSP primitive needed; just mix existing outputs
inline float applyNotch(const FilterOutput& out, float normalOutput, float notchDepth) {
    float notchOutput = out.lp + out.hp;  // = v0 - k*v1 = notch response
    return normalOutput + notchDepth * (notchOutput - normalOutput);
    // notchDepth 0 = pure normal, 1 = pure notch
}
```

### Crossover Mode Serial Chain
```cpp
// Source: CONTEXT.md locked decision -- serial chain routing
// Input -> LOW(LP cascade) -> residual -> CENTRE(BP) -> residual -> HIGH(HP cascade)
EngineOutput processCrossover(float input, float notchDepth) {
    // LOW: 24dB/oct lowpass (stage1.lp -> stage2, take stage2.lp)
    auto low1 = lowSvf[0].process(input);
    auto low2 = lowSvf[1].process(low1.lp);
    float lowOut = low2.lp;

    // Residual after LOW: what the lowpass rejected
    float residualAfterLow = input - lowOut;  // or use low1.hp

    // CENTRE: bandpass from residual
    auto cen1 = centreSvf[0].process(residualAfterLow);
    float centreOut = cen1.bp;  // 12dB/oct BP from single SVF stage

    // Residual after CENTRE
    float residualAfterCentre = residualAfterLow - centreOut;

    // HIGH: 24dB/oct highpass (stage1.hp -> stage2, take stage2.hp)
    auto high1 = highSvf[0].process(residualAfterCentre);
    auto high2 = highSvf[1].process(high1.hp);
    float highOut = high2.hp;

    // Apply notch if QUALITY CCW
    if (notchDepth > 0.0f) {
        lowOut = applyNotch(low2, lowOut, notchDepth);
        // ... similar for centre and high
    }

    return { lowOut, centreOut, highOut };
}
```

### Formant Mode Parallel Processing
```cpp
// Source: CONTEXT.md -- three parallel 12dB/oct bandpass filters
EngineOutput processFormant(float input, float notchDepth) {
    // Each band: single SVF bandpass at its own frequency
    auto low1 = lowSvf[0].process(input);
    float lowOut = low1.bp;  // 12dB/oct bandpass

    auto cen1 = centreSvf[0].process(input);
    float centreOut = cen1.bp;

    auto high1 = highSvf[0].process(input);
    float highOut = high1.bp;

    return { lowOut, centreOut, highOut };
}
```

## State of the Art

| Old Approach | Current Approach | When Changed | Impact |
|--------------|------------------|--------------|--------|
| Biquad coefficients for filter types | Cytomic TPT SVF with simultaneous multi-output | ~2012 (Simper papers) | Zero-cost multimode: LP/BP/HP/notch/allpass from same state |
| Filter mode switch via coefficient swap | Dual-path crossfade during transition | Industry standard | Click-free mode switching without filter state corruption |
| Linear frequency smoothing | Smooth in log/parameter domain, convert after | Industry standard | Perceptually uniform sweeps across entire frequency range |
| Separate allpass filter for notch | LP + HP summation (SVF identity) | Inherent to SVF design | Notch with zero additional computation |

**Deprecated/outdated:**
- Direct Form biquad for real-time parameter modulation: numerically unstable during fast coefficient changes. TPT/SVF is unconditionally stable.
- Chamberlin SVF: tuning drift at high frequencies due to forward Euler integration. Cytomic/TPT uses trapezoidal integration, accurate to Nyquist.

## Open Questions

1. **CENTRE derivation in crossover serial chain**
   - What we know: The locked decision says serial chain (Input -> LOW -> residual -> CENTRE -> residual -> HIGH). The hardware Three Sisters uses a different approach (HP at fLow -> LP at fHigh for a true crossover bandpass).
   - What's unclear: Whether "residual" means `input - lowOut` (subtraction) or `low1.hp` (the HP output of the first LOW SVF stage). Both are valid but produce different spectral character.
   - Recommendation: Use `low1.hp` (the HP output of LOW's first stage) as the CENTRE input for crossover mode -- it's the natural residual from the SVF and avoids a subtraction operation. The planner should make this a testable decision.

2. **FilterPair modification vs. raw SVF pairs**
   - What we know: FilterPair currently hardcodes LP cascade routing. Phase 3 needs LP cascade (LOW in crossover), HP cascade (HIGH in crossover), and BP tap (formant mode).
   - What's unclear: Whether to modify FilterPair (add routing modes) or bypass it and use raw SVF pairs in the engine.
   - Recommendation: Use raw SVF pairs directly in the engine. FilterPair is a convenience wrapper; the engine needs fine-grained control over inter-stage routing that varies per mode. Attempting to generalize FilterPair adds complexity to a simple class. The engine simply holds `SVF lowSvf[2], centreSvf[2], highSvf[2]` -- six SVFs total.

3. **Dual filter state for mode crossfade**
   - What we know: During crossfade, both topologies must process simultaneously. This means each SVF's state is "owned" by one topology.
   - What's unclear: Whether to use 6 SVFs (shared between modes, routing changes) or 12 SVFs (6 per mode, independent state).
   - Recommendation: Start with 6 SVFs. During crossfade, process the input through BOTH routing topologies using the SAME SVFs. Since both modes use the same frequencies and Q (just different output taps and routing), sharing state is acceptable -- the SVF state represents the filter memory, and the routing merely selects which output to use. The discontinuity is in the OUTPUT selection, not the filter state. Test this empirically; if clicks persist, escalate to 12 SVFs.

4. **QUALITY CCW: notch depth vs. Q interaction**
   - What we know: CCW should produce notch behavior with exponential depth curve. The hardware mixes complementary (inverted) outputs back in.
   - What's unclear: What Q value to use during notch mode. High Q = narrow notch (precise), Low Q = wide notch (more audible effect).
   - Recommendation: Keep Q at Butterworth (0.707) during CCW range. The notch depth alone controls the effect intensity. This avoids the "phaser" artifacts from high-Q notches and keeps the CCW half feeling distinct from the CW half.

## Sources

### Primary (HIGH confidence)
- [Whimsical Raps Three Sisters Technical Map (web)](https://github.com/whimsicalraps/Mannequins-Technical-Maps/blob/main/three-sisters/three-sisters-web.md) -- official hardware topology, mode routing, FREQ/SPAN/QUALITY behavior
- [Whimsical Raps Three Sisters Technical Map (detailed)](https://github.com/whimsicalraps/Mannequins-Technical-Maps/blob/main/three-sisters/three-sisters.md) -- crossover vs formant SVF cascade configurations
- [Cytomic Technical Papers](https://cytomic.com/technical-papers/) -- SvfLinearTrapOptimised2.pdf (the basis of the project's SVF implementation)
- [Cytomic SVF C++ implementation (GitHub Gist)](https://gist.github.com/hollance/2891d89c57adc71d9560bcf0e1e55c4b) -- multimode m0/m1/m2 coefficient sets for all filter types
- Existing codebase: `src/dsp/SVF.h`, `src/dsp/FilterPair.h`, `src/dsp/ParameterSmoother.h`

### Secondary (MEDIUM confidence)
- [Electric Druid: Multimode Filters Part 2 -- Pole-Mixing](https://electricdruid.net/multimode-filters-part-2-pole-mixing-filters/) -- pole mixing coefficients, morphing between filter types
- [KVR Forum: SVF filter (Cytomic) puzzle](https://www.kvraudio.com/forum/viewtopic.php?t=487826) -- allpass/notch derivation from SVF outputs, community verification
- [KVR Forum: Equal power crossfading](https://www.kvraudio.com/forum/viewtopic.php?t=347151) -- sin/cos crossfade formulas, energy preservation

### Tertiary (LOW confidence)
- [Signalsmith Audio: Cheap energy-preserving crossfade](https://signalsmith-audio.co.uk/writing/2021/cheap-energy-crossfade/) -- alternative crossfade curves (not yet verified against project needs)

## Metadata

**Confidence breakdown:**
- Standard stack: HIGH -- all building blocks exist and are tested in the codebase
- Architecture: HIGH -- routing patterns directly verified against official Three Sisters technical maps
- Pitfalls: HIGH -- based on well-known DSP engineering principles and SVF mathematical identities
- Notch implementation: HIGH -- notch = LP + HP is a mathematical identity of the SVF, verified across multiple sources
- Mode crossfade: MEDIUM -- 6-SVF shared state approach needs empirical validation; may need 12-SVF fallback

**Research date:** 2026-03-04
**Valid until:** 2026-04-04 (stable domain -- DSP fundamentals don't change)
