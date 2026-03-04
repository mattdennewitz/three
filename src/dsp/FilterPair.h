// Cascaded 2x SVF -- feeds stage1 LP into stage2 for 4-pole (24dB/oct) lowpass at stage2.lp
// Exposes both stage outputs for flexible routing (e.g., HP cascade, bandpass taps)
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
        stage1_.prepare(sampleRate);
        stage2_.prepare(sampleRate);
    }

    void setFrequency(float freqHz) {
        stage1_.setFrequency(freqHz);
        stage2_.setFrequency(freqHz);
    }

    void setResonance(float Q) {
        stage1_.setResonance(Q);
        stage2_.setResonance(Q);
    }

    FilterPairOutput process(float input) {
        auto out1 = stage1_.process(input);
        auto out2 = stage2_.process(out1.lp);
        return { .stage1 = out1, .stage2 = out2 };
    }

    void reset() {
        stage1_.reset();
        stage2_.reset();
    }

private:
    SVF stage1_;
    SVF stage2_;
};

} // namespace dsp
