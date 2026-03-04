# Project Research Summary

**Project:** Three Sisters (Eurorack filter emulation plugin)
**Domain:** C++/JUCE audio plugin — analog filter emulation (Mannequins Three Sisters Eurorack module)
**Researched:** 2026-03-03
**Confidence:** HIGH (stack, architecture, pitfalls are well-documented; Three Sisters-specific topology details are MEDIUM)

## Executive Summary

Three Sisters is a JUCE-based audio plugin emulating the Mannequins Three Sisters Eurorack filter module. Experts build this class of plugin around a proven three-layer architecture: a JUCE-free DSP core (filter math in plain C++), JUCE glue code (AudioProcessor subclass with AudioProcessorValueTreeState for thread-safe parameter management), and a minimal plugin editor for UI. The dominant technical risk is DSP correctness — specifically, the filter topology must use the Zavalishin TPT (topology-preserving transform) or Cytomic SVF formulation. The classic Chamberlin SVF is conditionally unstable at high resonance and will blow up when Three Sisters' self-oscillation feature is used. Every other design decision flows from this constraint.

The recommended approach is scaffold-first, DSP-bottom-up. Set up the CMake/Makefile build system and a silent pass-through plugin that loads in Ableton before writing any DSP. This de-risks the toolchain early and gives a host environment for testing DSP as it's built. Then develop the filter stack bottom-up: single TPT SVF → cascaded SVFPair → ThreeSistersEngine with three-band routing → JUCE Processor integration → UI. The DSP layers have zero JUCE dependencies, making them independently unit-testable with Catch2 before any plugin infrastructure exists.

The key risks are: (1) filter instability if the wrong SVF formulation is used — use TPT/Cytomic from day one, never the Chamberlin form; (2) self-oscillation amplitude blow-up without soft saturation (tanh) in the feedback path; (3) cascaded SVF coupling behavior that may not match the hardware's global feedback topology — this requires hardware A/B testing. The QUALITY knob's dual clockwise/counterclockwise behavior (resonance vs. complementary notch) is the most hardware-specific unknown and will also need empirical validation. Everything else (thread safety, denormals, parameter smoothing, build system) has straightforward solutions with known patterns.

## Key Findings

### Recommended Stack

JUCE 8.0.12 is the definitive framework choice — it provides the plugin format wrappers (VST3, AU), audio processing infrastructure, parameter management (APVTS), and GUI toolkit in a single package. CMake is the official modern build system (Projucer is deprecated); a thin Makefile wrapper provides the `make` / `make clean` workflow. Both CMake (4.1.2) and the Xcode toolchain (Apple Clang 17.0.0, arm64) are already installed on the development machine.

JUCE's bundled `juce_dsp` module provides `StateVariableTPTFilter` as a reference point, but it cannot be used directly for Three Sisters — it only outputs one filter type at a time, whereas Three Sisters requires simultaneous LP/BP/HP access from each filter stage for mode switching. A custom TPT SVF is required. JUCE as a git submodule (pinned to 8.0.12) is preferred over FetchContent or system-installed JUCE for reproducible builds.

**Core technologies:**
- **JUCE 8.0.12**: Audio plugin framework — industry standard, handles all VST3/AU format complexity
- **C++17**: Language standard — JUCE 8 minimum requirement, no benefit from C++20 for this project
- **CMake >= 3.22**: Build system — JUCE's official modern build path via `juce_add_plugin()`
- **Makefile wrapper**: Build UX — thin convenience layer over CMake for `make` / `make clean`
- **Custom TPT SVF**: DSP core — required for simultaneous LP/BP/HP outputs and stable self-oscillation
- **Catch2 v3**: Unit testing — standard in JUCE/audio community, integrates cleanly with CMake

### Expected Features

The full feature list and complexity analysis lives in `.planning/research/FEATURES.md`. Summary below.

