# Phase 2: Core DSP -- SVF and Filter Pair - Context

**Gathered:** 2026-03-04
**Status:** Ready for planning

<domain>
## Phase Boundary

A rock-solid TPT state-variable filter with self-oscillation and a cascaded pair for 4-pole response -- all JUCE-free and unit-testable. This phase delivers DSP-01, DSP-02, DSP-10, DSP-11, DSP-12, DSP-13. Three-band routing, mode switching, and FREQ/SPAN/QUALITY mappings belong to Phase 3.

</domain>

<decisions>
## Implementation Decisions

### SVF Topology
- Cytomic TPT form producing simultaneous LP, BP, HP outputs from every process call
- FilterPair class owns and manages both SVF stages internally (encapsulated 4-pole)
- Per-sample processing: `process(float input)` returns `{lp, bp, hp}` struct
- SVF accepts frequency in Hz + sample rate; converts to TPT coefficient `g` internally

### Saturation Character
- tanh saturation applied at integrator outputs (s1, s2) -- matches OTA integrator behavior in original hardware
- Subtle warmth: unity gain scaling so signals below ~0.5 pass nearly linear, soft clipping only on peaks
- Fixed saturation curve -- not parameterized (no drive knob). Tuned to Three Sisters character
- Use `std::tanh` -- accurate, well-optimized on modern CPUs. Profile later, swap to approximation only if bottleneck

### Self-Oscillation Behavior
- Amplitude limited by integrator saturation (tanh naturally compresses growing signal) -- no explicit gain normalization
- Input signal modulates the oscillating filter (AM, frequency pulling) -- classic Three Sisters interaction
- Exponential Q-to-resonance mapping for fine control near self-oscillation threshold
- Frequency range: 20 Hz -- 20 kHz (full audible range; oversampling refines high end in Phase 5)

### Code Organization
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

</decisions>

<specifics>
## Specific Ideas

- Three Sisters hardware character: OTA integrators saturate naturally, giving warm progressive distortion
- Self-oscillation should sound musical -- clean sine that interacts with input, not just ringing
- The cascaded pair should steepen the slope cleanly (12dB/oct -> 24dB/oct) without muddying the sound

</specifics>

<code_context>
## Existing Code Insights

### Reusable Assets
- `ThreeSistersProcessor`: Pass-through processor ready to wire DSP into (Phase 4)
- `ScopedNoDenormals`: Already used in processBlock -- denormal pattern established
- Catch2 v3.7.1: Test framework configured and working

### Established Patterns
- `DONT_SET_USING_JUCE_NAMESPACE=1`: Explicit `juce::` prefixes throughout
- CMake build with JUCE 8 submodule
- Test executable links against plugin sources directly

### Integration Points
- `processBlock()` in PluginProcessor.cpp: Where DSP will eventually be called (Phase 4)
- `CMakeLists.txt`: Will need `src/dsp/` headers added to include paths and test targets
- `test/PluginTests.cpp`: Existing test file; new DSP tests go in `test/dsp/`

</code_context>

<deferred>
## Deferred Ideas

None -- discussion stayed within phase scope

</deferred>

---

*Phase: 02-core-dsp-svf-and-filter-pair*
*Context gathered: 2026-03-04*
