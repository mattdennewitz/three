# Phase 4: JUCE Processor Integration - Context

**Gathered:** 2026-03-04
**Status:** Ready for planning

<domain>
## Phase Boundary

Wire the Three Sisters engine into a fully functional JUCE AudioProcessor with thread-safe parameters (APVTS), output selection (LOW/CENTRE/HIGH/ALL), state persistence (save/restore with Ableton projects), and consistent sound across sample rates (44.1k through 192k). No UI work — Phase 5 handles the editor.

</domain>

<decisions>
## Implementation Decisions

### Output Selector Behavior
- Short crossfade (~5ms) when switching between LOW/CENTRE/HIGH/ALL outputs to prevent clicks
- Default output on load: ALL (user hears full filter character immediately)
- Output selector is automatable — exposed as a discrete APVTS parameter for DAW automation lanes
- ALL output is simple sum (low + centre + high) — authentic to hardware Three Sisters behavior, no normalization

### Stereo Topology
- Dual mono processing — two independent ThreeSistersEngine instances, one per channel
- Parameters are linked — same FREQ/SPAN/QUALITY/MODE/OUTPUT values drive both engines
- Reset all filter state on prepareToPlay (clean start, no artifacts from stale state at wrong sample rate)
- Snap parameters to targets on prepareToPlay (no audible ramp from zero on first buffer)

### Parameter Defaults & Naming
- Short hardware names in DAW automation lanes: FREQ, SPAN, QUALITY, MODE, OUTPUT
- FREQ default: mid-range (~1kHz) — immediately audible on most material
- SPAN default: moderate spread (~25%) — three-band separation audible out of the box
- QUALITY default: neutral center (no resonance, no notch) — safe starting point
- MODE default: crossover — the classic Three Sisters topology

### State Persistence
- Use JUCE AudioProcessorValueTreeState (APVTS) for automatic parameter management and serialization
- Include version number in saved state for future-proofing (v2 can detect and migrate v1 presets)
- Forward compatibility: ignore unknown parameters, load known ones, defaults for missing

### Claude's Discretion
- Exact crossfade implementation for output selector (e.g., equal-power vs. linear)
- APVTS parameter ID strings and internal naming conventions
- XML structure details for state serialization
- Sample rate correction approach for DSP-15 (frequency pre-warping, coefficient recalculation, etc.)
- Thread safety implementation details for parameter access

</decisions>

<code_context>
## Existing Code Insights

### Reusable Assets
- `ThreeSistersEngine` (src/dsp/ThreeSistersEngine.h): Complete engine with `prepare(sampleRate)`, `setFreq/setSpan/setQuality/setMode(float)`, `process(float) -> EngineOutput`, `reset()`, `snapParameters()`. All parameters normalized 0-1 (QUALITY is bipolar 0-1, center at 0.5).
- `ParameterSmoother` (src/dsp/ParameterSmoother.h): One-pole exponential smoother already used by engine internally. No need for additional smoothing in processor.
- `EngineOutput` struct: `{float low, centre, high, all}` — maps directly to output selector values.

### Established Patterns
- Engine uses V/Oct exponential mapping internally: 0..1 -> 20Hz..20kHz via `paramToFreqHz()`
- All engine parameters are normalized 0-1 — APVTS ranges should match or map cleanly
- Engine processes mono per-sample — processBlock needs per-sample loop over buffer, one call per channel
- `ScopedNoDenormals` already used in current processBlock — maintain this pattern

### Integration Points
- `PluginProcessor.h/cpp`: Currently a pass-through shell. Needs: APVTS member, two ThreeSistersEngine instances, parameter listeners, getStateInformation/setStateInformation implementation
- `prepareToPlay()`: Currently empty — needs engine.prepare(sampleRate), engine.snapParameters(), engine.reset()
- `processBlock()`: Currently pass-through — needs per-sample processing loop reading APVTS params
- `createEditor()`: Currently returns ThreeSistersEditor — Phase 5 will update this, leave as-is

</code_context>

<specifics>
## Specific Ideas

- Hardware Three Sisters has separate output jacks for LOW, CENTRE, HIGH, and ALL — the output selector emulates choosing which jack to listen to
- ALL is a literal sum in hardware, not a normalized mix — preserve this behavior
- The plugin should sound "correct" on first load — sensible defaults that showcase the filter's character without being extreme

</specifics>

<deferred>
## Deferred Ideas

- Independent L/R parameters (separate FREQ/SPAN/QUALITY per channel) — potential v2 feature
- User-visible warning on state version mismatch — keep it simple for now

</deferred>

---

*Phase: 04-juce-processor-integration*
*Context gathered: 2026-03-04*
