# Domain Pitfalls

**Domain:** JUCE audio plugin -- analog filter emulation (Three Sisters Eurorack module)
**Researched:** 2026-03-03
**Sources:** Training data (web search unavailable). Confidence generally MEDIUM-HIGH -- JUCE plugin development, SVF DSP, and macOS codesigning are mature, well-documented domains unlikely to have changed substantially since training cutoff.

---

## Critical Pitfalls

Mistakes that cause rewrites, crashes, or fundamentally broken audio.

---

### Pitfall 1: Filter Instability at High Resonance / Self-Oscillation

**What goes wrong:** The state-variable filter blows up (output goes to infinity/NaN) when resonance is pushed to self-oscillation. The naive SVF topology uses explicit integration (forward Euler) which becomes unstable when Q is high, especially at low cutoff frequencies relative to sample rate.

**Why it happens:** The classic SVF (Hal Chamberlin / Zolzer textbook form) uses a one-sample delay topology that is only conditionally stable. The stability condition depends on `2 * sin(pi * fc / fs)` remaining below a threshold tied to the damping factor. At high Q (low damping) and/or high cutoff frequencies, this condition is violated and the filter diverges exponentially.

**Consequences:** Audio output goes to +/-infinity or NaN within milliseconds. This can blow speakers, damage hearing, and crash the DAW. Once NaN enters the signal chain, every downstream operation produces NaN -- the entire plugin output dies.

**Prevention:**
- Use the **Zavalishin TPT (topology-preserving transform) SVF** or the **Andrew Simper (Cytomic) SVF** formulation. These use trapezoidal integration which is unconditionally stable and has correct frequency response at all sample rates. The Cytomic SVF is the industry standard for this exact use case.
- The TPT/Cytomic SVF computes coefficients as `g = tan(pi * fc / fs)` rather than `2 * sin(pi * fc / fs)`, and solves the implicit equation analytically. This is stable even at Q -> infinity (self-oscillation).
- Add a hard output clamp as a safety net: `std::clamp(output, -10.0f, 10.0f)` (or similar amplitude ceiling).
- Test at extreme parameter combinations: max resonance + lowest cutoff + lowest sample rate.

**Detection:** Filter output exceeds reasonable amplitude bounds. `std::isinf()` or `std::isnan()` checks on output. Automated tests sweeping Q from 0 to max at various cutoff frequencies.

**Phase:** Must be addressed in the very first DSP implementation phase. Wrong filter topology = rewrite everything.

**Confidence:** HIGH -- this is extremely well-documented DSP theory. The Chamberlin SVF instability is the most commonly cited SVF implementation problem.

---

### Pitfall 2: Audio Thread Allocations and Blocking

**What goes wrong:** Code in `processBlock()` allocates memory (new, malloc, std::vector resize, std::string construction), acquires locks (std::mutex), or performs I/O. This causes audio dropouts (clicks/pops/glitches) that are intermittent and hard to reproduce.

**Why it happens:** `processBlock()` runs on the real-time audio thread. The audio thread has a hard deadline (e.g., ~2.9ms at 44.1kHz with 128-sample buffer). Memory allocation can trigger the OS allocator, which may take an unbounded amount of time. Mutex locks can block if the GUI thread holds them. Any priority inversion or unbounded-time operation on the audio thread causes buffer underruns.

**Consequences:** Intermittent audio glitches that are nearly impossible to reproduce in testing but plague users in production. Some DAWs (Pro Tools, Logic) will disable the plugin entirely if it overruns its time budget. Ableton Live will produce audible dropouts.

