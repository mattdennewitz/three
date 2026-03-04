# Feature Landscape

**Domain:** Eurorack filter emulation audio plugin (Three Sisters by Mannequins)
**Researched:** 2026-03-03
**Research mode:** Ecosystem (training data only -- web search unavailable)
**Confidence note:** All findings based on training data. Audio DSP and JUCE plugin development are mature, well-documented domains with stable conventions. Confidence is generally HIGH for established patterns, MEDIUM for specific implementation details.

## Table Stakes

Features users expect from any filter emulation plugin. Missing any of these and the plugin feels broken or amateur.

| Feature | Why Expected | Complexity | Confidence | Notes |
|---------|--------------|------------|------------|-------|
| Accurate filter topology | The entire point -- if it doesn't sound right, nothing else matters | High | HIGH | Cascaded SVF pairs for Three Sisters. Must nail the resonance curve shape, not just frequency response |
| Self-oscillation | Core Three Sisters behavior -- filters become sine oscillators at high Q | High | HIGH | Requires stable, non-exploding feedback at unity gain. Must produce clean sine, not aliased garbage |
| Sample-accurate parameter changes | Clicks/zips on parameter changes are instant dealbreakers | Medium | HIGH | Every automatable parameter needs per-sample or per-sub-block interpolation |
| Correct frequency range | Filters must track from sub-bass (~20Hz) to well above audible (~20kHz+) | Medium | HIGH | V/Oct-style tracking means exponential mapping. Must be accurate across full range |
| Zero-delay feedback (ZDF) topology | Modern standard for digital filter emulation. Non-ZDF sounds obviously digital | High | HIGH | Trapezoidal integrator (TPT) SVF is the standard approach. Avoids 1-sample delay in feedback path |
| Click-free mode switching | Crossover <-> Formant mode toggle must not produce transients | Medium | HIGH | Crossfade or parameter morphing between mode states |
| Proper gain staging | Filters should not clip internally at unity, should handle hot signals gracefully | Medium | HIGH | Soft saturation at appropriate points in signal chain, matching analog headroom behavior |
| Stable at all parameter extremes | No NaN, no inf, no silence, no explosion at any knob position | Medium | HIGH | Denormal flushing, coefficient clamping, output limiting. Test at every corner case |
| Low latency (zero reported latency) | Filter plugins must report 0 samples latency. Any latency breaks live use | Low | HIGH | No lookahead, no linear-phase processing. FIR oversampling adds latency -- use minimum-phase if oversampling |
| Basic preset system | Users expect to save/recall settings | Low | HIGH | JUCE's built-in state save/restore via getStateInformation/setStateInformation |
| Undo/redo support | DAW-standard behavior for parameter changes | Low | HIGH | Comes free with JUCE AudioProcessorValueTreeState if implemented correctly |
| Smooth resonance behavior | Q sweep must be continuous, not stepped or glitchy | Medium | HIGH | Especially critical near self-oscillation threshold where coefficient sensitivity is highest |
| Host tempo/transport irrelevance | Filter plugin should work identically whether DAW is playing or stopped | Low | HIGH | No tempo-sync needed. Process audio identically regardless of transport state |

## Differentiators

Features that set this plugin apart. Not expected by default, but valued when present.

### DSP Quality Differentiators

| Feature | Value Proposition | Complexity | Confidence | Notes |
|---------|-------------------|------------|------------|-------|
| Analog-matched nonlinearity | Saturation characteristics that match the CEM3320/V2164-style OTA behavior in original hardware | High | MEDIUM | Three Sisters uses vactrols and OTAs. Modeling their specific distortion character (soft knee, asymmetric) separates "sounds like" from "sounds exactly like" |
| Filter pinging response | Transient inputs excite resonant filters for percussive/tuned drum tones | Medium | HIGH | Requires correct impulse response -- the ring frequency, decay time, and amplitude envelope must match hardware |
| Oversampling (2x or 4x) | Reduces aliasing from filter nonlinearity, especially near Nyquist at high resonance | High | HIGH | Major quality improvement for self-oscillating filters. Use minimum-phase polyphase IIR to avoid latency. Make it configurable (off/2x/4x) for CPU tradeoff |
| SPAN behavior accuracy | The specific way LOW/HIGH cutoffs diverge from CENTRE creates Three Sisters' unique spectral gating | Medium | MEDIUM | This is the most distinctive musical behavior -- getting the exact scaling relationship right is what makes it "Three Sisters" vs "generic triple filter" |
| Vactrol simulation | Vactrols have nonlinear, slow attack/fast release response curves | Medium | MEDIUM | Three Sisters uses vactrols for CV response. This affects how the filters respond to fast modulation -- the "mushiness" is part of the character |
| QUALITY knob dual behavior | Clockwise = resonance/self-osc, counterclockwise = complementary/notch | Medium | HIGH | This is unique to Three Sisters. The counterclockwise behavior creates a notch/comb effect that most filters don't have |
| DC-coupled filter behavior | Ability to process DC and very low frequency signals faithfully | Low | MEDIUM | The hardware is DC-coupled. For DAW use this matters less, but for accuracy it means the filters should not have implicit highpass at input |

