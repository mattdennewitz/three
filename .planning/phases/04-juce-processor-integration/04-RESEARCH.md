# Phase 4: JUCE Processor Integration - Research

**Researched:** 2026-03-04
**Domain:** JUCE AudioProcessor integration -- APVTS parameters, output selection, state persistence, sample rate consistency
**Confidence:** HIGH

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions
- Short crossfade (~5ms) when switching between LOW/CENTRE/HIGH/ALL outputs to prevent clicks
- Default output on load: ALL (user hears full filter character immediately)
- Output selector is automatable -- exposed as a discrete APVTS parameter for DAW automation lanes
- ALL output is simple sum (low + centre + high) -- authentic to hardware Three Sisters behavior, no normalization
- Dual mono processing -- two independent ThreeSistersEngine instances, one per channel
- Parameters are linked -- same FREQ/SPAN/QUALITY/MODE/OUTPUT values drive both engines
- Reset all filter state on prepareToPlay (clean start, no artifacts from stale state at wrong sample rate)
- Snap parameters to targets on prepareToPlay (no audible ramp from zero on first buffer)
- Short hardware names in DAW automation lanes: FREQ, SPAN, QUALITY, MODE, OUTPUT
- FREQ default: mid-range (~1kHz) -- immediately audible on most material
- SPAN default: moderate spread (~25%) -- three-band separation audible out of the box
- QUALITY default: neutral center (no resonance, no notch) -- safe starting point
- MODE default: crossover -- the classic Three Sisters topology
- Use JUCE AudioProcessorValueTreeState (APVTS) for automatic parameter management and serialization
- Include version number in saved state for future-proofing (v2 can detect and migrate v1 presets)
- Forward compatibility: ignore unknown parameters, load known ones, defaults for missing

### Claude's Discretion
- Exact crossfade implementation for output selector (e.g., equal-power vs. linear)
- APVTS parameter ID strings and internal naming conventions
- XML structure details for state serialization
- Sample rate correction approach for DSP-15 (frequency pre-warping, coefficient recalculation, etc.)
- Thread safety implementation details for parameter access

### Deferred Ideas (OUT OF SCOPE)
- Independent L/R parameters (separate FREQ/SPAN/QUALITY per channel) -- potential v2 feature
- User-visible warning on state version mismatch -- keep it simple for now
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|-----------------|
| INT-03 | Output selector switches between LOW, CENTRE, HIGH, or ALL (combined) output | APVTS AudioParameterChoice with 4 options, per-sample output selection with 5ms linear crossfade smoother, EngineOutput struct already provides all four outputs |
| INT-04 | Preset save/restore via JUCE getStateInformation/setStateInformation | APVTS copyState()/replaceState() pattern with XML serialization, version tag in XML for future migration |
| DSP-15 | Consistent sound across sample rates (44.1k, 48k, 88.2k, 96k, 192k) | TPT SVF already uses `g = tan(pi * freq / fs)` which provides automatic frequency pre-warping -- the existing engine design is inherently sample-rate-aware; only needs proper `prepare(sampleRate)` call in prepareToPlay |
</phase_requirements>

## Summary

This phase wires the completed ThreeSistersEngine into the JUCE AudioProcessor shell that already exists as a pass-through. The core work is: (1) creating an APVTS with 5 parameters (FREQ, SPAN, QUALITY, MODE, OUTPUT), (2) instantiating two ThreeSistersEngine instances for dual-mono stereo, (3) implementing a per-sample processBlock that reads parameters from atomic pointers and routes engine output through an output selector with crossfade, and (4) implementing state persistence via XML serialization.

A key finding is that DSP-15 (sample rate consistency) is largely already solved by the existing SVF implementation. The Cytomic TPT SVF uses `g = tan(pi * freq / fs)`, which is the bilinear transform pre-warping formula. This means the analog prototype frequency response is automatically mapped correctly to digital at any sample rate. The only action needed is calling `engine.prepare(sampleRate)` in prepareToPlay and resetting filter state -- both already specified in the locked decisions.

