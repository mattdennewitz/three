# Phase 3: Three Sisters Engine - Context

**Gathered:** 2026-03-04
**Status:** Ready for planning

<domain>
## Phase Boundary

Three-band filter engine with crossover and formant routing modes, FREQ/SPAN/QUALITY parameter mappings, and click-free mode switching. All JUCE-free, unit-testable DSP. Covers requirements DSP-03 through DSP-09 and DSP-14.

</domain>

<decisions>
## Implementation Decisions

### Hardware Fidelity
- "Inspired by" Three Sisters — use as starting point, optimize for plugin context
- Clean digital approach — no analog artifact modeling (drift, noise, component variation)
- The tanh saturation already in the SVF provides sufficient warmth and character

### Crossover Mode Topology
- Serial filter chain: Input → LOW → residual → CENTRE → residual → HIGH
- Classic Three Sisters routing — bands interact and color each other
- Coloration at crossover points is acceptable — this is a creative filter, not a transparent crossover
- Bands do NOT need to sum to flat/unity

### Formant Mode Topology
- Fully independent parallel bandpass filters
- Three parallel 12dB/oct bandpass filters at independent frequencies
- No inter-band coupling or crossfeed

### Parameter: FREQ
- Range: 20Hz – 20kHz (full audible range)
- True V/Oct exponential mapping — musically precise, each unit = one octave
- Shifts all three cutoff frequencies in parallel

### Parameter: SPAN
- Active in both crossover and formant modes
- Pushes LOW and HIGH cutoffs in opposite directions around FREQ center
- Zero SPAN = all three bands converge to FREQ

### Parameter: QUALITY
- Bipolar: center = neutral, clockwise = resonance up to self-oscillation, counterclockwise = notch/complementary
- Single continuous knob (not unipolar + mode toggle)

### Notch Behavior (QUALITY CCW)
- Per-band notch — each filter band gets its own notch at its cutoff frequency
- Deep notch at max CCW (−20dB or deeper)
- Exponential curve: subtle changes near center, dramatic deepening toward max CCW

### Claude's Discretion
- SPAN mapping curve and range (how far LOW/HIGH spread at max SPAN)
- Notch implementation approach (allpass subtraction vs phase cancellation vs other)
- CENTRE band derivation in crossover mode (residual vs explicit bandpass)
- Mode crossfade duration and curve shape
- Exact spacing and typography in any output formatting

</decisions>

<specifics>
## Specific Ideas

- Serial chain in crossover mode for the classic Three Sisters "vowel" coloring
- V/Oct FREQ mapping enables musical tuning of self-oscillating filters to pitch
- Bipolar QUALITY matches the hardware concept — one knob controls the full character range

</specifics>

<code_context>
## Existing Code Insights

### Reusable Assets
- `SVF` (src/dsp/SVF.h): TPT state-variable filter with tanh saturation, simultaneous LP/BP/HP outputs — the building block for all three bands
- `FilterPair` (src/dsp/FilterPair.h): Two cascaded SVFs for 24dB/oct response — currently LP cascade only, will need routing flexibility for HP cascade and BP taps
- `ParameterSmoother` (src/dsp/ParameterSmoother.h): Exponential one-pole smoother with ~5-10ms time constant — reusable for FREQ/SPAN/QUALITY smoothing and mode crossfade

### Established Patterns
- All DSP is header-only in `dsp` namespace, JUCE-free
- Tests use Catch2 with brute-force DFT for frequency response verification
- `FilterOutput` struct returns `{lp, bp, hp}` — three-output pattern already established
- `FilterPairOutput` exposes both stage outputs for flexible routing

### Integration Points
- New `ThreeSistersEngine` class will live in `src/dsp/` following existing header-only pattern
- Will compose three `FilterPair` instances (one per band)
- `ThreeSistersProcessor` (src/PluginProcessor.h) is the future consumer (Phase 4)
- Test files go in `test/dsp/` following existing `SVFTests.cpp`, `FilterPairTests.cpp` pattern

</code_context>

<deferred>
## Deferred Ideas

None — discussion stayed within phase scope

</deferred>

---

*Phase: 03-three-sisters-engine*
*Context gathered: 2026-03-04*