**Prevention:**
- **Zero allocation rule:** Never call `new`, `malloc`, `std::vector::push_back`, or anything that allocates in `processBlock()`. Pre-allocate all buffers in `prepareToPlay()`.
- **No locks on audio thread:** Use `std::atomic` for parameter communication between GUI and audio threads. Use lock-free queues (JUCE's `AbstractFifo` or `SingleThreadedAbstractFifo`) for any complex data passing.
- **No I/O:** No file access, no logging, no network calls from `processBlock()`.
- **JUCE parameter system:** Use `AudioProcessorValueTreeState` with `std::atomic<float>` parameter loads. The `getRawParameterValue()` method returns a `std::atomic<float>*` that is safe to read on the audio thread.
- **Validation:** Use a real-time safety checker during development. On macOS, enable Xcode's Thread Sanitizer (TSan) and Address Sanitizer (ASan). Consider the `farbot::RealtimeObject` pattern or similar lock-free wrapper.

**Detection:** Audio glitches under load. DAW CPU meter spikes. Thread sanitizer warnings. The JUCE `AudioProcessorEditor` destructor running while `processBlock` is active (use-after-free).

**Phase:** Must be correct from the first `processBlock` implementation. Retrofitting thread safety is extremely difficult.

**Confidence:** HIGH -- this is the single most common JUCE plugin bug category.

---

### Pitfall 3: Denormal Numbers Killing CPU

**What goes wrong:** Filter state variables decay toward zero but never reach it, entering the "denormal" (subnormal) floating-point range (~1e-38 to ~1e-45 for float). Processing denormal numbers is 10-100x slower on x86/ARM CPUs, causing sudden CPU spikes even when the plugin is producing silence.

**Why it happens:** IIR filters (including SVFs) have feedback paths. When input goes silent, the filter states decay exponentially but asymptotically approach zero. The IEEE 754 denormal range exists to preserve gradual underflow, but most CPUs handle denormals in microcode rather than hardware, causing massive performance penalties.

**Consequences:** CPU usage spikes to 50-100x normal when the plugin should be idle. Users see DAW CPU overload on silent tracks. Particularly bad with high-Q resonant filters that ring for a long time.

**Prevention:**
- **Set flush-to-zero (FTZ) and denormals-are-zero (DAZ) flags** at the top of `processBlock()`. JUCE provides `juce::ScopedNoDenormals` for this exact purpose -- place it at the start of every `processBlock()` call.
  ```cpp
  void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
  {
      juce::ScopedNoDenormals noDenormals;
      // ... processing
  }
  ```
- **DC offset injection:** Add a tiny constant (1e-18f) to the input signal to keep values above the denormal range. This is a belt-and-suspenders approach.
- Do NOT rely on the compiler to handle this -- FTZ/DAZ are runtime CPU register flags, not compile-time optimizations.

**Detection:** CPU profiling showing `processBlock` taking 10x+ longer on silent input vs. active input. Monitoring filter state variables -- if they are in the range ~1e-38 to ~1e-45, denormals are present.

**Phase:** Add `ScopedNoDenormals` as soon as the first `processBlock` is written. One line of code, zero downside.

**Confidence:** HIGH -- universally documented JUCE best practice. `ScopedNoDenormals` exists specifically for this.

---

### Pitfall 4: macOS Code Signing and Notarization Failures

**What goes wrong:** The built plugin works in development but fails to load on other Macs, or Gatekeeper blocks it entirely. AU validation (auval) fails. The plugin is quarantined by macOS and the DAW refuses to scan it.

**Why it happens:** Since macOS 10.15 (Catalina), all distributed software must be notarized by Apple. Audio plugins must be code-signed with a valid Apple Developer ID. AU plugins must pass `auval` (Audio Unit Validation) testing. Getting all three right (build, sign, notarize) requires specific entitlements, hardened runtime, and correct bundle structure.

**Consequences:** Plugin works on the developer's machine but not on anyone else's. Users get "this software is damaged" or "cannot be opened" errors. Ableton cannot find the plugin at all. AU format fails validation and the DAW silently ignores it.

**Prevention:**
- **Apple Developer ID:** Required for distribution. Get a "Developer ID Application" certificate (not just the free "Apple Development" cert which only works for personal use).
- **Hardened runtime:** Build with `--entitlements` flag and hardened runtime enabled. JUCE's CMake build system supports `HARDENED_RUNTIME_ENABLED TRUE`.
- **Notarization workflow:** Use `xcrun notarytool submit` (not the deprecated `altool`). Build pipeline should be: build -> sign -> create ZIP/DMG -> notarize -> staple.
- **AU validation:** Run `auval -a` during CI/testing. Common auval failures:
  - Tail time not reported correctly (override `getTailLengthSeconds()`)
  - `prepareToPlay()` / `releaseResources()` not properly resetting state
  - Plugin not handling sample rate changes
  - Plugin not handling buffer size changes
  - Plugin state save/restore not working (`getStateInformation` / `setStateInformation`)
- **Plugin installation paths:** AU goes to `~/Library/Audio/Plug-Ins/Components/`, VST3 goes to `~/Library/Audio/Plug-Ins/VST3/`. Get these wrong and the DAW won't find the plugin.
- **For personal use only (this project):** If the plugin is only for the developer's own machine, a self-signed or ad-hoc signature may suffice. But auval still needs to pass for AU to load in Logic/Ableton.

**Detection:** `auval -v aufx [subtype] [mfr]` failing. `codesign --verify` failing. `spctl --assess` rejecting the binary. Plugin not appearing in Ableton's plugin scanner.

**Phase:** Build system phase. Set up signing from the start so you're not debugging it after all the DSP is done.

**Confidence:** HIGH -- macOS plugin distribution requirements are extensively documented by Apple and in JUCE forums.

---

### Pitfall 5: Wrong Filter Coefficient Calculation for Sample Rate

**What goes wrong:** Filter coefficients are calculated for one sample rate (e.g., 44.1kHz) but the plugin is instantiated at a different rate (48kHz, 88.2kHz, 96kHz, 192kHz). Cutoff frequencies shift, resonance character changes, and self-oscillation pitch is wrong.

**Why it happens:** The bilinear transform / trapezoidal integration maps analog frequency to digital frequency using `g = tan(pi * fc / fs)`. If `fs` is not correctly used in this calculation (hardcoded, cached from a previous `prepareToPlay` call, or never updated), all filter behavior is wrong at non-matching sample rates.

**Consequences:** Filter sounds completely different at 48kHz vs 44.1kHz. Users with 96kHz sessions get filters that resonate at wrong pitches. A/B testing against hardware fails because the frequency mapping is wrong. Self-oscillation pitch is off by a semitone or more.

**Prevention:**
- Recalculate all filter coefficients in `prepareToPlay()` when sample rate changes.
- Store the current sample rate and use it in every coefficient calculation.
- When parameters change (cutoff, resonance), recalculate coefficients using the stored sample rate.
- **Test at multiple sample rates:** 44100, 48000, 88200, 96000, 176400, 192000. Verify self-oscillation pitch matches expected cutoff frequency at each rate.
- For the Cytomic SVF, the coefficient is `g = tan(pi * fc / fs)` -- make sure `fs` is the actual sample rate from `prepareToPlay()`, not a constant.

**Detection:** Self-oscillation pitch doesn't match cutoff frequency. Frequency response measurement at different sample rates shows shifted curves. A/B with hardware at 48kHz shows pitch discrepancy.

**Phase:** DSP implementation phase. Must be correct from the start.

**Confidence:** HIGH -- fundamental DSP requirement.

---

## Moderate Pitfalls

Mistakes that cause significant debugging time or audible artifacts but don't require full rewrites.

---

### Pitfall 6: Naive Parameter Smoothing Causing Zipper Noise

**What goes wrong:** When the user turns a knob (especially FREQ or QUALITY), the filter coefficient changes abruptly at block boundaries, causing audible clicks and "zipper noise" -- a buzzing artifact from discontinuous parameter changes.

**Why it happens:** If filter coefficients are recalculated once per `processBlock()` call and applied to the entire buffer, there's a discontinuity at every buffer boundary when a parameter is changing. With 128-sample buffers at 44.1kHz, that's a 345Hz click.

**Prevention:**
- **Per-sample parameter smoothing:** Use `juce::SmoothedValue<float>` to interpolate parameters over time. Typical smoothing time: 10-50ms.
- **Per-sample coefficient update:** Recalculate filter coefficients for every sample, using the smoothed parameter value. This is more expensive but essential for resonant filters where coefficient discontinuities are very audible.
- Alternatively, process the block in sub-blocks of 1-8 samples with interpolated coefficients. This is a middle ground between per-block and per-sample.
- For the Three Sisters specifically: FREQ and QUALITY need per-sample smoothing. SPAN can likely use per-block with small blocks (8-16 samples) since it's a less sensitive parameter.

**Detection:** Move a knob quickly while audio is playing. Audible clicking/buzzing = zipper noise. Zoom into the waveform at parameter change points -- discontinuities will be visible.

**Phase:** DSP implementation phase. Build smoothing into the parameter system from the start.

**Confidence:** HIGH -- standard audio plugin requirement.

---

### Pitfall 7: JUCE Makefile/CMake Build System Misconfiguration

**What goes wrong:** The Makefile-based build doesn't properly invoke JUCE's CMake build system, resulting in missing plugin formats, wrong bundle structure, or linking failures. Common issues: JUCE not found, AU/VST3 wrappers not built, plugin not installed to correct paths.

**Why it happens:** JUCE's build system has evolved. The old Projucer-based workflow generated Xcode projects directly. The modern workflow uses CMake with `juce_add_plugin()`. Wrapping this in a Makefile requires understanding which CMake targets to build and where outputs go.

**Consequences:** `make` succeeds but produces an incomplete or incorrectly structured plugin bundle. AU wrapper missing. VST3 built but not a valid bundle. Plugin loads in one DAW but not another.

**Prevention:**
- **Use JUCE's CMake API correctly:**
  ```cmake
  juce_add_plugin(ThreeSisters
      PLUGIN_MANUFACTURER_CODE Whms
      PLUGIN_CODE 3Sis
      FORMATS AU VST3
      PRODUCT_NAME "Three Sisters"
      IS_SYNTH FALSE
      NEEDS_MIDI_INPUT FALSE
      NEEDS_MIDI_OUTPUT FALSE
      IS_MIDI_EFFECT FALSE
      COPY_PLUGIN_AFTER_BUILD TRUE)
  ```
- **`COPY_PLUGIN_AFTER_BUILD TRUE`** is critical -- it copies the built plugin to the system plugin directories so the DAW can find it.
- **Makefile should wrap CMake, not replace it:**
  ```makefile
  build:
      cmake -B build -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release
      cmake --build build --target ThreeSisters_AU ThreeSisters_VST3
  ```
- **JUCE as a subdirectory:** Add JUCE as a git submodule and use `add_subdirectory(JUCE)` in CMakeLists.txt. Do not try to install JUCE system-wide.
- **Plugin codes:** `PLUGIN_MANUFACTURER_CODE` must be exactly 4 characters. `PLUGIN_CODE` must be exactly 4 characters. Both must be unique. These are critical for AU identification.

**Detection:** `auval -a | grep ThreeSisters` returns nothing. Plugin directory (`~/Library/Audio/Plug-Ins/`) doesn't contain the built plugin. CMake configure step warns about missing formats.

**Phase:** Build system setup phase (first phase).

**Confidence:** MEDIUM -- JUCE's CMake API is well-documented but the specifics of wrapping it in a Makefile depend on the exact JUCE version (7.x).

---

### Pitfall 8: Cascaded SVF State Coupling Errors

**What goes wrong:** When cascading two SVFs to get 24dB/oct (4-pole) response, the filters interact incorrectly. The second SVF's resonance character is wrong, or the combined response doesn't match the expected 4-pole shape. Self-oscillation behavior of cascaded filters differs dramatically from a single SVF.

**Why it happens:** Cascading two independent 2-pole SVFs does NOT produce the same response as a single 4-pole filter. The resonance (Q) of each stage must be set differently to achieve a Butterworth, Chebyshev, or other target response. Additionally, the Three Sisters hardware likely uses a specific inter-stage coupling that affects the feedback path and resonance character.

**Consequences:** The filter doesn't sound like the hardware. Self-oscillation behavior is wrong -- either too aggressive (oscillates at low Q settings) or too tame (doesn't oscillate even at max Q). The spectral shape of crossover mode is wrong.

