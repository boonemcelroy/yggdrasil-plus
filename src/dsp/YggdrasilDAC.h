// Yggdrasil+ emulation
// YggdrasilDAC.h - the complete unit.
//
//   USB / S/PDIF input ........ samples in the host's own precision, never
//                               shortened; the source's clock is replaced by
//                               the unit's own (Adapticlock / Unison), so
//                               input jitter has no effect, as measured
//   DSP board (SHARC) ......... ClosedFormFilter, or NOS; phase invert
//   Analog cards, L and R ..... LimCard or SingularCard
//   Chassis ................... mains residue, crosstalk
//   XLR output ................ back to the host rate through a linear-phase
//                               decimator, flat to 0.484 fs
//
// Format: one sample out for each sample in, at the same rate and in the same
// type. The rates and word lengths of the converters exist only in between.
//
// Levels: 0 dBFS in is 0 dBFS out (4 V rms at the unit's XLR outputs).
// Latency is the same for both models and in NOS mode.

#pragma once

#include <atomic>
#include <vector>

#include "Chassis.h"
#include "ClosedFormFilter.h"
#include "LimCard.h"
#include "SingularCard.h"

namespace yggdrasil {

class YggdrasilDAC {
public:
    // Call before processing and whenever the sample rate changes. The
    // switches keep their positions.
    void prepare(double sampleRate);
    void reset();

    // The unit's own switches. Safe to call from any thread; changes are
    // cross-faded over a few milliseconds.
    void setModel(Model m) { model_.store((int)m, std::memory_order_relaxed); }
    void setNos(bool on) { nos_.store(on, std::memory_order_relaxed); }
    void setPhaseInvert(bool on) { invert_.store(on, std::memory_order_relaxed); }

    // One or two channels in place. Mono drives both channels of the unit
    // and returns the left output. Before prepare() audio passes unchanged.
    void process(float* const* channels, int numChannels, int numSamples);
    void process(double* const* channels, int numChannels, int numSamples);

    int latencySamples() const { return latency_; }
    int oversampling() const { return L_; }
    double conversionRate() const { return convRate_; }
    double worstInl(int ch) const { return lim_[ch].worstInl(); }

private:
    template <typename Sample>
    void run(Sample* const* channels, int numChannels, int numSamples);
    void runCard(Model m, double left, double right, double out[2]);
    void resetCard(Model m);

    double fs_ = 48000.0, convRate_ = 384000.0;
    int L_ = 8, latency_ = 0;
    bool prepared_ = false;

    ClosedFormFilter filter_[2];
    LimCard lim_[2];
    SingularCard singular_[2];
    Chassis chassis_[2];
    DecimatingFir decimator_[2];

    std::atomic<int> model_ {0};
    std::atomic<bool> nos_ {false}, invert_ {false};

    int active_ = 0;            // model now playing
    int fadeLeft_ = 0, fadeLength_ = 1; // conversions left in a model change
    int fadeFrom_ = 0;
    double nosMix_ = 0.0, polarity_ = 1.0, step_ = 1.0;
};

} // namespace yggdrasil