### UX Differentiators

| Feature | Value Proposition | Complexity | Confidence | Notes |
|---------|-------------------|------------|------------|-------|
| Output selector with visual feedback | Switch between LOW/CENTRE/HIGH/ALL with clear indication of which output you're hearing | Low | HIGH | Critical for Three Sisters -- the individual outputs are musically distinct. Visual feedback of signal level per band is very useful |
| Frequency display (Hz readout) | Show actual cutoff frequencies as you adjust FREQ and SPAN | Low | HIGH | Hardware has no readout. Plugin should leverage the screen to give users information the hardware can't |
| Tuning reference for self-oscillation | Show note name when filter is self-oscillating | Low | HIGH | Self-oscillating Three Sisters is used as an oscillator. Showing pitch helps enormously for tuning |
| Resizable UI | User can scale the plugin window | Low | HIGH | JUCE supports this well. Users on different monitor sizes appreciate it |
| A/B comparison state | Toggle between two parameter states for quick comparison | Medium | MEDIUM | Useful for dialing in sounds, but not essential for v1 |

## Anti-Features

Features to explicitly NOT build. These add complexity without value for this specific plugin.

| Anti-Feature | Why Avoid | What to Do Instead |
|--------------|-----------|-------------------|
| Built-in LFO/envelope modulation | Scope creep. DAW provides automation, and building good modulation UI is a massive effort | Expose all parameters for DAW automation. Users modulate via Ableton's native tools |
| Multi-output routing (separate bus per filter) | Ableton's plugin architecture doesn't support multi-out well for effects. Massive complexity for minimal gain | Output selector switch (LOW/CENTRE/HIGH/ALL) as single stereo out. User can run multiple instances if they need separate routing |
| Hardware-skeuomorphic UI | Slow to build, hard to maintain, adds no sonic value. Often looks dated quickly | Clean, functional UI. Prioritize information density (frequency readouts, level meters) over photo-realism |
| FM/cross-modulation patching matrix | In hardware, CENTRE output patched to SPAN input is a key technique. In a plugin, this is internal routing complexity with limited UI benefit | If needed later, expose as a single "FM Amount" knob rather than a full patching system. Not for v1 |
| MPE/polyphonic support | Three Sisters is monophonic. Adding polyphony multiplies CPU cost and complexity for a module that was never polyphonic | Single voice, stereo processing. This is a filter effect, not a synth |
| Impulse response / convolution mode | "Modeling" via IR capture is a completely different approach and would not capture the nonlinear behavior | Full circuit modeling via DSP equations. Convolution cannot capture parameter-dependent nonlinear behavior |
| Linear-phase oversampling | Adds latency (potentially hundreds of samples). Not appropriate for a real-time filter effect | Minimum-phase IIR polyphase oversampling. Zero or near-zero additional latency |
| Preset browser with categories/tags/favorites | Over-engineering for a module with 5 knobs. Complex preset management adds UI weight without proportional value | Simple preset dropdown using JUCE's built-in program change support. Save/load via DAW session |
| MIDI note input for filter frequency | Three Sisters is not played via MIDI in typical use. Adds parameter mapping complexity | FREQ knob with Hz readout. If user wants MIDI control, DAW MIDI-to-parameter mapping handles it |
| DAW automation (v1) | PROJECT.md explicitly scopes this out. Adding automation exposure requires careful parameter naming, ranges, and testing | Static knobs for v1. Automation exposure is a natural v2 feature once DSP is validated |
| Windows/Linux support | Scoped out in PROJECT.md. Cross-platform testing multiplies QA effort | macOS only. JUCE makes cross-platform possible later with relatively low effort |

## Feature Dependencies

```
Zero-delay feedback topology --> Self-oscillation stability
  (ZDF is prerequisite for stable self-oscillation without hacks)

Parameter smoothing --> Click-free mode switching
  (Smoothing infrastructure must exist before mode morphing can use it)

Accurate filter topology --> Filter pinging response
  (Pinging quality depends entirely on the filter's impulse response being correct)

Accurate filter topology --> SPAN behavior accuracy
  (SPAN is a routing/parameter relationship between the three filters)

Self-oscillation --> Tuning reference display
  (No point showing pitch if self-oscillation doesn't work)

Oversampling --> Analog-matched nonlinearity
  (Nonlinear processing generates harmonics that alias without oversampling)

Output selector --> Output visual feedback
  (Need the selector before you can show per-band levels)

FREQ knob exponential mapping --> Frequency display
  (Display reads from the same mapping the knob uses)
```

## MVP Recommendation

### Phase 1: Core DSP (must work before anything else)

Prioritize in this order:

1. **Zero-delay feedback SVF implementation** -- Foundation everything else builds on. Get one SVF sounding right before building three.
2. **Triple filter with crossover mode** -- LOW/CENTRE/HIGH with correct 24dB/oct slopes and proper crossover summing.
3. **FREQ and SPAN knobs with exponential mapping** -- The two most important parameters. V/Oct tracking for FREQ, symmetric divergence for SPAN.
4. **QUALITY knob with self-oscillation** -- Resonance sweep up to and including self-oscillation. The clockwise half first.
5. **Parameter smoothing on all controls** -- Must be in place before any user testing. Zipper noise is an instant credibility killer.
6. **Gain staging and stability** -- Soft clipping, denormal protection, no explosions at parameter extremes.