**Prevention:**
- **Study the Three Sisters circuit:** The hardware uses specific inter-stage feedback topology. The resonance feedback likely wraps around the entire cascade, not around each individual SVF.
- **Global vs. local feedback:** For cascaded SVFs with self-oscillation, the resonance feedback should typically go from the output of the second SVF back to the input of the first SVF (global feedback). Two independently resonant SVFs will behave very differently.
- **A/B test against hardware:** Since the user has the hardware module, record frequency sweeps and impulse responses at various Q settings and compare.
- **Start with a single SVF:** Get one filter stage sounding right first, then add the cascade.

**Detection:** Frequency response measurement doesn't match expected 24dB/oct slope. Self-oscillation amplitude or pitch doesn't match hardware. Resonance peak shape differs from hardware recordings.

**Phase:** DSP implementation phase, but this requires iterative refinement guided by A/B testing with hardware.

**Confidence:** MEDIUM -- the specific cascade topology of Three Sisters is not publicly documented in detail. The general principle of cascaded SVF coupling is well-understood.

---

### Pitfall 9: Plugin State Save/Restore Corruption

**What goes wrong:** Preset saving and restoring (via DAW session save/load) corrupts parameter values, causes crashes on reload, or silently changes the plugin's sound when reopening a project.

**Why it happens:** JUCE's `getStateInformation()` and `setStateInformation()` serialize/deserialize plugin state. If the serialization format changes between plugin versions, or if floating-point precision is lost during XML/binary serialization, the restored state doesn't match what was saved.

