# Roadmap: Three Sisters Plugin

## Overview

This roadmap takes the Three Sisters plugin from zero to a working VST3/AU filter plugin in Ableton Live. The build order is bottom-up by dependency: toolchain first (so every subsequent phase has a testable host environment), then the DSP core (JUCE-free, unit-testable), then the three-band engine (the creative heart of Three Sisters), then JUCE processor integration (wiring DSP into the plugin lifecycle), and finally UI and oversampling (display and quality polish). Each phase delivers something independently verifiable before the next begins.

## Phases

**Phase Numbering:**
- Integer phases (1, 2, 3): Planned milestone work
- Decimal phases (2.1, 2.2): Urgent insertions (marked with INSERTED)

Decimal phases appear between their surrounding integers in numeric order.

- [x] **Phase 1: Build System and Plugin Shell** - Makefile/CMake/JUCE toolchain producing a silent pass-through plugin that loads in Ableton
- [x] **Phase 2: Core DSP -- SVF and Filter Pair** - TPT state-variable filter with self-oscillation, cascaded pair, saturation, and parameter smoothing
- [x] **Phase 3: Three Sisters Engine** - Three-band routing with crossover/formant modes, FREQ/SPAN/QUALITY mappings, and mode switching
- [x] **Phase 4: JUCE Processor Integration** - AudioProcessor with APVTS parameters, state save/restore, output selector, and multi-sample-rate correctness
- [x] **Phase 5: UI and Oversampling** - Minimal editor with knobs and controls, plus configurable oversampling

## Phase Details

### Phase 1: Build System and Plugin Shell
**Goal**: A working build toolchain that produces a plugin Ableton can load -- proving the entire compile/bundle/sign/install pipeline before any DSP complexity enters the picture
**Depends on**: Nothing (first phase)
**Requirements**: BUILD-01, BUILD-02, BUILD-03, BUILD-04, BUILD-05, INT-01, INT-02
**Success Criteria** (what must be TRUE):
  1. Running `make` in the project root builds the plugin from scratch with no manual steps (no IDE, no Projucer, no manual CMake invocation)
  2. The built VST3 plugin appears in Ableton Live's plugin list and can be inserted on a track without errors
  3. The built AU plugin passes `auval -a` validation
  4. Audio passes through the plugin unmodified (stereo in, stereo out, silent processing -- no gain change, no artifacts)
  5. The plugin reports zero samples latency to the host
**Plans**: 2 plans

Plans:
- [x] 01-01-PLAN.md -- Build system + plugin source (JUCE submodule, CMake, Makefile, pass-through AudioProcessor, Catch2 tests)
- [x] 01-02-PLAN.md -- Validation + Ableton verification (auval, stereo I/O, zero latency, human verify in DAW)

### Phase 2: Core DSP -- SVF and Filter Pair
**Goal**: A rock-solid TPT state-variable filter that self-oscillates cleanly, with a cascaded pair configuration for 4-pole response -- all JUCE-free and unit-testable
**Depends on**: Phase 1
**Requirements**: DSP-01, DSP-02, DSP-10, DSP-11, DSP-12, DSP-13
**Success Criteria** (what must be TRUE):
  1. A single SVF produces simultaneous lowpass, bandpass, and highpass outputs from one computation, and the frequency response matches expected 12dB/oct slopes
  2. At high resonance (Q near self-oscillation), the filter produces a clean sine wave at the cutoff frequency with stable amplitude (no runaway, no NaN)
  3. Two cascaded SVFs produce a 24dB/oct (4-pole) response with correct slope steepening versus the single-stage 12dB/oct
  4. Parameter changes (frequency, Q) produce smooth transitions with no audible zipper artifacts
  5. Processing a buffer of silence after signal produces no CPU spike (denormal protection works)
**Plans**: 2 plans

Plans:
- [x] 02-01-PLAN.md -- SVF with tanh saturation + ParameterSmoother (TDD: frequency response, self-oscillation, saturation, smoothing convergence)
- [x] 02-02-PLAN.md -- FilterPair cascade + denormal verification (TDD: 24dB/oct slope, cascaded self-oscillation, FTZ/DAZ decay)

