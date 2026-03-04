// Cascaded 2x SVF for 4-pole (24dB/oct) filter response
// Exposes both stage outputs for flexible cascade routing in Phase 3
#pragma once

#include "SVF.h"

namespace dsp {

struct FilterPairOutput {
    FilterOutput stage1;
    FilterOutput stage2;
};

class FilterPair {
public:
    void prepare(float sampleRate) {
        (void)sampleRate;
        // TODO: implement
    }

    void setFrequency(float freqHz) {
        (void)freqHz;
        // TODO: implement
    }

    void setResonance(float Q) {
        (void)Q;
        // TODO: implement
    }

    FilterPairOutput process(float input) {
        (void)input;
        // TODO: implement -- returns zeros for now
        return {};
    }

    void reset() {
        // TODO: implement
    }

private:
    SVF stage1_;
    SVF stage2_;
};

} // namespace dsp