**Prevention:**
- Use `AudioProcessorValueTreeState` for parameter management -- it handles serialization automatically via `copyState()` and `replaceState()`.
- **Version your state format:** Include a version number in the serialized data so future versions can migrate old presets.
- **Test save/restore round-trip:** Save state, reload, verify all parameters match. Automate this test.
- **Don't serialize derived state:** Only serialize user-facing parameters, not internal DSP state (filter coefficients, etc.). Recalculate derived state on restore.

**Detection:** Open a saved project and the plugin sounds different. Parameter values in the UI don't match what was saved. `auval` reports state save/restore failures.

**Phase:** Plugin architecture phase. Use `AudioProcessorValueTreeState` from the start.

**Confidence:** HIGH -- this is standard JUCE development practice.

---

### Pitfall 10: Incorrect Nonlinear Saturation in Feedback Path

**What goes wrong:** The filter self-oscillates but the oscillation amplitude grows without bound (only stopped by floating-point infinity), or the self-oscillation waveform is a harsh square wave instead of a smooth sine.

**Why it happens:** Real analog circuits have inherent saturation from op-amp rails, transistor curves, and power supply limits. This nonlinearity naturally limits self-oscillation amplitude and shapes the waveform. A digital SVF has no such limits -- the feedback loop is perfectly linear and will grow without bound, or if clamped with a hard clipper, produces a harsh square wave.