### Phase 3: Three Sisters Engine
**Goal**: The complete Three Sisters filter topology -- three filter bands with crossover and formant routing, FREQ/SPAN/QUALITY parameter mappings, and click-free mode switching -- all JUCE-free
**Depends on**: Phase 2
**Requirements**: DSP-03, DSP-04, DSP-05, DSP-06, DSP-07, DSP-08, DSP-09, DSP-14
**Success Criteria** (what must be TRUE):
  1. In crossover mode, LOW output is 24dB/oct lowpass, HIGH is 24dB/oct highpass, and CENTRE is the bandpass region between them -- sweeping FREQ moves all three in parallel
  2. In formant mode, all three filters operate as 12dB/oct bandpass filters at independent frequencies controllable via FREQ and SPAN
  3. SPAN pushes LOW and HIGH cutoffs in opposite directions around the FREQ center, creating audible spectral spread that narrows to a single point at zero SPAN
  4. QUALITY clockwise drives resonance up to self-oscillation; QUALITY counterclockwise produces complementary/notch behavior -- both extremes produce stable output (no NaN, no inf, no silence, no explosion)
  5. Switching between crossover and formant modes produces a smooth crossfade with no clicks or dropouts
**Plans**: 2 plans

Plans:
- [x] 03-01-PLAN.md -- ThreeSistersEngine core with crossover mode, FREQ/SPAN/QUALITY parameter mapping, CW resonance (TDD)
- [x] 03-02-PLAN.md -- Formant mode, click-free mode crossfade, QUALITY CCW notch behavior, parameter extreme stability (TDD)

### Phase 4: JUCE Processor Integration
**Goal**: The Three Sisters engine wired into a fully functional JUCE AudioProcessor with thread-safe parameters, state persistence, and correct behavior across sample rates
**Depends on**: Phase 3
**Requirements**: INT-03, INT-04, DSP-15
**Success Criteria** (what must be TRUE):
  1. The output selector switches between LOW, CENTRE, HIGH, and ALL outputs, and each selection produces audibly distinct filtered output in the DAW
  2. Saving and reloading an Ableton project restores all plugin parameters to their saved values (preset persistence works)
  3. The plugin produces consistent sound character when switching between 44.1k, 48k, 88.2k, 96k, and 192k sample rates -- same filter shape, same self-oscillation pitch at same FREQ setting
**Plans**: 2 plans

Plans:
- [x] 04-01-PLAN.md -- APVTS parameters, dual-mono engine wiring, output selector with crossfade (TDD)
- [x] 04-02-PLAN.md -- State persistence, multi-sample-rate verification, DAW human-verify checkpoint (TDD)

### Phase 5: UI and Oversampling
**Goal**: A minimal, functional plugin editor with knobs for all parameters, plus configurable oversampling for quality at high frequencies
**Depends on**: Phase 4
**Requirements**: UI-01, UI-02, UI-03, UI-04, INT-05
**Success Criteria** (what must be TRUE):
  1. The plugin opens a GUI window with FREQ, SPAN, and QUALITY knobs that control the filter in real time -- turning a knob produces immediate, smooth audible change
  2. Mode toggle switches between crossover and formant modes visually and audibly
  3. Output selector control switches between LOW/CENTRE/HIGH/ALL with visual indication of current selection
  4. Oversampling selector (off/2x/4x) is available in the UI and produces audible quality improvement at high frequencies and high resonance when enabled
**Plans**: 2 plans

Plans:
- [x] 05-01-PLAN.md -- Oversampling DSP: OVERSAMPLE parameter, juce_dsp integration, IIR polyphase oversampling (OFF/2x/4x), TDD
- [x] 05-02-PLAN.md -- Custom editor: LookAndFeel, flat-arc knobs, button selectors, frequency response display, human-verify checkpoint

## Progress

**Execution Order:**
Phases execute in numeric order: 1 -> 2 -> 3 -> 4 -> 5

| Phase | Plans Complete | Status | Completed |
|-------|----------------|--------|-----------|
| 1. Build System and Plugin Shell | 2/2 | Complete | 2026-03-04 |
| 2. Core DSP -- SVF and Filter Pair | 2/2 | Complete | 2026-03-04 |
| 3. Three Sisters Engine | 2/2 | Complete | 2026-03-04 |
| 4. JUCE Processor Integration | 2/2 | Complete | 2026-03-04 |
| 5. UI and Oversampling | 2/2 | Complete | 2026-03-05 |
