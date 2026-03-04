# Architecture Patterns

**Domain:** JUCE audio plugin (filter/DSP with minimal UI)
**Researched:** 2026-03-03
**Confidence:** MEDIUM (based on training data; JUCE's core architecture is stable and well-known, but specific API details should be verified against current JUCE 8 docs)

## Recommended Architecture

The Three Sisters plugin follows JUCE's standard plugin architecture with a clean separation between three layers: **parameter management** (host communication), **DSP engine** (filter topology), and **editor UI** (minimal controls). The DSP engine is the complex part -- everything else is standard JUCE boilerplate.

```
+----------------------------------------------------------+
|                     DAW Host (Ableton)                    |
+----------------------------------------------------------+
       |                    ^                    |
       | audio buffers      | audio buffers      | parameter state
       v                    |                    v
+----------------------------------------------------------+
|              ThreeSistersProcessor                        |
|              (juce::AudioProcessor)                       |
|                                                          |
|  +----------------------------------------------------+  |
|  |  AudioProcessorValueTreeState (APVTS)              |  |
|  |  - freq, span, quality, mode, outputSelect         |  |
|  +----------------------------------------------------+  |
|                          |                               |
|                          | smoothed param values          |
|                          v                               |
|  +----------------------------------------------------+  |
|  |  ThreeSistersEngine (pure DSP, no JUCE dependency) |  |
|  |                                                    |  |
|  |  +----------+  +----------+  +----------+         |  |
|  |  | SVFPair  |  | SVFPair  |  | SVFPair  |         |  |
|  |  |  (LOW)   |  | (CENTRE) |  |  (HIGH)  |         |  |
|  |  | svf1+svf2|  | svf1+svf2|  | svf1+svf2|         |  |
|  |  +----------+  +----------+  +----------+         |  |
|  |       |              |              |              |  |
|  |       v              v              v              |  |
|  |  +------------------------------------------+     |  |
|  |  |  Output Mixer / Selector                 |     |  |
|  |  +------------------------------------------+     |  |
|  +----------------------------------------------------+  |
|                          |                               |
|                          v                               |
|                   output buffer                          |
+----------------------------------------------------------+
       ^
       | parameter callbacks / listener
       |
+----------------------------------------------------------+
|              ThreeSistersEditor                           |
|              (juce::AudioProcessorEditor)                |
|                                                          |
|  FREQ knob | SPAN knob | QUALITY knob                   |
|  Mode toggle | Output selector                           |
+----------------------------------------------------------+
```

### Component Boundaries

| Component | Responsibility | Communicates With | JUCE Dependency |
|-----------|---------------|-------------------|-----------------|
| `ThreeSistersProcessor` | Host lifecycle, buffer routing, parameter declaration, state save/load | Host (via JUCE), Engine, Editor (creates it) | Yes -- subclasses `juce::AudioProcessor` |
| `AudioProcessorValueTreeState` (APVTS) | Parameter storage, undo/redo, host automation mapping, thread-safe access | Processor, Editor (via attachments) | Yes -- JUCE class |
| `ThreeSistersEngine` | All DSP computation, mode switching, output mixing | Processor (receives params, processes buffers) | **No** -- pure C++ math |
| `SVFPair` | Two cascaded SVF stages for one filter band | Engine (owned by) | **No** -- pure C++ math |
| `StateVariableFilter` | Single 2-pole SVF (lowpass, bandpass, highpass outputs simultaneously) | SVFPair (owned by) | **No** -- pure C++ math |
| `ThreeSistersEditor` | GUI knobs/toggles, visual feedback | Processor (via APVTS attachments) | Yes -- subclasses `juce::AudioProcessorEditor` |

### Data Flow

**Audio path (real-time thread, called per buffer):**

```
1. Host calls processBlock(AudioBuffer&, MidiBuffer&)
2. Processor reads smoothed parameter values from APVTS
3. Processor passes params + audio buffer to Engine.process()
4. Engine computes cutoff frequencies for each band:
   - LOW cutoff  = freq - span_offset
   - HIGH cutoff = freq + span_offset
   - CENTRE cutoff = freq (always)
5. Engine routes input through three SVFPairs based on mode:

   CROSSOVER MODE:
     input --> SVFPair_LOW   (take LP output)  --> low_out
     input --> SVFPair_CENTRE (take BP output) --> centre_out
     input --> SVFPair_HIGH  (take HP output)  --> high_out

   FORMANT MODE:
     input --> SVFPair_LOW   (take BP output)  --> low_out
     input --> SVFPair_CENTRE (take BP output) --> centre_out
     input --> SVFPair_HIGH  (take BP output)  --> high_out

6. Output selector chooses: LOW, CENTRE, HIGH, or ALL (sum)
7. Result written back to AudioBuffer
```

**Parameter path (message thread -> audio thread):**

```
1. User moves knob in Editor (or host sends automation)
2. APVTS updates parameter value (thread-safe, lock-free)
3. On next processBlock call, Processor reads current values
4. SmoothedValue objects interpolate to avoid zipper noise
5. Smoothed values passed to Engine per-sample
```

**State persistence path:**

```
Save: Host calls getStateInformation() -> Processor serializes APVTS to XML -> binary blob to host
Load: Host calls setStateInformation() -> Processor deserializes XML -> APVTS restores values
```

## Component Design Details

### StateVariableFilter (single SVF stage)

This is the atomic unit. Implements the topology-preserving transform (TPT) form of the SVF, which provides simultaneous lowpass, bandpass, and highpass outputs from a single computation.

```cpp
class StateVariableFilter {
public:
    void setCoefficients(double cutoffHz, double resonance, double sampleRate);
    void reset();

    // Process one sample, producing all three outputs simultaneously
    struct Outputs { float lp; float bp; float hp; };
    Outputs processSample(float input);

private:
    // TPT SVF state variables
    double s1 = 0.0;  // first integrator state
    double s2 = 0.0;  // second integrator state
    double g;          // frequency coefficient: tan(pi * fc / fs)
    double R2;         // damping: 2 * (1 - resonance), where resonance in [0,1]
    double h;          // 1 / (1 + R2*g + g*g)
};
```

**Why TPT form, not JUCE's built-in `dsp::StateVariableTPTFilter`:** JUCE's built-in SVF only outputs one filter type at a time (you choose LP, BP, or HP). The Three Sisters needs simultaneous access to LP, BP, and HP outputs from each SVF to switch behaviors per-mode. A custom SVF is necessary. The TPT formulation is numerically stable, does not suffer from coefficient quantization issues at high frequencies, and naturally supports self-oscillation when R2 approaches zero.

**Self-oscillation:** When `resonance >= 1.0`, `R2 <= 0`, and the filter becomes an oscillator. The TPT form handles this gracefully -- no special case needed. The filter rings at its cutoff frequency. For "filter pinging," a transient input excites this resonance.

### SVFPair (cascaded pair for one band)

Two SVFs in series to achieve the 24dB/oct (4-pole) slope needed in crossover mode, or used as a single 12dB/oct (2-pole) stage in formant mode.

```cpp
class SVFPair {
public:
    void setParameters(double cutoffHz, double resonance, double sampleRate);
    void reset();

    struct BandOutputs { float lp; float bp; float hp; };

    // In crossover mode, both SVFs are active (24dB/oct slope)
    // In formant mode, only first SVF is used (12dB/oct)
    BandOutputs processSample(float input, bool useBothStages);

private:
    StateVariableFilter svf1;
    StateVariableFilter svf2;
};
```

**Design note:** The `useBothStages` flag keeps the second SVF processing (to maintain state continuity) but controls whether its output is used. This avoids clicks when switching modes. Alternatively, both stages always run and mode selection happens at the output tap point, which is cleaner.

### ThreeSistersEngine (DSP core)

Owns the three SVFPairs and implements the routing topology. This class has **zero JUCE dependencies** -- it operates on raw float arrays and scalar parameters. This makes it independently testable.

```cpp
class ThreeSistersEngine {
public:
    void prepare(double sampleRate, int maxBlockSize);
    void reset();

    struct Parameters {
        float freqHz;       // center frequency in Hz (from FREQ knob)
        float span;         // spread amount (from SPAN knob, mapped to frequency ratio)
        float quality;      // -1.0 to +1.0 (negative = notch, positive = resonance)
        bool formantMode;   // false = crossover, true = formant
        int outputSelect;   // 0=LOW, 1=CENTRE, 2=HIGH, 3=ALL
    };

    // Process a stereo buffer in-place
    void process(float* leftChannel, float* rightChannel,
                 int numSamples, const Parameters& params);

private:
    SVFPair lowPair;
    SVFPair centrePair;
    SVFPair highPair;

    double sampleRate = 44100.0;

    // Per-sample parameter smoothing
    // (or use juce::SmoothedValue in the Processor and pass per-sample values)
    float computeLowCutoff(float freq, float span);
    float computeHighCutoff(float freq, float span);
    float mapQuality(float quality); // maps -1..+1 to resonance behavior
};
```

**QUALITY knob mapping:** The dual-behavior quality knob is the trickiest parameter mapping:
- Clockwise (0 to +1): Standard resonance increase. Maps to SVF resonance 0.0 to 1.0+. At ~0.95+ the filters self-oscillate.
- Counter-clockwise (0 to -1): Complementary/notch behavior. This is achieved by mixing the filter outputs to create notch characteristics -- essentially subtracting the bandpass from the input, or adjusting the SVF's damping to create a wider, complementary response.

**FREQ/SPAN mapping:** FREQ should use an exponential (volt-per-octave) mapping. SPAN pushes LOW and HIGH cutoffs symmetrically in opposite directions around FREQ, also on an exponential scale. So if FREQ = 1kHz and SPAN = 1 octave: LOW = 500Hz, HIGH = 2kHz.

### ThreeSistersProcessor (JUCE glue)

```cpp
class ThreeSistersProcessor : public juce::AudioProcessor {
public:
    ThreeSistersProcessor();
    ~ThreeSistersProcessor() override;

    // Lifecycle
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    // Editor
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    // State persistence
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // Plugin identity
    const juce::String getName() const override;
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    int getNumPrograms() override { return 1; }
    // ... other required overrides

    juce::AudioProcessorValueTreeState apvts;

private:
    ThreeSistersEngine engine;

    // Parameter smoothing
    juce::SmoothedValue<float> smoothedFreq;
    juce::SmoothedValue<float> smoothedSpan;
    juce::SmoothedValue<float> smoothedQuality;

    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
};
```

**Parameter layout (APVTS):**

| Parameter ID | Display Name | Range | Default | Skew | Notes |
|-------------|-------------|-------|---------|------|-------|
| `freq` | FREQ | 20-20000 Hz | 1000 | Logarithmic (skew ~0.2) | V/oct-style exponential |
| `span` | SPAN | 0-4 (octaves) | 1.0 | Linear | Symmetric spread |
| `quality` | QUALITY | -1.0 to 1.0 | 0.0 | Linear | Center = no resonance |
| `mode` | Mode | 0 or 1 | 0 | Choice | 0=crossover, 1=formant |
| `output` | Output | 0-3 | 3 | Choice | 0=L, 1=C, 2=H, 3=ALL |

### ThreeSistersEditor (minimal UI)

```cpp
class ThreeSistersEditor : public juce::AudioProcessorEditor {
public:
    ThreeSistersEditor(ThreeSistersProcessor&);
    ~ThreeSistersEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    ThreeSistersProcessor& processor;

    juce::Slider freqKnob, spanKnob, qualityKnob;
    juce::ComboBox modeSelector, outputSelector;

    // APVTS attachments (these connect UI to parameters, thread-safe)
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> freqAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> spanAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> qualityAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> outputAttachment;
};
```

## Patterns to Follow

### Pattern 1: JUCE-Free DSP Core

**What:** Keep all DSP math in classes with zero JUCE includes. The Engine, SVFPair, and StateVariableFilter classes use only standard C++ and `<cmath>`.

**When:** Always. This is the most important architectural decision.

**Why:**
- Unit-testable without JUCE test harness
- Portable to other frameworks later
- Faster compile times during DSP iteration
- Clearer separation of concerns

**Example:**
```cpp
// StateVariableFilter.h -- NO juce includes
#pragma once
#include <cmath>

class StateVariableFilter {
    // ... pure math
};
```

The Processor is the only place where JUCE meets DSP: it reads APVTS values, smooths them, and calls `engine.process()`.

### Pattern 2: Per-Sample Parameter Smoothing

**What:** Smooth parameter changes sample-by-sample to avoid zipper noise and clicks, especially on FREQ.

**When:** For all continuous parameters (freq, span, quality). Not needed for discrete switches (mode, output).

**Why:** Audio-rate frequency changes on a filter cause audible artifacts without smoothing. JUCE provides `SmoothedValue<float>` which uses multiplicative or linear interpolation.

**Example:**
```cpp
void ThreeSistersProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    // Set targets from current APVTS values
    smoothedFreq.setTargetValue(*apvts.getRawParameterValue("freq"));
    smoothedSpan.setTargetValue(*apvts.getRawParameterValue("span"));
    smoothedQuality.setTargetValue(*apvts.getRawParameterValue("quality"));

    auto* left = buffer.getWritePointer(0);
    auto* right = buffer.getWritePointer(1);

    for (int i = 0; i < buffer.getNumSamples(); ++i) {
        ThreeSistersEngine::Parameters p;
        p.freqHz = smoothedFreq.getNextValue();
        p.span = smoothedSpan.getNextValue();
        p.quality = smoothedQuality.getNextValue();
        p.formantMode = *apvts.getRawParameterValue("mode") > 0.5f;
        p.outputSelect = static_cast<int>(*apvts.getRawParameterValue("output"));

        engine.processSample(left[i], right[i], p);
    }
}
```

Note: Per-sample processing with per-sample parameter reads is correct here because filter frequency must be smoothed at audio rate. Block-based processing with sub-block parameter updates is an optimization that can come later if CPU is an issue.

### Pattern 3: APVTS for All Parameter State

**What:** Use `AudioProcessorValueTreeState` as the single source of truth for all plugin parameters.

**When:** Always in JUCE plugins. It is the modern standard (replaces the old `AudioProcessorParameter` approach).

**Why:**
- Thread-safe parameter access between audio and UI threads
- Automatic undo/redo support
- Simple state serialization (XML)
- Direct UI attachment (no manual listener code)
- Host automation works automatically

### Pattern 4: Stereo Processing via Dual Mono

**What:** Run two independent instances of the filter engine, one per channel. Or process true stereo (shared parameters, independent state).

**When:** For this plugin, use shared parameters with independent filter state per channel. Each channel gets its own set of SVF state variables, but the same cutoff/resonance parameters.

**Why:** Independent state prevents crosstalk artifacts. Shared parameters mean one set of knobs controls both channels identically, which is the expected behavior for a stereo insert effect.

```cpp
class ThreeSistersEngine {
    // Two sets of filter state, one per channel
    SVFPair lowPair[2];    // [0]=left, [1]=right
    SVFPair centrePair[2];
    SVFPair highPair[2];
};
```

## Anti-Patterns to Avoid

### Anti-Pattern 1: Using JUCE's Built-in dsp::StateVariableTPTFilter

**What:** Using `juce::dsp::StateVariableTPTFilter` from the JUCE DSP module for the Three Sisters filters.

**Why bad:** JUCE's SVF outputs only one filter type at a time (LP, BP, or HP -- you set the type, then process). Three Sisters needs simultaneous access to all three outputs from each SVF to implement mode switching and the crossover topology. You would need three separate JUCE SVF instances per band (one for LP, one for BP, one for HP), tripling the computation and causing phase inconsistencies between outputs.

**Instead:** Write a custom TPT SVF that returns all three outputs from a single computation. The math is straightforward (about 15 lines of code for the core).

### Anti-Pattern 2: Allocating Memory in processBlock

**What:** Using `new`, `std::vector::push_back`, `std::string`, or any allocating operation in the audio callback.

**Why bad:** Memory allocation can block on a mutex, causing audio glitches (dropouts, clicks). The audio thread has real-time constraints -- typically 1-5ms to process a buffer.

**Instead:** Pre-allocate everything in `prepareToPlay()`. Use stack-allocated arrays or pre-sized buffers. The SVF state is just a few doubles per filter -- no dynamic allocation needed.

### Anti-Pattern 3: Locks Between Audio and UI Threads

**What:** Using `std::mutex` or `juce::CriticalSection` to share data between `processBlock` (audio thread) and the editor (message thread).

**Why bad:** Priority inversion. If the UI thread holds a lock and the audio thread blocks waiting for it, you get an audio dropout.

**Instead:** APVTS handles this with lock-free atomics. For any additional data sharing (e.g., meter values for display), use `std::atomic<float>` or `juce::Atomic`.

### Anti-Pattern 4: Recomputing SVF Coefficients Every Sample Unnecessarily

**What:** Calling `tan()` and division for coefficient computation on every single sample even when parameters have not changed.

**Why bad:** `tan()` is expensive. At 96kHz stereo, that is 192,000 calls per second per filter, times 6 filters = 1.15 million `tan()` calls per second.

**Instead:** Only recompute coefficients when the frequency or resonance actually changes. Since we use `SmoothedValue`, the parameter changes every sample during transitions but holds steady otherwise. A simple dirty-flag or epsilon check saves significant CPU. Alternatively, use a fast `tan()` approximation -- a 3rd-order rational approximation is accurate enough for audio and 5-10x faster.

### Anti-Pattern 5: Processing Mono Then Upmixing

**What:** Processing one channel of audio, then copying the result to the other channel.

**Why bad:** Destroys stereo content from the input. If the DAW sends stereo audio, both channels should be filtered independently.

**Instead:** Independent filter state per channel (see Pattern 4 above).

## File Structure

```
Source/
  PluginProcessor.h         // ThreeSistersProcessor declaration
  PluginProcessor.cpp        // JUCE lifecycle, APVTS, processBlock
  PluginEditor.h             // ThreeSistersEditor declaration
  PluginEditor.cpp           // UI layout, knob attachments
  DSP/
    ThreeSistersEngine.h     // Engine declaration
    ThreeSistersEngine.cpp   // Routing topology, mode logic, output mixing
    SVFPair.h                // SVFPair declaration
    SVFPair.cpp              // Cascaded filter pair logic
    StateVariableFilter.h    // Single SVF declaration
    StateVariableFilter.cpp  // TPT SVF math
    ParameterMappings.h      // Freq/span/quality mapping functions
```

**Why this structure:**
- `Source/` is JUCE convention for plugin source files
- `DSP/` subdirectory isolates JUCE-free code
- Each filter abstraction level gets its own file
- `ParameterMappings.h` centralizes the V/oct math and quality curve -- these are pure functions, easily testable

## Build System Architecture

JUCE 7+ uses CMake as its official build system (Projucer is legacy). The project should use CMake with a thin Makefile wrapper for the user's `make` workflow.

```
CMakeLists.txt              // JUCE plugin target definition
Makefile                    // Thin wrapper: `make` -> cmake --build
JUCE/                       // JUCE as git submodule
Source/                     // Plugin source (structure above)
```

**CMakeLists.txt key structure:**

```cmake
cmake_minimum_required(VERSION 3.22)
project(ThreeSisters VERSION 1.0.0)

add_subdirectory(JUCE)

juce_add_plugin(ThreeSisters
    COMPANY_NAME "ThreeSisters"
    PLUGIN_MANUFACTURER_CODE Tsst
    PLUGIN_CODE Ts3s
    FORMATS VST3 AU
    PRODUCT_NAME "Three Sisters"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE
)

target_sources(ThreeSisters PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/DSP/ThreeSistersEngine.cpp
    Source/DSP/SVFPair.cpp
    Source/DSP/StateVariableFilter.cpp
)

target_compile_definitions(ThreeSisters PUBLIC
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_WEB_BROWSER=0
)

target_link_libraries(ThreeSisters
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
```

**Makefile wrapper:**

```makefile
BUILD_DIR := build

.PHONY: all clean configure

all: configure
	cmake --build $(BUILD_DIR)

configure:
	cmake -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=Release

clean:
	rm -rf $(BUILD_DIR)
```

## Suggested Build Order (Dependencies)

The component dependency graph determines what must be built and tested first:

```
Phase 1: StateVariableFilter
   |
   v
Phase 2: SVFPair (depends on StateVariableFilter)
   |
   v
Phase 3: ThreeSistersEngine (depends on SVFPair)
   |       - crossover mode routing
   |       - formant mode routing
   |       - parameter mappings (freq/span/quality)
   |
   v
Phase 4: ThreeSistersProcessor (depends on Engine)
   |       - APVTS parameter layout
   |       - processBlock integration
   |       - state save/load
   |
   v
Phase 5: ThreeSistersEditor (depends on Processor)
   |       - knobs + attachments
   |       - layout
   |
   v
Phase 6: Build system + packaging
          - CMake + Makefile
          - VST3/AU validation
          - Ableton Live testing
```

**Critical path note:** Phases 1-3 (DSP) are JUCE-free and can be developed and tested with a simple C++ test harness (or even a command-line program that processes WAV files). This means DSP development can begin before the full JUCE build pipeline is working. However, in practice, setting up the build system (Phase 6 items) first is wise so you have a working plugin shell to test in.

**Recommended actual build sequence:**

1. **Scaffold first:** Set up CMake + Makefile + JUCE submodule + empty Processor/Editor that builds and loads in Ableton (silent pass-through). This validates the entire toolchain.
2. **DSP bottom-up:** StateVariableFilter -> SVFPair -> Engine, each tested in isolation.
3. **Integration:** Wire Engine into Processor's processBlock.
4. **Parameters:** Add APVTS parameters, smoothing, and parameter mappings.
5. **UI last:** Add knobs and attachments. The plugin should be fully functional and testable via host automation before any UI exists.

## Scalability Considerations

| Concern | At 44.1kHz Stereo | At 96kHz Stereo | At 192kHz Stereo |
|---------|-------------------|-----------------|------------------|
| SVF stability | TPT form stable | TPT form stable | TPT form stable (this is its main advantage) |
| CPU per buffer | 6 SVFs x 2ch x 512 samples = ~6K iterations, trivial | ~13K iterations, still trivial | ~26K iterations, fine |
| Coefficient cost | Recompute on param change only | Same | Consider fast tan() approx |
| Buffer size | 64-2048 samples typical | Same | Same |
| Latency | Zero (no lookahead needed) | Zero | Zero |

The Three Sisters topology is computationally light. Six second-order SVFs is nothing for a modern CPU. Performance will not be a concern for this plugin.

## Sources

- JUCE AudioProcessor class documentation (training data, HIGH confidence -- core API stable since JUCE 5)
- JUCE AudioProcessorValueTreeState documentation (training data, HIGH confidence -- standard since JUCE 5)
- JUCE CMake build system (training data, MEDIUM confidence -- introduced in JUCE 6, refined in JUCE 7/8; verify exact CMake API against current JUCE docs)
- Vadim Zavalishin, "The Art of VA Filter Design" (TPT SVF reference, HIGH confidence -- this is the canonical reference for topology-preserving transform filters)
- Three Sisters hardware topology from PROJECT.md (user-provided, HIGH confidence)
- JUCE dsp::StateVariableTPTFilter limitations (training data, MEDIUM confidence -- verify if JUCE 8 added multi-output support)