**Consequences:** Self-oscillation either blows up (see Pitfall 1) or sounds nothing like the hardware. The Three Sisters is known for smooth, pure sine-wave self-oscillation -- getting this wrong ruins the core character.

**Prevention:**
- **Add soft saturation in the feedback path.** A `tanh()` function is the standard choice -- it smoothly limits amplitude while preserving the sine-like waveform character. Specifically:
  ```cpp
  // In the SVF feedback path:
  float saturated = std::tanh(feedback_signal * drive) / drive;
  ```
- **Tune the saturation amount** by A/B testing with hardware. Too little saturation = unstable. Too much = dull sound, oscillation dies too easily.
- The `tanh` computation can be expensive per-sample. Use a fast approximation (Pade approximant or polynomial) if CPU is a concern:
  ```cpp
  // Fast tanh approximation (accurate to ~0.001 for |x| < 4)
  float fast_tanh(float x) {
      float x2 = x * x;
      return x * (27.0f + x2) / (27.0f + 9.0f * x2);
  }
  ```
- **Calibrate oscillation amplitude:** Hardware Three Sisters self-oscillation produces a specific voltage level. Match this in the digital domain (normalize to a specific peak amplitude, e.g., 0.7 to 0.9 of full scale).

**Detection:** Self-oscillation waveform analysis -- should be close to a sine. FFT showing excessive harmonics indicates too-harsh saturation. Oscillation amplitude growing over time indicates insufficient saturation.