### Phase 2: Complete Feature Set

7. **Formant mode** -- Second filter mode. All three as 12dB/oct bandpass.
8. **Mode switching (click-free)** -- Crossfade between crossover and formant.
9. **QUALITY counterclockwise behavior** -- Complementary/notch mode. Unique Three Sisters feature.
10. **Output selector** -- LOW/CENTRE/HIGH/ALL output switching.
11. **Filter pinging response tuning** -- Verify impulse response matches hardware character.

### Phase 3: Polish and Quality

12. **Oversampling (configurable)** -- 1x/2x/4x for quality vs CPU tradeoff.
13. **UI with frequency readout and tuning reference** -- Information the hardware cannot provide.
14. **Preset save/restore** -- Via JUCE state management.
15. **Resizable UI** -- Quality of life.

### Defer to v2

- DAW automation parameter exposure
- Vactrol simulation (subtle, requires hardware A/B to validate)
- A/B comparison states
- Any modulation or FM routing

## Complexity Budget

| Area | Estimated Effort | Risk |
|------|-----------------|------|
| ZDF SVF implementation | 2-3 days | Medium -- well-documented algorithm but tuning for Three Sisters' specific character takes iteration |
| Triple filter routing (crossover + formant) | 2-3 days | Low -- straightforward once single SVF works |
| Self-oscillation tuning | 2-4 days | High -- getting stable, clean self-oscillation without aliasing or instability is the hardest DSP challenge |
| Parameter smoothing | 1 day | Low -- standard exponential smoothing, apply uniformly |
| Oversampling | 1-2 days | Medium -- polyphase filter design, integration with processing chain |
| QUALITY dual behavior | 1-2 days | Medium -- the counterclockwise notch behavior needs research against hardware |
| UI (minimal, functional) | 2-3 days | Low -- JUCE provides good UI primitives |
| Build system (Makefile) | 1 day | Low-Medium -- JUCE CMake integration is well-documented |
| Testing and hardware A/B | Ongoing | High -- subjective, requires careful listening |

## Key Technical Decisions That Affect Features

1. **ZDF vs naive digital filter**: ZDF (trapezoidal integrator) is non-negotiable for self-oscillation quality. Naive bilinear transform SVF will sound obviously digital at high resonance.

2. **Oversampling strategy**: Minimum-phase IIR polyphase (Butterworth or elliptic) for up/downsampling. Do NOT use FFT-based or linear-phase FIR -- the latency is unacceptable for a filter effect. 2x is the sweet spot for quality/CPU. 4x is diminishing returns but nice to have as an option.

3. **Parameter smoothing method**: Exponential one-pole smoothing (leaky integrator) with ~5-10ms time constant. Apply to all knob parameters. Do NOT use linear interpolation -- it causes audible ramps on fast changes.

4. **Nonlinearity placement**: Soft clipping (tanh or similar) at the SVF integrator outputs, NOT at the final output. This matches where analog saturation occurs (OTA output limiting) and sounds more natural than output-stage clipping.

5. **Sample rate independence**: All filter coefficients must be computed from continuous-time prototypes, not tuned to a specific sample rate. The plugin must sound consistent at 44.1k, 48k, 88.2k, 96k, and 192k.

## Sources

- Training data only (web search unavailable during this research session)
- Domain knowledge: JUCE framework conventions, digital audio DSP (Zavalishin "The Art of VA Filter Design", Pirkle "Designing Audio Effect Plugins in C++"), Eurorack module design conventions
- Three Sisters hardware specifications from Whimsical Raps documentation (recalled from training data)
- Confidence: HIGH for established DSP patterns and JUCE conventions. MEDIUM for Three Sisters-specific implementation details that ideally would be verified against current hardware documentation.

## Confidence Assessment

| Area | Confidence | Notes |
|------|------------|-------|
| Table stakes features | HIGH | These are universal to any serious filter plugin. Well-established conventions |
| ZDF/TPT filter approach | HIGH | Industry standard since Vadim Zavalishin's work. Universally recommended |
| Self-oscillation requirements | HIGH | Well-understood DSP challenge with known solutions |
| Three Sisters-specific behavior (SPAN, dual QUALITY) | MEDIUM | Based on training data knowledge of the module. Would benefit from verification against current Whimsical Raps documentation |
| Oversampling approach | HIGH | Minimum-phase polyphase IIR is the standard for real-time audio |
| Parameter smoothing | HIGH | One-pole exponential smoothing is the universal standard |
| Anti-features list | HIGH | Based on PROJECT.md scope decisions and standard plugin design wisdom |
| Vactrol behavior details | LOW | Specific vactrol response curves would need hardware measurement or detailed schematics |
| Complexity estimates | MEDIUM | Based on typical JUCE plugin development. Actual time depends on developer experience |
