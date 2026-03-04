# Technology Stack

**Project:** Three Sisters (Eurorack filter emulation plugin)
**Researched:** 2026-03-03

## Recommended Stack

### Core Framework

| Technology | Version | Purpose | Why | Confidence |
|------------|---------|---------|-----|------------|
| JUCE | 8.0.12 | Audio plugin framework (VST3 + AU) | Industry standard for cross-format plugin development. Provides audio processing infrastructure, plugin format wrappers, parameter management, and GUI toolkit in one package. Latest stable release as of Dec 2024. | HIGH — verified via GitHub releases |
| C++ | C++17 | Language standard | JUCE 8 requires C++17 minimum (enforced at compile time). C++20 is detected and supported but not required. Stick with C++17 for maximum compatibility and because JUCE's own API is designed around C++17 idioms. No benefit from C++20 features for this project scope. | HIGH — verified via juce_CompilerSupport.h |

### Build System

| Technology | Version | Purpose | Why | Confidence |
|------------|---------|---------|-----|------------|
| CMake | >= 3.22 | Build system generator | JUCE 8 uses CMake as its official build system. The `juce_add_plugin()` CMake function handles all format-specific target generation (VST3, AU, Standalone). Projucer is legacy/deprecated for new projects. | HIGH — verified via JUCE CMakeLists.txt |
| Makefile | — | Build wrapper | Thin Makefile that invokes CMake configure + build. Gives the user `make`, `make clean`, `make install` without needing to remember CMake flags. The Makefile is a convenience layer, not a replacement for CMake. | HIGH — standard pattern |
| Xcode CLT | Xcode 26.2 (installed) | Compiler + SDKs | Apple Clang 17.0.0 is installed. JUCE requires macOS 11.1 SDK minimum (Xcode 12.4+). Current install far exceeds this. No need for full Xcode IDE — command line tools suffice for CMake builds. | HIGH — verified on this machine |

### DSP Libraries

| Technology | Version | Purpose | Why | Confidence |
|------------|---------|---------|-----|------------|
| juce_dsp module | (bundled with JUCE 8) | DSP building blocks | Provides `dsp::StateVariableTPTFilter` — a topology-preserving-transform state variable filter with lowpass, bandpass, highpass modes at 12dB/oct. This is the exact filter topology Three Sisters uses. Also provides `dsp::ProcessorChain`, `dsp::DryWetMixer`, oversampling, and SIMD utilities. | HIGH — verified via module header |
| Custom SVF implementation | — | Extended SVF with self-oscillation + dual-Q behavior | JUCE's built-in `StateVariableTPTFilter` handles basic SVF but the Three Sisters requires: (1) cascaded SVFs for 24dB/oct in crossover mode, (2) self-oscillation at high resonance, (3) bidirectional Q behavior (resonance vs complementary). The built-in filter will serve as a reference/starting point but a custom implementation is needed. | HIGH — architectural requirement |

### Testing

| Technology | Version | Purpose | Why | Confidence |
|------------|---------|---------|-----|------------|
| Catch2 | v3.x (latest 3.7+) | Unit test framework | Header-only C++ test framework widely used in JUCE projects. Integrates cleanly with CMake via `FetchContent`. Good for testing DSP math (filter coefficients, frequency response, self-oscillation thresholds) in isolation from the plugin host. | MEDIUM — based on ecosystem conventions |
| JUCE AudioProcessorGraph / test harness | (bundled) | Integration testing | JUCE provides `AudioProcessor::processBlock()` which can be called directly in tests without a DAW. Create test buffers, process them, verify output. No special test host needed for basic validation. | HIGH — JUCE API design |
| pluginval | latest | Plugin validation | Open-source tool by Tracktion that validates VST3/AU plugins for crashes, silence, parameter threading issues. Run as post-build step. Standard practice for plugin QA. | MEDIUM — widely used but version unverified |

### macOS Toolchain

| Technology | Version | Purpose | Why | Confidence |
|------------|---------|---------|-----|------------|
| Apple Clang | 17.0.0 (installed) | C++ compiler | Ships with Xcode CLT. Fully supports C++17 and C++20. ARM64 native (Apple Silicon). No need for a separate compiler. | HIGH — verified on this machine |
| CMake | 4.1.2 (installed) | Build system | Already installed, far exceeds JUCE's 3.22 minimum requirement. | HIGH — verified on this machine |
| codesign | (system) | Code signing | macOS requires code signing for AU plugins to load in Logic/Ableton. VST3 plugins work unsigned for development. For personal use, ad-hoc signing (`codesign -s -`) is sufficient. Apple Developer ID only needed for distribution. | HIGH — macOS requirement |

## JUCE Modules to Include