**Phase:** DSP implementation and tuning phase.

**Confidence:** HIGH -- soft saturation in self-oscillating digital filters is universally recommended in DSP literature.

---

## Minor Pitfalls

Mistakes that cause frustration or subtle issues but are fixable without major changes.

---

### Pitfall 11: AU Unique ID Collisions

**What goes wrong:** The AU plugin's 4-character type/subtype/manufacturer codes collide with another installed plugin, causing the DAW to confuse the two or refuse to load one.

**Prevention:**
- Choose unique `PLUGIN_MANUFACTURER_CODE` and `PLUGIN_CODE` in the JUCE CMake configuration.
- Check existing plugins with `auval -a` before finalizing codes.
- Use the AU type `aufx` (audio effect), not `aumu` (instrument) or `aumi` (MIDI processor).

**Phase:** Build system setup.

**Confidence:** HIGH.

---

### Pitfall 12: Buffer Size Assumptions

**What goes wrong:** Code assumes a fixed buffer size (e.g., 128 or 256 samples). Some DAWs vary buffer size between `processBlock()` calls, or report a maximum buffer size in `prepareToPlay()` but deliver smaller buffers.

**Prevention:**
- Never assume buffer size. Always use `buffer.getNumSamples()` in `processBlock()`.
- Allocate working buffers for the maximum size reported in `prepareToPlay()`, but iterate based on actual samples delivered.
- Ableton Live in particular can deliver non-power-of-two buffer sizes.

**Phase:** DSP implementation (from the start).

**Confidence:** HIGH.

---

### Pitfall 13: FREQ/SPAN Knob Interaction Causing Out-of-Range Cutoff

**What goes wrong:** FREQ sets a center frequency, SPAN pushes LOW and HIGH in opposite directions. At extreme FREQ + SPAN combinations, the calculated cutoff frequency goes below 0 Hz or above Nyquist, causing filter coefficient calculation to produce NaN or instability.

**Prevention:**
- Clamp calculated cutoff frequencies to a safe range: `[20 Hz, sampleRate / 2 - 100 Hz]` or similar.
- Use the `g = tan(pi * fc / fs)` formula which naturally handles high frequencies (g -> infinity as fc -> fs/2), but make sure to clamp before the `tan()` call to avoid overflow.
- Map knob ranges so that extreme FREQ + SPAN combinations cannot exceed safe bounds. This is a UI/parameter design decision.

**Phase:** DSP parameter mapping phase.

**Confidence:** HIGH -- standard frequency range clamping.

---

### Pitfall 14: Forgetting to Clear Filter State on Transport Reset

**What goes wrong:** When the DAW stops and restarts playback, or when looping, the filter retains its previous state. This causes a different sound at the beginning of each playback compared to a "cold start," making mixing inconsistent.