**Must have (table stakes):**
- Accurate ZDF/TPT filter topology — the plugin's entire reason for existence
- Self-oscillation at high resonance — core Three Sisters behavior
- Sample-accurate parameter smoothing — zipper noise is an instant credibility killer
- Correct frequency range with exponential FREQ mapping (sub-bass to 20kHz+)
- Click-free mode switching between crossover and formant modes
- Proper gain staging with soft saturation matching analog headroom
- Stability at all parameter extremes — no NaN, no explosions, no silence
- Zero reported latency — filter plugins cannot add lookahead
- Basic preset save/restore via JUCE state management

**Should have (differentiators):**
- QUALITY knob dual behavior (clockwise = resonance/self-osc, counterclockwise = complementary/notch)
- SPAN behavior accuracy — the exact LOW/HIGH divergence from CENTRE is Three Sisters' musical signature
- Oversampling (configurable 1x/2x/4x) — major quality improvement for self-oscillating filters
- Output selector (LOW/CENTRE/HIGH/ALL) with visual feedback
- Frequency readout in Hz while adjusting FREQ/SPAN knobs
- Tuning reference (note name) when filter is self-oscillating
- Filter pinging response accuracy (transient → percussive resonance)
- Resizable UI

**Defer to v2+:**
- DAW automation parameter exposure (scoped out in PROJECT.md)
- Vactrol simulation (subtle, requires hardware measurement to validate)
- A/B comparison states
- Any LFO/envelope modulation (scope creep)
- Windows/Linux support

### Architecture Approach

The architecture has three clearly separated layers, each with its own dependency boundary. The ThreeSistersProcessor (JUCE subclass) handles host lifecycle, parameter declaration, and state persistence. It owns an AudioProcessorValueTreeState (APVTS) as the single source of truth for all parameters — this provides thread-safe access, undo/redo, and state serialization for free. The processor reads smoothed parameter values via `juce::SmoothedValue` and passes them per-sample to the ThreeSistersEngine. The Engine and all DSP classes below it are completely JUCE-free — pure C++ math — making them independently unit-testable and portable.

**Major components:**
1. **StateVariableFilter** — Single 2-pole TPT SVF returning simultaneous LP/BP/HP outputs from one computation; contains all filter state and the tanh saturation in the feedback path
2. **SVFPair** — Two cascaded StateVariableFilters for one frequency band; configurable between 24dB/oct (crossover) and 12dB/oct (formant) modes
3. **ThreeSistersEngine** — Owns three SVFPairs (LOW/CENTRE/HIGH), implements routing topology and output mixing, has zero JUCE dependencies
4. **ThreeSistersProcessor** — JUCE glue: APVTS parameters, SmoothedValue interpolation, processBlock delegation to Engine, state save/load
5. **ThreeSistersEditor** — Minimal UI with knob APVTS attachments; frequency readout and output selector

### Critical Pitfalls

Full analysis with code examples in `.planning/research/PITFALLS.md`. Top 5:

1. **Filter instability at high resonance** — Use Zavalishin TPT or Cytomic SVF formulation from day one. Never use the Chamberlin/Zolzer form. The TPT form is unconditionally stable even through self-oscillation. Add a hard output clamp (`std::clamp`) as a safety net.

2. **Audio thread allocations and blocking** — Zero allocation in `processBlock()`. Pre-allocate everything in `prepareToPlay()`. Use APVTS's lock-free atomic parameter access. Never use `std::mutex` on the audio thread.

3. **Denormal numbers killing CPU** — Add `juce::ScopedNoDenormals noDenormals;` as the first line of every `processBlock()`. One line, zero downside, prevents 10-100x CPU spikes on silent input.

4. **Wrong filter coefficients at non-matching sample rates** — Always compute `g = tan(pi * fc / fs)` using the sample rate from `prepareToPlay()`. Test at 44.1k, 48k, 96k, 192k. Recalculate all coefficients when sample rate changes.

