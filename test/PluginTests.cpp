#include <catch2/catch_test_macros.hpp>
#include "../src/PluginProcessor.h"

TEST_CASE("Processor instantiates", "[processor]") {
    ThreeSistersProcessor processor;
    REQUIRE(processor.getName() == "Three Sisters");
}

TEST_CASE("Processor accepts stereo layout", "[processor]") {
    ThreeSistersProcessor processor;
    // Verify stereo I/O configuration
    REQUIRE(processor.getTotalNumInputChannels() == 2);
    REQUIRE(processor.getTotalNumOutputChannels() == 2);
}

TEST_CASE("Processor reports zero latency", "[processor]") {
    ThreeSistersProcessor processor;
    REQUIRE(processor.getLatencySamples() == 0);
}

TEST_CASE("Processor reports zero tail", "[processor]") {
    ThreeSistersProcessor processor;
    REQUIRE(processor.getTailLengthSeconds() == 0.0);
}
