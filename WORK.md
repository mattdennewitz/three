# Number 3 — Work Overview

A JUCE recreation of the Mannequins/Whimsical Raps Number 3 Eurorack filter module as a VST3/AU plugin for macOS.

## What It Is

Number 3 is a triple state-variable filter with two operating modes — crossover (serial chain) and formant (parallel bandpass). Three parameters control the entire instrument: FREQ sets the center frequency with V/Oct exponential mapping, SPAN spreads the LOW and HIGH bands symmetrically in octaves, and QUALITY sweeps from complementary notch (CCW) through neutral to self-oscillation (CW). An output selector taps individual bands or the sum, and configurable 2x/4x IIR oversampling improves quality at high frequencies.

## Architecture

### DSP Layer (JUCE-free, header-only)

All DSP lives in `src/dsp/` with zero JUCE dependencies. The entire signal path can be tested without a plugin host.

**SVF** (`src/dsp/SVF.h`, 84 lines) — A single 2-pole Topology-Preserving Transform state-variable filter based on the Cytomic/Andrew Simper design. Computes simultaneous lowpass, bandpass, and highpass outputs per sample. Tanh saturation at integrator states models analog OTA nonlinearity. A compensation factor of 0.008 subtracted from the damping coefficient enables stable self-oscillation at high Q (~200) — the tanh energy loss would otherwise prevent the loop gain from reaching unity.

Key math:
```
g = tan(pi * fc / fs)           // bilinear transform
k = 1/Q - 0.008                 // damping with tanh compensation
a1 = 1 / (1 + g*(g+k))          // coefficients
ic1eq = tanh(2*v1 - ic1eq)      // saturated integrator update
```

**FilterPair** (`src/dsp/FilterPair.h`, 47 lines) — Two SVFs in series. Stage1's lowpass feeds stage2 for a 24dB/oct (4-pole) cascade. Both stage outputs are exposed for flexible routing.

**ParameterSmoother** (`src/dsp/ParameterSmoother.h`, 56 lines) — Exponential one-pole smoother with configurable time constant. Uses `2*pi` decay rate so the specified milliseconds represent ~99.8% convergence. Threshold-based snap prevents float stall.

**Number3Engine** (`src/dsp/Number3Engine.h`, 220 lines) — Owns 6 SVFs (2 per band). Maps normalized 0..1 parameters to filter coefficients:

| Parameter | Mapping | Range |
|-----------|---------|-------|
| FREQ | `20 * 2^(p * 9.96578)` | 20 Hz to 20 kHz (V/Oct) |
| SPAN | `centre / 2^(p*4)` to `centre * 2^(p*4)` | 0 to 4 octaves per side |
| QUALITY CW | `Q = 0.5 * 400^(2*(q-0.5))` | Q 0.5 to ~200 |
| QUALITY CCW | `Q = 0.707`, `notchDepth = sqrt(ccwAmount)` | Butterworth to deep notch |

Two processing modes with smooth crossfade (15ms time constant):

- **Crossover** — Serial chain: input enters LOW (24dB LP cascade), residual enters CENTRE (12dB BP), residual enters HIGH (24dB HP cascade). Spectral gating: narrowing CENTRE's passband directly reduces LOW and HIGH output.
- **Formant** — Three parallel 12dB/oct bandpass filters at independent frequencies.

Notch uses the SVF mathematical identity `notch = LP + HP` — no extra computation, just output mixing controlled by `notchDepth`.