5. **Self-oscillation blowing up without soft saturation** — Add `tanh()` saturation in the SVF feedback path. This limits oscillation amplitude to a sine-wave character matching the hardware. A fast Pade approximant approximation avoids per-sample `tanh()` cost if needed.

## Implications for Roadmap

Both FEATURES.md and ARCHITECTURE.md independently converge on the same build sequence. The dependency graph is unambiguous: build system must come first to validate the toolchain; DSP core must come before JUCE integration; JUCE integration before UI. This is not an arbitrary preference — it is the order that makes each phase independently testable before the next begins.

### Phase 1: Build System Foundation
**Rationale:** CMake/JUCE/Makefile integration has its own failure modes (pitfalls 4, 7, 11) that are completely orthogonal to DSP. Debug them in isolation with a silent plugin before any DSP code exists. Validate the full pipeline (compile → bundle → sign → DAW loads) first.
**Delivers:** A working VST3/AU plugin shell that loads in Ableton Live, passes auval validation, has correct bundle structure, and reports zero latency. Silent pass-through with no parameters.
**Addresses:** AU unique ID setup, ad-hoc code signing, COPY_PLUGIN_AFTER_BUILD, correct plugin install paths
**Avoids:** Pitfall 4 (codesigning), Pitfall 7 (CMake misconfiguration), Pitfall 11 (AU ID collisions)
**Research flag:** Standard patterns — JUCE CMake is well-documented, skip research-phase

### Phase 2: Core DSP — Single SVF and Filter Pair
**Rationale:** StateVariableFilter and SVFPair are JUCE-free and independently unit-testable. Getting the single SVF correct is a prerequisite for everything else. This phase produces the most important audio quality decision: the exact TPT formulation and self-oscillation/saturation behavior. Self-oscillation is the hardest DSP challenge and needs the most iteration time.
**Delivers:** A Catch2-tested StateVariableFilter (TPT form, simultaneous LP/BP/HP outputs, tanh saturation) and SVFPair (cascaded for 24dB/oct, single-stage for 12dB/oct). Includes denormal protection, sample-rate-correct coefficients.
**Implements:** StateVariableFilter, SVFPair (JUCE-free DSP layer)
**Avoids:** Pitfall 1 (instability), Pitfall 3 (denormals), Pitfall 5 (sample rate), Pitfall 10 (saturation)
**Research flag:** No research-phase needed for TPT SVF math (Zavalishin reference is definitive). Hardware A/B testing needed for saturation tuning — this is empirical, not research.

### Phase 3: ThreeSistersEngine — Three-Band Routing
**Rationale:** With SVFPair working, wire up the three-band routing topology. This phase resolves the most Three Sisters-specific uncertainty: whether the cascade topology uses global or local feedback, and whether the SPAN frequency divergence matches the hardware character. Requires A/B listening tests with the hardware module.
**Delivers:** ThreeSistersEngine with crossover mode (LP/BP/HP 24dB/oct), formant mode (three 12dB/oct BP filters), FREQ/SPAN exponential parameter mappings, QUALITY dual-behavior mapping (clockwise resonance / counterclockwise notch), output selector (LOW/CENTRE/HIGH/ALL). Stereo processing via independent per-channel filter state.
**Implements:** ThreeSistersEngine, ParameterMappings
**Addresses:** SPAN behavior accuracy, QUALITY dual behavior, filter pinging response, mode switching
**Avoids:** Pitfall 8 (cascade coupling), Pitfall 13 (FREQ/SPAN out-of-range cutoff), Pitfall 15 (QUALITY mapping)
**Research flag:** QUALITY counterclockwise behavior needs hardware A/B testing, not research. Cascade feedback topology is the main uncertainty — consider a brief research-phase on Three Sisters circuit topology.