The APVTS parameter design should use normalized 0-1 ranges for FREQ, SPAN, and QUALITY to match the engine's internal interface directly, avoiding double-mapping complexity. MODE and OUTPUT are discrete choice parameters. All parameter values are read via `getRawParameterValue()` atomic pointers on the audio thread -- lock-free and realtime-safe.

**Primary recommendation:** Use APVTS with 0-1 normalized AudioParameterFloat for continuous params and AudioParameterChoice for discrete params, read via cached `std::atomic<float>*` pointers in processBlock. The engine's existing per-sample API maps directly.

## Standard Stack

### Core
| Library | Version | Purpose | Why Standard |
|---------|---------|---------|--------------|
| JUCE | 8.0.12 | AudioProcessor, APVTS, state persistence | Already in project as git submodule |
| ThreeSistersEngine | local | DSP processing (Phase 2-3 output) | Project's own engine, fully tested |
| Catch2 | 3.7.1 | Unit testing | Already in project via FetchContent |

### Supporting
| Library | Version | Purpose | When to Use |
|---------|---------|---------|-------------|
| juce::AudioProcessorValueTreeState | JUCE 8.0.12 | Thread-safe parameter management + serialization | All parameter handling |
| juce::AudioParameterFloat | JUCE 8.0.12 | Continuous parameter (FREQ, SPAN, QUALITY) | 0-1 normalized range |
| juce::AudioParameterChoice | JUCE 8.0.12 | Discrete parameter (MODE, OUTPUT) | String-array choices |
| juce::NormalisableRange | JUCE 8.0.12 | Parameter range definition | Defining parameter bounds |

### Alternatives Considered
| Instead of | Could Use | Tradeoff |
|------------|-----------|----------|
| 0-1 normalized FREQ param | Real Hz range (20-20000) with skew | Would need conversion layer between APVTS and engine; 0-1 matches engine directly, Phase 5 UI can add Hz display labels |
| AudioParameterChoice for MODE | AudioParameterBool | Choice is more extensible if more modes are added later; bool works for 2-state but is less clear |
| Linear crossfade for output | Equal-power crossfade | Linear is simpler, output selector switches between already-computed signals (not mixing uncorrelated sources), so equal-power's energy preservation benefit is minimal |

## Architecture Patterns

### Recommended Project Structure
```
src/
  PluginProcessor.h      # APVTS member, engine instances, param pointers
  PluginProcessor.cpp     # processBlock, state persistence, prepareToPlay
  PluginEditor.h          # Unchanged (Phase 5 scope)
  PluginEditor.cpp        # Unchanged (Phase 5 scope)
  dsp/
    ThreeSistersEngine.h  # Unchanged from Phase 3
    SVF.h                 # Unchanged from Phase 2
    ParameterSmoother.h   # Unchanged from Phase 2
    FilterPair.h          # Unchanged from Phase 2
```

### Pattern 1: APVTS Parameter Layout in Constructor
**What:** Define all parameters in a static function that returns a ParameterLayout, called from the processor constructor's initializer list.
**When to use:** Always -- separates parameter definition from processor logic.
**Example:**
```cpp
// Source: JUCE official tutorial + JUCE 8 API reference
static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"FREQ", 1}, "FREQ",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.0f), // continuous 0-1
        0.5f));  // ~1kHz via engine's V/Oct mapping

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"SPAN", 1}, "SPAN",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.0f),
        0.25f));  // moderate spread

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"QUALITY", 1}, "QUALITY",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.0f),
        0.5f));  // neutral center

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"MODE", 1}, "MODE",
        juce::StringArray{"Crossover", "Formant"},
        0));  // default: crossover

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"OUTPUT", 1}, "OUTPUT",
        juce::StringArray{"LOW", "CENTRE", "HIGH", "ALL"},
        3));  // default: ALL

    return layout;
}
```

