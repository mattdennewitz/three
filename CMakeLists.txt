cmake_minimum_required(VERSION 3.22)
project(Number3 VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_subdirectory(lib/JUCE)

juce_add_plugin(Number3
    COMPANY_NAME "Die stille Erde"
    BUNDLE_ID "com.diestilleerde.number3"
    PLUGIN_MANUFACTURER_CODE DsEr
    PLUGIN_CODE TDPr
    FORMATS VST3 AU
    PRODUCT_NAME "Number 3"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Filter
)

set(PLUGIN_SOURCES
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
)

target_sources(Number3 PRIVATE ${PLUGIN_SOURCES})
target_include_directories(Number3 PRIVATE ${CMAKE_SOURCE_DIR}/src)

target_compile_definitions(Number3 PUBLIC
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    DONT_SET_USING_JUCE_NAMESPACE=1
)

target_link_libraries(Number3
    PRIVATE
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_gui_basics
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# Testing (requires network on first configure to fetch Catch2)
include(FetchContent)
FetchContent_Declare(
    Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.7.1
)
FetchContent_MakeAvailable(Catch2)

set(DSP_TEST_SOURCES
    test/dsp/SVFTests.cpp
    test/dsp/ParameterSmootherTests.cpp
    test/dsp/FilterPairTests.cpp
    test/dsp/Number3EngineTests.cpp
)

add_executable(Number3Tests test/PluginTests.cpp ${DSP_TEST_SOURCES} ${PLUGIN_SOURCES})
target_include_directories(Number3Tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(Number3Tests PRIVATE
    Catch2::Catch2WithMain
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_gui_basics
    juce::juce_dsp
)
target_compile_definitions(Number3Tests PRIVATE
    $<TARGET_PROPERTY:Number3,COMPILE_DEFINITIONS>
)

include(CTest)
add_test(NAME Number3Tests COMMAND Number3Tests)