### Phase 4: JUCE Integration — Processor and Parameters
**Rationale:** With a fully tested Engine, wire it into the JUCE plugin infrastructure. This phase is mostly boilerplate JUCE patterns that are well-documented, but the parameter smoothing design must be correct from the start — retrofitting thread safety is extremely difficult.
**Delivers:** ThreeSistersProcessor with APVTS (freq, span, quality, mode, output parameters), SmoothedValue per-sample interpolation for continuous parameters, processBlock delegating to Engine, state save/restore via getStateInformation/setStateInformation.
**Implements:** ThreeSistersProcessor, APVTS parameter layout
**Uses:** JUCE 8 AudioProcessor, AudioProcessorValueTreeState, SmoothedValue
**Avoids:** Pitfall 2 (audio thread blocking), Pitfall 6 (zipper noise), Pitfall 9 (state save corruption)
**Research flag:** Standard JUCE patterns — skip research-phase

### Phase 5: UI and Polish
**Rationale:** UI is last because the plugin must be fully functional (and testable via host automation) before any UI is added. JUCE's APVTS attachments make knob binding trivial. This phase focuses on the information-display features that distinguish the plugin from the hardware.
**Delivers:** ThreeSistersEditor with FREQ/SPAN/QUALITY knobs, mode toggle, output selector, Hz readout on FREQ/SPAN knobs, note-name display during self-oscillation, resizable window. Configurable oversampling (1x/2x/4x).
**Implements:** ThreeSistersEditor, oversampling (minimum-phase polyphase IIR)
**Addresses:** Frequency readout, tuning reference, resizable UI, oversampling quality/CPU tradeoff
**Research flag:** Oversampling implementation may benefit from a brief research-phase — polyphase IIR design specifics.

### Phase 6: Validation and Release
**Rationale:** Systematic quality verification before considering the plugin complete.
**Delivers:** Catch2 unit test suite (SVF coefficients, frequency response, self-oscillation stability), pluginval clean pass, auval clean pass, hardware A/B comparison across key behaviors, preset save/restore verified, tested at multiple sample rates.
**Research flag:** Standard patterns — skip research-phase

### Phase Ordering Rationale

- **Build first:** Pitfall 7 and experience both show the JUCE CMake toolchain has its own failure modes. Debug them with a trivial plugin before DSP complexity enters the picture.
- **DSP before JUCE:** The JUCE-free DSP layers (SVF → SVFPair → Engine) can be unit-tested with simple C++ harnesses. This is faster iteration than testing in a DAW. Correctness at each level is verified before the next is built.
- **Engine before Processor:** The Engine is the complex creative work; the Processor is mostly boilerplate. Working bottom-up avoids debugging JUCE plumbing and DSP bugs simultaneously.
- **UI last:** Every plugin feature should be automatable by the host before any UI exists. This forces clean parameter design and means the UI adds display/convenience, not core functionality.
- **V/Oct and self-oscillation are high-risk, so Phase 2 is the longest:** These are the hardest DSP challenges and have the most iteration time. Front-loading this risk is correct.

### Research Flags

Phases needing deeper research during planning:
- **Phase 3 (Engine routing):** The specific cascade feedback topology of Three Sisters hardware is not publicly documented in detail. A brief research-phase on Mannequins Three Sisters circuit topology and any available schematics or reverse-engineering documentation would reduce uncertainty on the cascade coupling question.
- **Phase 5 (Oversampling):** Minimum-phase polyphase IIR oversampling design has implementation complexity. A research-phase on JUCE's built-in oversampling utilities (juce::dsp::Oversampling) and their suitability would clarify whether custom polyphase design is needed.

Phases with standard patterns (skip research-phase):
- **Phase 1 (Build system):** JUCE CMake is extensively documented with official examples
- **Phase 2 (SVF DSP):** Zavalishin "Art of VA Filter Design" is the definitive reference; Cytomic paper covers the exact formulation needed
- **Phase 4 (JUCE integration):** AudioProcessor/APVTS patterns are stable JUCE conventions
- **Phase 6 (Validation):** pluginval and auval are standard tooling with clear pass/fail criteria