**Prevention:**
- Optionally clear filter states (set all state variables to 0) when the DAW transport resets. This can be detected in JUCE via `AudioPlayHead::getPosition()` and checking if the playhead position jumped backwards.
- However, for a filter effect (not a synth), aggressive state clearing can cause audible clicks. Consider a fast fade-out of state variables on transport reset rather than an instant zero.
- Some developers choose NOT to reset state, as it's more consistent with how hardware behaves (hardware filters don't reset when you press stop).

**Phase:** Polish phase.

**Confidence:** MEDIUM -- there's no consensus on the "right" behavior here. Hardware emulation suggests not resetting.

---

### Pitfall 15: Incorrect QUALITY Knob Mapping (Clockwise vs. Counterclockwise)

**What goes wrong:** The Three Sisters QUALITY knob has dual behavior: clockwise = resonance up to self-oscillation, counterclockwise = complementary/notch behavior. Implementing this as a simple linear 0-1 range misses the dual-behavior mapping entirely.

**Prevention:**
- Map the QUALITY parameter as a bipolar control: center = no resonance, right = increasing Q, left = complementary/notch.
- The "complementary" behavior likely involves phase-related manipulation or filter mixing -- it's not just negative Q. Research the specific Three Sisters circuit behavior for counterclockwise QUALITY.
- Consider using two separate internal parameters (resonance amount, notch amount) driven by a single knob position.

**Phase:** DSP parameter design and tuning phase.

**Confidence:** MEDIUM -- the exact counterclockwise behavior of Three Sisters QUALITY is not extensively documented online. Hardware A/B testing will be essential.

---

## Phase-Specific Warnings

| Phase Topic | Likely Pitfall | Mitigation |
|-------------|---------------|------------|
| Build system setup | Pitfall 7 (CMake/Makefile), Pitfall 11 (AU IDs), Pitfall 4 (codesigning) | Start with a minimal working plugin that loads in Ableton before writing any DSP. Verify auval passes with an empty processBlock. |
| DSP core (SVF) | Pitfall 1 (instability), Pitfall 3 (denormals), Pitfall 5 (sample rate), Pitfall 10 (saturation) | Use Cytomic/TPT SVF from day one. Add ScopedNoDenormals immediately. Test at 44.1k, 48k, 96k. |
| Filter cascade | Pitfall 8 (cascade coupling) | Global feedback topology. A/B test with hardware at various Q settings. |
| Parameter system | Pitfall 2 (thread safety), Pitfall 6 (zipper noise), Pitfall 9 (state save), Pitfall 13 (range clamping) | Use AudioProcessorValueTreeState + SmoothedValue. Clamp all derived frequencies. |
| FREQ/SPAN/QUALITY mapping | Pitfall 13 (out-of-range), Pitfall 15 (dual Q behavior) | Frequency clamping. Hardware A/B testing for QUALITY behavior. |
| Distribution | Pitfall 4 (notarization) | Set up signing in first build. Even for personal use, auval must pass. |

---

## Sources

- Vadim Zavalishin, "The Art of VA Filter Design" (2018) -- definitive reference on TPT SVF and analog emulation
- Andrew Simper / Cytomic, "SVF Technical Paper" (2013) -- the industry-standard SVF formulation used in most modern plugins
- JUCE documentation: AudioProcessor, AudioProcessorValueTreeState, ScopedNoDenormals (juce.com/docs)
- Apple Developer Documentation: notarytool, hardened runtime, Audio Unit validation
- JUCE Forum discussions on thread safety, denormals, AU validation (forum.juce.com)
- Will Pirkle, "Designing Audio Effect Plugins in C++" (2019) -- practical JUCE plugin development patterns

**Note:** Web search was unavailable during this research session. All findings are from training data. Core topics (SVF stability, JUCE thread safety, denormals, macOS codesigning) are mature and stable domains, so confidence remains MEDIUM-HIGH despite inability to verify against current sources. The one area with genuine uncertainty is the specific internal topology of the Three Sisters hardware -- this will require hardware A/B testing regardless of available documentation.