The plugin needs these JUCE modules (specified via `target_link_libraries` in CMake):

| Module | Purpose | Required |
|--------|---------|----------|
| `juce::juce_audio_processors` | Plugin format handling (VST3, AU), AudioProcessor base class | Yes |
| `juce::juce_audio_utils` | Audio device management, plugin hosting utilities | Yes |
| `juce::juce_dsp` | DSP primitives — StateVariableTPTFilter, ProcessorChain, oversampling | Yes |
| `juce::juce_gui_basics` | GUI components for the plugin editor | Yes |
| `juce::juce_audio_basics` | Audio buffer types, MIDI message handling | Yes (transitive) |
| `juce::juce_core` | Core utilities, threading, file I/O | Yes (transitive) |
| `juce::juce_graphics` | 2D rendering for custom UI | Yes (transitive) |

Do NOT include: `juce_audio_formats` (not needed — no file I/O), `juce_opengl` (not needed for minimal UI), `juce_video`, `juce_analytics`, `juce_product_unlocking`.

## JUCE Integration Method

Use **git submodule** to pin JUCE at a specific commit/tag:

```bash
git submodule add https://github.com/juce-framework/JUCE.git lib/JUCE
cd lib/JUCE && git checkout 8.0.12
```

**Why submodule over FetchContent:** Reproducible builds. The JUCE source is always available locally, works offline, and the exact version is tracked in git. `FetchContent` downloads at configure time which is fragile and slow.

**Why not system-installed JUCE:** Plugin projects should pin their framework version. System-installed JUCE can change unexpectedly and break builds.

## Alternatives Considered

| Category | Recommended | Alternative | Why Not |
|----------|-------------|-------------|---------|
| Framework | JUCE 8 | iPlug2 | JUCE has larger community, better docs, more examples. iPlug2 is viable but smaller ecosystem. |
| Framework | JUCE 8 | DPF (DISTRHO Plugin Framework) | DPF is lighter but lacks JUCE's DSP module and GUI toolkit depth. |
| Build system | CMake (via Makefile wrapper) | Projucer | Projucer is JUCE's legacy IDE-project generator. CMake is the officially recommended path for JUCE 7+. Projucer generates IDE-specific projects (Xcode, VS) rather than portable build files. |
| Build system | CMake (via Makefile wrapper) | Raw Makefile | Building JUCE plugins without CMake requires manually compiling 50+ source files with correct flags, include paths, and framework linking. CMake's `juce_add_plugin()` handles all of this. A raw Makefile would be thousands of lines of unmaintainable build logic. |
| C++ standard | C++17 | C++20 | No benefit for this project. C++20 modules not supported by JUCE. Concepts and ranges are unnecessary for DSP code. Stick with what JUCE targets. |
| Testing | Catch2 v3 | GoogleTest | Both work fine. Catch2 is more common in the JUCE/audio community and has lighter integration (single header or FetchContent). GoogleTest is heavier and more enterprise-oriented. |
| DSP | Custom SVF + juce_dsp reference | Pure juce_dsp | JUCE's StateVariableTPTFilter is single-stage 12dB/oct without self-oscillation control. Three Sisters needs cascaded filters, self-oscillation, and dual-Q. Must extend or rewrite. |
| JUCE integration | Git submodule | CPM / FetchContent | Submodule is simpler, works offline, version is explicit in git history. FetchContent/CPM download at configure time. |

## CMake Project Structure

```
three-sisters/
  CMakeLists.txt          # Top-level: project, add_subdirectory(lib/JUCE), juce_add_plugin()
  Makefile                # Convenience: configure, build, clean, install targets
  lib/
    JUCE/                 # Git submodule pinned to 8.0.12
  src/
    PluginProcessor.h/cpp # AudioProcessor subclass
    PluginEditor.h/cpp    # AudioProcessorEditor subclass
    dsp/
      ThreeSistersDSP.h/cpp  # Custom filter topology
      SVFFilter.h/cpp        # Custom state variable filter with self-oscillation
  test/
    CMakeLists.txt        # Test target using Catch2
    TestSVF.cpp           # Unit tests for filter math
    TestProcessor.cpp     # Integration tests for full signal chain
```

## Minimal CMakeLists.txt Skeleton

```cmake
cmake_minimum_required(VERSION 3.22)
project(ThreeSisters VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_subdirectory(lib/JUCE)

juce_add_plugin(ThreeSisters
    COMPANY_NAME "ThreeSisters"
    PLUGIN_MANUFACTURER_CODE Trss
    PLUGIN_CODE Ts3s
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "Three Sisters"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE
)

target_sources(ThreeSisters PRIVATE
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/dsp/ThreeSistersDSP.cpp
    src/dsp/SVFFilter.cpp
)

target_compile_definitions(ThreeSisters PUBLIC
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    DONT_SET_USING_JUCE_NAMESPACE=1
)

target_link_libraries(ThreeSisters
    PRIVATE
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
```