### Pattern 2: Cached Atomic Parameter Pointers
**What:** Cache `std::atomic<float>*` pointers from `getRawParameterValue()` in the constructor. Read them in processBlock with `.load()` -- lock-free, realtime-safe.
**When to use:** Always for audio-thread parameter access.
**Example:**
```cpp
// In processor header -- member variables
std::atomic<float>* freqParam   = nullptr;
std::atomic<float>* spanParam   = nullptr;
std::atomic<float>* qualityParam = nullptr;
std::atomic<float>* modeParam   = nullptr;
std::atomic<float>* outputParam = nullptr;

// In constructor body, after APVTS initialization
freqParam    = apvts.getRawParameterValue("FREQ");
spanParam    = apvts.getRawParameterValue("SPAN");
qualityParam = apvts.getRawParameterValue("QUALITY");
modeParam    = apvts.getRawParameterValue("MODE");
outputParam  = apvts.getRawParameterValue("OUTPUT");
```

### Pattern 3: Per-Sample Processing Loop with Output Selection
**What:** Read APVTS params once per buffer (they don't change mid-buffer from automation at sample-level). Feed to engine per-sample. Apply output selection with crossfade.
**When to use:** In processBlock.
**Example:**
```cpp
// In processBlock
juce::ScopedNoDenormals noDenormals;

const float freq    = freqParam->load();
const float span    = spanParam->load();
const float quality = qualityParam->load();
const float mode    = modeParam->load();  // 0.0 or 1.0 from Choice
const int   output  = static_cast<int>(outputParam->load());  // 0=LOW,1=CENTRE,2=HIGH,3=ALL

// Set engine params (smoother handles per-sample interpolation)
for (auto& engine : engines) {
    engine.setFreq(freq);
    engine.setSpan(span);
    engine.setQuality(quality);
    engine.setMode(mode);
}

const int numSamples = buffer.getNumSamples();
for (int ch = 0; ch < 2; ++ch) {
    auto* channelData = buffer.getWritePointer(ch);
    for (int i = 0; i < numSamples; ++i) {
        auto out = engines[ch].process(channelData[i]);
        // outputSelector applies crossfade between old and new output
        channelData[i] = selectOutput(out, output, ch);
    }
}
```

### Pattern 4: Output Selector with Crossfade Smoother
**What:** Use a ParameterSmoother (already in project) to crossfade between the old and new output selection over ~5ms. When the output parameter changes, set new target; the smoother blends.
**When to use:** Output selection routing in processBlock.
**Recommendation:** Use per-output-channel gain smoothers (4 smoothers per stereo channel: one for LOW, CENTRE, HIGH, ALL). When output changes, set target gains: selected output = 1.0, others = 0.0. The smoother naturally crossfades.
**Example:**
```cpp
// 4 gain smoothers per channel (LOW, CENTRE, HIGH, ALL)
// On output change: set target 1.0 for selected, 0.0 for others
// Per sample: output = low*gainLow.next() + centre*gainCentre.next()
//           + high*gainHigh.next() + all*gainAll.next()
```

### Pattern 5: State Persistence with Version Tag
**What:** Save APVTS state as XML with a version attribute. On restore, check version, use replaceState().
**When to use:** getStateInformation / setStateInformation.
**Example:**
```cpp
void getStateInformation(juce::MemoryBlock& destData) override
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    xml->setAttribute("pluginVersion", 1);
    copyXmlToBinary(*xml, destData);
}

void setStateInformation(const void* data, int sizeInBytes) override
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName(apvts.state.getType()))
    {
        // Version check for future migration
        // int version = xml->getIntAttribute("pluginVersion", 1);
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
    }
}
```

### Anti-Patterns to Avoid
- **Calling APVTS.copyState() or replaceState() on audio thread:** Both use locks internally. Only call from message thread (getStateInformation/setStateInformation are called on message thread by host).
- **Double parameter smoothing:** The engine already has per-sample ParameterSmoother on all params. Do NOT add SmoothedValue or LinearSmoothedValue on top -- it would double the smoothing latency and make parameter changes sluggish.
- **Forgetting to snap parameters on prepareToPlay:** Without snapParameters(), the first buffer will hear parameters ramping from 0 to their targets, causing an audible sweep.
- **Using getParameter()/setParameter() instead of getRawParameterValue():** The old API is deprecated and not atomic. Always use getRawParameterValue() for audio-thread reads.
- **Reading AudioParameterChoice::getIndex() on audio thread:** This is NOT realtime-safe. Use getRawParameterValue() and cast to int.

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| Parameter management | Custom atomic params + serialization | JUCE APVTS | Thread-safe, handles undo, serialization, host integration automatically |
| State serialization | Custom binary format | APVTS copyState() + XML | Forward/backward compatible, human-readable for debugging, handles all edge cases |
| Parameter smoothing | New smoothing in processor | Engine's existing ParameterSmoother | Already per-sample exponential smoothing on all 4 engine params (~7ms time constant) |
| Output crossfade timing | Manual sample counter | ParameterSmoother (project's existing class) | Already handles convergence detection, snap-to-target, configurable time constant |

**Key insight:** The engine was designed from Phase 2 to be integrated into a JUCE processor. Its normalized 0-1 parameter interface, per-sample smoothing, EngineOutput struct with all four outputs, and prepare/reset/snap lifecycle all map directly to APVTS + processBlock patterns. The integration is intentionally thin glue code, not a translation layer.

## Common Pitfalls

### Pitfall 1: Forgetting to Reset Engines on Sample Rate Change
**What goes wrong:** prepareToPlay is called with a new sample rate but old SVF state (computed at old sample rate) produces clicks or wrong frequencies for the first few milliseconds.
**Why it happens:** Developer only calls prepare() but not reset() and snapParameters().
**How to avoid:** In prepareToPlay, always call: engine.prepare(sampleRate), engine.reset(), engine.snapParameters() -- in that order. Reset clears SVF state. Snap ensures smoothers are at target values immediately.
**Warning signs:** Audible pitch glide or click when switching sample rate in DAW.

### Pitfall 2: Output Selector Click on Parameter Change
**What goes wrong:** Switching from LOW to HIGH produces an audible click because the output value jumps discontinuously.
**Why it happens:** Direct switching without crossfade -- one sample is LOW output, next sample is HIGH output, creating a discontinuity.
**How to avoid:** Use gain smoothers on each output tap. When OUTPUT changes, smoothly ramp selected output's gain to 1.0 and others to 0.0 over ~5ms (~220 samples at 44.1k).
**Warning signs:** Clicks audible when automating the OUTPUT parameter.

### Pitfall 3: AudioParameterChoice Float Value Misinterpretation
**What goes wrong:** AudioParameterChoice stores its value as a normalized float (0.0 to 1.0 mapped across choices). Developers treat it as a direct integer index.
**Why it happens:** getRawParameterValue() returns a float even for choice params. With 4 choices, the values are 0.0, 0.333, 0.667, 1.0 (not 0, 1, 2, 3).
**How to avoid:** Use `static_cast<int>(std::round(param->load() * (numChoices - 1)))` or better, use `juce::roundToInt(param->load())` after ensuring the parameter's internal representation. Actually, JUCE normalizes Choice parameters so getRawParameterValue returns the actual index as a float (0.0f, 1.0f, 2.0f, 3.0f). This is because APVTS internally stores the denormalized value for Choice parameters.
**Warning signs:** Wrong output selected, especially for middle values.

### Pitfall 4: State Restoration Ordering
**What goes wrong:** setStateInformation is called before prepareToPlay. Parameters are restored but engine is not yet prepared.
**Why it happens:** Different hosts call these in different orders. Some restore state, then prepare. Others prepare, then restore.
**How to avoid:** prepareToPlay should always re-read current APVTS parameter values and set engine accordingly. Don't assume prepareToPlay happens before or after state restoration.
**Warning signs:** Wrong sound on project load in specific DAWs.

### Pitfall 5: Mode Parameter Mapping for Engine
**What goes wrong:** AudioParameterChoice "MODE" returns 0 or 1 as index, but engine.setMode() expects 0.0f for crossover and 1.0f for formant. Mapping seems trivial but if the choice has more than 2 items or the order changes, it breaks.
**Why it happens:** Tight coupling between parameter index and engine value.
**How to avoid:** With exactly 2 choices (Crossover=0, Formant=1), the float index from getRawParameterValue() maps directly to the engine's 0.0/1.0. Document this coupling clearly.
**Warning signs:** Wrong mode active, crossfade never settling.

## Code Examples

### Complete APVTS Construction
```cpp
// Source: JUCE 8.0.12 AudioProcessorValueTreeState API
// PluginProcessor.h
class ThreeSistersProcessor : public juce::AudioProcessor
{
public:
    ThreeSistersProcessor();
    // ... overrides ...

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    dsp::ThreeSistersEngine engines[2];  // dual mono (L, R)

    // Cached atomic pointers -- set once in constructor, read in processBlock
    std::atomic<float>* freqParam    = nullptr;
    std::atomic<float>* spanParam    = nullptr;
    std::atomic<float>* qualityParam = nullptr;
    std::atomic<float>* modeParam    = nullptr;
    std::atomic<float>* outputParam  = nullptr;

    // Output crossfade: 4 gain smoothers per channel
    dsp::ParameterSmoother outputGain[2][4];  // [channel][LOW/CENTRE/HIGH/ALL]
    int previousOutput = 3;  // Track for change detection

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ThreeSistersProcessor)
};
```

### prepareToPlay Implementation
```cpp
void ThreeSistersProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused(samplesPerBlock);

    const float fs = static_cast<float>(sampleRate);

    for (auto& engine : engines) {
        engine.prepare(fs);
        engine.reset();
    }

    // Read current parameter values and set on engines
    for (auto& engine : engines) {
        engine.setFreq(freqParam->load());
        engine.setSpan(spanParam->load());
        engine.setQuality(qualityParam->load());
        engine.setMode(modeParam->load());
        engine.snapParameters();
    }

    // Prepare output crossfade smoothers (~5ms)
    for (auto& ch : outputGain) {
        for (auto& g : ch) {
            g.prepare(5.0f, fs);
        }
    }

    // Snap output gains to current selection (no ramp on first buffer)
    int currentOutput = static_cast<int>(outputParam->load());
    for (int ch = 0; ch < 2; ++ch) {
        for (int o = 0; o < 4; ++o) {
            outputGain[ch][o].setTarget(o == currentOutput ? 1.0f : 0.0f);
            outputGain[ch][o].snapToTarget();
        }
    }
    previousOutput = currentOutput;
}
```

### processBlock Core Loop
```cpp
void ThreeSistersProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                          juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused(midiMessages);

    // Read parameters (atomic, lock-free)
    const float freq    = freqParam->load();
    const float span    = spanParam->load();
    const float quality = qualityParam->load();
    const float mode    = modeParam->load();
    const int   output  = static_cast<int>(outputParam->load());

    // Update engine targets (smoothers interpolate per-sample)
    for (auto& engine : engines) {
        engine.setFreq(freq);
        engine.setSpan(span);
        engine.setQuality(quality);
        engine.setMode(mode);
    }

    // Update output crossfade targets if output changed
    if (output != previousOutput) {
        for (int ch = 0; ch < 2; ++ch) {
            for (int o = 0; o < 4; ++o) {
                outputGain[ch][o].setTarget(o == output ? 1.0f : 0.0f);
            }
        }
        previousOutput = output;
    }

    const int numSamples = buffer.getNumSamples();

    for (int ch = 0; ch < 2; ++ch) {
        auto* data = buffer.getWritePointer(ch);
        for (int i = 0; i < numSamples; ++i) {
            auto out = engines[ch].process(data[i]);

            data[i] = out.low    * outputGain[ch][0].next()
                     + out.centre * outputGain[ch][1].next()
                     + out.high   * outputGain[ch][2].next()
                     + out.all    * outputGain[ch][3].next();
        }
    }
}
```

### State Persistence
```cpp
void ThreeSistersProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    xml->setAttribute("pluginVersion", 1);
    copyXmlToBinary(*xml, destData);
}

void ThreeSistersProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName(apvts.state.getType()))
    {
        // int version = xml->getIntAttribute("pluginVersion", 1);
        // Future: migration logic based on version
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
    }
    // Unknown/missing params get APVTS defaults (forward compatibility)
}
```

## State of the Art

| Old Approach | Current Approach | When Changed | Impact |
|--------------|------------------|--------------|--------|
| AudioProcessor::getParameter()/setParameter() | APVTS + getRawParameterValue() | JUCE 5.x | Old API deprecated; APVTS is the standard |
| float* from getRawParameterValue() | std::atomic<float>* from getRawParameterValue() | JUCE 5.4.6 | Thread-safe without explicit atomics |
| Manual XML state save | APVTS copyState()/replaceState() | JUCE 5.x | Automatic serialization of all managed params |
| ParameterID as String | ParameterID{String, versionHint} | JUCE 7+ | Version hint helps JUCE handle parameter layout changes |

**Deprecated/outdated:**
- `AudioProcessor::getParameter(int)` / `setParameter(int, float)`: Replaced by APVTS. Do not use.
- `float*` return from getRawParameterValue: Now returns `std::atomic<float>*` since JUCE 5.4.6.
- Manual parameter registration via `addParameter()`: APVTS handles this automatically.

## Open Questions

1. **Output crossfade during ALL selection**
   - What we know: ALL = low + centre + high. When switching FROM ALL to (e.g.) LOW, we crossfade. But ALL includes all three components, so the crossfade is effectively: `(low+centre+high) * fadeOut + low * fadeIn`.
   - What's unclear: Does the overlap period sound natural, or does the summing during crossfade produce a brief volume bump?
   - Recommendation: Implement linear crossfade first. If volume artifacts are audible, try equal-power or simply accept the brief transition as acceptable (it's only ~5ms). The linear approach is cleanest for signals that are already correlated (same source, different filter paths).

2. **ParameterID versionHint value**
   - What we know: JUCE 7+ ParameterID constructor takes a `versionHint` int. It helps JUCE manage parameter layout changes between versions.
   - What's unclear: What exact value to use for v1 of the plugin.
   - Recommendation: Use `1` for all parameters in v1. If parameters are added/removed in v2, increment to `2`.

## Sources

### Primary (HIGH confidence)
- [JUCE AudioProcessorValueTreeState class reference](https://docs.juce.com/master/classAudioProcessorValueTreeState.html) - Constructor, copyState(), replaceState(), getRawParameterValue() signatures
- [JUCE official APVTS tutorial](https://juce.com/tutorials/tutorial_audio_processor_value_tree_state/) - Parameter layout, state persistence patterns, processBlock integration
- [JUCE AudioParameterChoice class reference](https://docs.juce.com/master/classAudioParameterChoice.html) - Constructor signatures, discrete parameter handling
- [JUCE AudioParameterFloat class reference](https://docs.juce.com/master/classAudioParameterFloat.html) - NormalisableRange constructors
- Project source: `src/dsp/ThreeSistersEngine.h` - Engine API (prepare, setFreq, setSpan, setQuality, setMode, process, reset, snapParameters)
- Project source: `src/dsp/SVF.h` - TPT implementation with `g = tan(pi * freq / fs)` confirming automatic frequency pre-warping
- Project source: `src/PluginProcessor.h/.cpp` - Current pass-through shell to be modified
- Project source: `src/dsp/ParameterSmoother.h` - Reusable smoother for output crossfade

### Secondary (MEDIUM confidence)
- [JUCE forum: getRawParameterValue returns std::atomic](https://forum.juce.com/t/breaking-change-audioprocessorvaluetreestate-getrawparametervalue-now-returns-a-std-atomic-float-instead-of-a-float/38492) - Breaking change documentation
- [JUCE forum: sample rate change handling](https://forum.juce.com/t/can-sample-rate-change/40939) - prepareToPlay ordering behavior
- [Zavalishin TPT filter design](https://www.native-instruments.com/fileadmin/ni_media/downloads/pdf/VAFilterDesign_1.1.1.pdf) - Theoretical basis for TPT SVF sample rate independence

### Tertiary (LOW confidence)
- None -- all findings verified against official JUCE docs or project source.

## Metadata

**Confidence breakdown:**
- Standard stack: HIGH - JUCE 8.0.12 already in project, APVTS API verified against official docs
- Architecture: HIGH - Engine API, PluginProcessor shell, and ParameterSmoother all examined directly in source
- Pitfalls: HIGH - Based on official JUCE docs (thread safety warnings), project source analysis (parameter flow), and verified forum discussions

**Research date:** 2026-03-04
**Valid until:** 2026-04-04 (JUCE 8 is stable, patterns well-established)