## Confidence Assessment

| Area | Confidence | Notes |
|------|------------|-------|
| Stack | HIGH | JUCE version verified via GitHub, CMake version verified on machine, Xcode toolchain verified on machine. All critical versions confirmed. |
| Features | HIGH (table stakes) / MEDIUM (Three Sisters-specific) | Table stakes and anti-features are universal filter plugin conventions. SPAN divergence behavior and QUALITY counterclockwise behavior are based on training-data knowledge of the module, not current documentation — needs hardware A/B validation. |
| Architecture | HIGH | JUCE AudioProcessor/APVTS/SmoothedValue architecture is a stable, well-documented pattern. TPT SVF formulation is well-established. The only uncertainty is Three Sisters-specific cascade topology. |
| Pitfalls | HIGH | Core pitfalls (instability, denormals, thread safety, sample rate, saturation) are universally documented. Cascade coupling specifics are MEDIUM — the general principle is clear, the Three Sisters-specific application needs empirical validation. |

**Overall confidence:** HIGH for the build approach and foundation decisions. The one genuine uncertainty — whether the cascade feedback topology matches the hardware — cannot be resolved without hardware A/B testing. This is an empirical question, not a research gap.

### Gaps to Address

- **Three Sisters cascade topology:** Does the resonance feedback in hardware wrap globally (output of stage 2 → input of stage 1) or locally (each SVF independently resonant)? The architecture recommends global feedback based on general principles, but this needs hardware measurement. Address in Phase 3 via systematic A/B testing at various Q values.
- **QUALITY counterclockwise behavior:** The "complementary/notch" counterclockwise behavior of the QUALITY knob is not extensively documented. FEATURES.md rates this MEDIUM confidence. Address in Phase 3 — record the hardware response at various counterclockwise positions and reverse-engineer the transfer function.
- **Vactrol response:** The hardware's vactrol-based CV response adds a nonlinear slow-attack/fast-release envelope to modulation. This is flagged as LOW confidence and deferred to v2. Not needed for v1 which doesn't expose modulation.
- **JUCE 8 StateVariableTPTFilter multi-output:** ARCHITECTURE.md notes that JUCE 8 may have added simultaneous multi-output support to dsp::StateVariableTPTFilter. If true, this could simplify Phase 2. Verify against JUCE 8 source before writing the custom SVF — might save implementation time.

## Sources

### Primary (HIGH confidence)
- JUCE GitHub releases — confirmed v8.0.12 as current stable release
- JUCE CMakeLists.txt — confirmed CMake 3.22 minimum, C++17 required
- JUCE CMake API docs — `juce_add_plugin()` parameters and format targets
- JUCE juce_CompilerSupport.h — C++17 required, C++20 optional
- JUCE juce_dsp module — StateVariableTPTFilter, ProcessorChain, oversampling primitives
- Local machine verification — Xcode 26.2, Apple Clang 17.0.0, CMake 4.1.2, arm64
- Vadim Zavalishin, "The Art of VA Filter Design" (2018) — canonical TPT SVF reference
- Andrew Simper / Cytomic SVF technical paper (2013) — industry-standard SVF formulation

### Secondary (MEDIUM confidence)
- Training data knowledge of JUCE AudioProcessor/APVTS architecture (stable since JUCE 5, unlikely to have changed)
- Training data knowledge of Three Sisters hardware behavior (FREQ/SPAN/QUALITY/mode topology)
- Will Pirkle, "Designing Audio Effect Plugins in C++" — practical JUCE plugin patterns
- JUCE Forum conventions for thread safety, denormals, AU validation

### Tertiary (LOW confidence — needs validation)
- Three Sisters cascade feedback topology — no detailed public circuit documentation found
- QUALITY counterclockwise behavior specifics — limited public documentation
- Vactrol response characteristics — would require hardware measurement

---
*Research completed: 2026-03-03*
*Ready for roadmap: yes*