## Makefile Wrapper Skeleton

```makefile
BUILD_DIR := build
CMAKE_FLAGS := -DCMAKE_BUILD_TYPE=Release

.PHONY: all configure build clean install debug

all: build

configure:
	cmake -B $(BUILD_DIR) -G "Unix Makefiles" $(CMAKE_FLAGS)

build: configure
	cmake --build $(BUILD_DIR) --parallel

debug:
	cmake -B $(BUILD_DIR) -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Debug
	cmake --build $(BUILD_DIR) --parallel

clean:
	rm -rf $(BUILD_DIR)

install: build
	@echo "Plugins built to $(BUILD_DIR)/ThreeSisters_artefacts/"
	@echo "VST3: ~/Library/Audio/Plug-Ins/VST3/"
	@echo "AU:   ~/Library/Audio/Plug-Ins/Components/"
```

## macOS-Specific Notes

### Plugin Install Locations
- **VST3:** `~/Library/Audio/Plug-Ins/VST3/ThreeSisters.vst3`
- **AU:** `~/Library/Audio/Plug-Ins/Components/ThreeSisters.component`

### Code Signing
- AU plugins MUST be signed to appear in Logic Pro and some Ableton configurations
- For personal/development use: `codesign --force --sign - path/to/plugin.component`
- Ad-hoc signing (the `-` identity) is sufficient for local use
- `COPY_PLUGIN_AFTER_BUILD TRUE` in CMake auto-copies to the system plugin folders
- After installing an AU, run `killall -9 AudioComponentRegistrar` to force re-scan

### Architecture
- Build for `arm64` (Apple Silicon) since the dev machine is ARM
- If universal binary needed: `CMAKE_OSX_ARCHITECTURES="arm64;x86_64"` — but not needed for personal use
- Deployment target: `CMAKE_OSX_DEPLOYMENT_TARGET=11.0` is reasonable (matches JUCE's SDK requirement)

## JUCE Licensing

JUCE uses a dual-license model:
- **AGPLv3**: Free for open-source projects (code must be open-sourced under compatible license)
- **Commercial licenses**: Required for closed-source commercial distribution
- **Personal/Educational**: The AGPLv3 license covers personal projects with no revenue. Since this is a personal plugin for the developer's own use, AGPLv3 is fine.

**Confidence:** MEDIUM — licensing details from training data, verify at juce.com/get-juce if distributing.

## Installation

```bash
# System dependencies (already installed on this machine)
# brew install cmake  # CMake 4.1.2 already present
# xcode-select --install  # Xcode CLT 26.2 already present

# Project setup
git submodule add https://github.com/juce-framework/JUCE.git lib/JUCE
cd lib/JUCE && git checkout 8.0.12 && cd ../..

# Build
make

# Or manually:
cmake -B build -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

## Sources

- JUCE GitHub releases page — confirmed v8.0.12 (Dec 16, 2024) as latest: https://github.com/juce-framework/JUCE/releases
- JUCE CMakeLists.txt — confirmed CMake 3.22 minimum, project version 8.0.12: https://github.com/juce-framework/JUCE/blob/master/CMakeLists.txt
- JUCE CMake API docs — `juce_add_plugin()` function and parameters: https://github.com/juce-framework/JUCE/blob/master/docs/CMake%20API.md
- JUCE AudioPlugin CMake example — format targets (AU, VST3, Standalone): https://github.com/juce-framework/JUCE/blob/master/examples/CMake/AudioPlugin/CMakeLists.txt
- juce_CompilerSupport.h — C++17 required, C++20 optional: https://github.com/juce-framework/JUCE/blob/master/modules/juce_core/system/juce_CompilerSupport.h
- juce_TargetPlatform.h — macOS 11.1 SDK minimum (Xcode 12.4+): https://github.com/juce-framework/JUCE/blob/master/modules/juce_core/system/juce_TargetPlatform.h
- juce_dsp module header — StateVariableTPTFilter, ProcessorChain, oversampling: https://github.com/juce-framework/JUCE/blob/master/modules/juce_dsp/juce_dsp.h
- StateVariableTPTFilter.h — 12dB/oct TPT SVF with lowpass/bandpass/highpass: https://github.com/juce-framework/JUCE/blob/master/modules/juce_dsp/processors/juce_StateVariableTPTFilter.h
- Local machine: Xcode 26.2, Apple Clang 17.0.0, CMake 4.1.2, arm64-apple-darwin25.2.0