Stage[1] SVFs are kept "warm" in both modes (fed signal even when their output isn't used) so mode transitions don't produce clicks from cold filter states.

### Plugin Layer

**PluginProcessor** (`src/PluginProcessor.h/cpp`, 363 lines) — APVTS with 6 parameters (FREQ, SPAN, QUALITY, MODE, OUTPUT, OVERSAMPLE). Dual-mono processing: two independent engine instances share parameter values. Output selector uses per-channel, per-band gain smoothers (5ms crossfade) to prevent clicks. Oversampling via `juce::dsp::Oversampling` with IIR polyphase downsampling. State persistence via XML with `pluginVersion` attribute for forward compatibility. All parameter reads are lock-free via cached `std::atomic<float>*` pointers.

**PluginEditor** (`src/PluginEditor.h/cpp`, 294 lines) — 400x350 dark-themed window. Three flat-arc rotary knobs with amber value arcs bound via `SliderAttachment`. Radio button groups for MODE, OUTPUT, OVERSAMPLE using `setValueNotifyingHost` for host sync. APVTS listener with `MessageManager::callAsync` and `SafePointer` for thread-safe button state updates.

**Number3LookAndFeel** (`src/ui/Number3LookAndFeel.h`, 120 lines) — Custom `LookAndFeel_V4` subclass. Dark navy background (#1a1a2e), warm amber accent (#e8a030). Flat-arc knob rendering: grey track, amber value arc, white pointer line. Flat rounded rectangle buttons with toggle state color feedback.

**FrequencyResponseDisplay** (`src/ui/FrequencyResponseDisplay.h`, 257 lines) — Real-time frequency response using linear (non-saturated) SVF transfer function. 200 log-spaced frequency points (20Hz-20kHz), +/-24dB range. Shows LP^2/BP/HP^2 in crossover mode, three BPs in formant mode. Band colors: blue (LOW), green (CENTRE), rose (HIGH). Updates on APVTS parameter change via listener — no timer polling.

## Build System

JUCE 8.0.12 as a git submodule at `lib/JUCE/`. CMake 3.22+ with Ninja generator. C++17. Catch2 v3.7.1 fetched via `FetchContent`.

```
make          # Debug build, installs AU+VST3 to ~/Library/Audio/Plug-Ins/
make release  # Release build with LTO
make test     # Run all tests via ctest
make validate # AU validation via auval
make clean    # Remove build directory
```

`COPY_PLUGIN_AFTER_BUILD=TRUE` in CMakeLists.txt handles installation. AU requires ad-hoc code signing (handled automatically by JUCE's post-build step).

## Test Coverage

84 tests, 421,297 assertions across 5 test files:

**SVFTests.cpp** (395 lines) — 12dB/oct LP/BP/HP slopes, output identity `LP + k*BP + HP = input`, self-oscillation stability at high Q, tanh saturation bounding, reset behavior, Nyquist clamping.

**FilterPairTests.cpp** (418 lines) — 24dB/oct LP cascade verification (steeper than single SVF), cascaded self-oscillation stability, denormal safety with FTZ/DAZ fixture.

**Number3EngineTests.cpp** (923 lines) — Crossover mode slopes (24dB LP, 12dB BP, 24dB HP), formant mode parallel BP, FREQ V/Oct tracking, SPAN symmetry, QUALITY dual-behavior, mode crossfade smoothness, notch via SVF identity, self-oscillation, parameter extremes (no NaN/inf/silence/explosion).

**ParameterSmootherTests.cpp** (233 lines) — Convergence timing, sample rate scaling, `isSmoothing()` state, threshold-based snap.

**PluginTests.cpp** (1057 lines) — APVTS parameter existence/defaults/ranges, stereo bus layout, processBlock non-zero output, parameter changes audible, output selector routing, output crossfade (no clicks), dual mono independence, sample rate consistency (44.1k-192k), state round-trip with version tracking, forward compatibility, oversampling frequency consistency, latency reporting, restored state affecting DSP.

## Commit History

40 commits across 5 phases, following conventional commits. Each phase follows TDD: failing tests committed first, then implementation, then documentation. Notable commits:

| Commit | What |
|--------|------|
| `e7901dc` | JUCE submodule + plugin shell |
| `b55329b` | Makefile with all build targets |
| `ba28383` | TPT SVF with tanh saturation |
| `11a1bd0` | FilterPair cascaded 24dB/oct |
| `0ae36ed` | Number3Engine crossover mode |
| `974328d` | Formant mode, notch, mode crossfade |
| `0482981` | APVTS, processBlock, output selector |
| `5b77eef` | Versioned state persistence |
| `74e79f7` | IIR polyphase oversampling |
| `6768be8` | Custom editor with knobs, buttons, frequency response |

## File Inventory

```
src/
  PluginProcessor.h          66 lines    AudioProcessor, APVTS, oversampling
  PluginProcessor.cpp       297 lines    processBlock, state, parameter layout
  PluginEditor.h             47 lines    Editor class declaration
  PluginEditor.cpp          247 lines    Knobs, buttons, layout
  dsp/
    SVF.h                    84 lines    TPT state-variable filter
    FilterPair.h             47 lines    Cascaded 2x SVF
    Number3Engine.h    220 lines    3-band filter engine
    ParameterSmoother.h      56 lines    Exponential one-pole smoother
  ui/
    Number3LookAndFeel.h  120 lines  Custom knob/button rendering
    FrequencyResponseDisplay.h 257 lines  Real-time magnitude curves

test/
  PluginTests.cpp          1057 lines    Integration tests
  dsp/
    SVFTests.cpp             395 lines    SVF math + stability
    FilterPairTests.cpp      418 lines    Cascade + denormals
    Number3EngineTests.cpp 923 lines Full topology
    ParameterSmootherTests.cpp  233 lines Convergence

CMakeLists.txt               84 lines    JUCE 8 + Catch2 build
Makefile                      63 lines    Developer convenience targets
```

Source: 1,441 lines. Tests: 3,026 lines. Build: 147 lines. Total: 4,614 lines.

## Key Design Decisions

**Custom SVF over JUCE's StateVariableTPTFilter** — JUCE's filter outputs only one type (LP or BP or HP) at a time. Number 3 needs simultaneous access to all three for mode routing. The custom implementation is 25 lines of core math.

**Tanh saturation with compensation** — `k = 1/Q - 0.008` creates a slightly negative damping at high Q, enabling a limit cycle bounded by tanh. This matches the analog module's self-oscillation behavior where OTA integrator gain overshoot pushes loop gain past unity.

**Butterworth Q for CCW** — Fixed Q=0.707 in the notch region avoids phaser-like artifacts that would occur with a swept Q.

**Notch via SVF identity** — `notch = LP + HP` is a mathematical identity of the SVF transfer function. No extra computation needed — just selective output mixing.

**Header-only DSP** — All DSP classes are header-only with no JUCE dependencies. This makes them trivially testable and portable.

**Stage warming** — Both SVF stages in each FilterPair are always fed signal, even when only one stage's output is used. This prevents clicks during mode transitions from cold filter states.

**5ms output crossfade** — Separate `ParameterSmoother` instances per channel per band tap prevent clicks when switching the output selector, even mid-note.

**Linear frequency response display** — Uses the analytical SVF transfer function without tanh saturation for the display. The nonlinear saturation is signal-dependent and can't be shown on a static frequency response plot.

**`DONT_SET_USING_JUCE_NAMESPACE=1`** — Explicit `juce::` prefix throughout. Avoids namespace pollution and makes JUCE dependencies visible at every call site.
