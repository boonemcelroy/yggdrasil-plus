// Yggdrasil+ emulation
// YggdrasilDAC.h - the complete unit.
//
//   USB / S/PDIF input ........ samples in the host's own precision, never
//                               shortened; the source's clock is replaced by
//                               the unit's own (Adapticlock / Unison), so
//                               input jitter has no effect, as measured
//   DSP board (SHARC) ......... ClosedFormFilter, its soft version, or NOS;
//                               phase invert
//   Analog cards, L and R ..... LimCard or SingularCard
//   Chassis ................... mains residue, crosstalk
//   Body ...................... OutputBody, only when switched on
//   XLR output ................ back to the host rate through a linear-phase
//                               decimator, flat to 0.484 fs
//
// Format: one sample out for each sample in, at the same rate and in the same
// type. The rates and word lengths of the converters exist only in between.
//
// Levels: 0 dBFS in is 0 dBFS out (4 V rms at the unit's XLR outputs).
// Latency is the same for both models and in every mode.
//
// Soft filter, HD, Body and Master are additions of this project. With all
// four off, the output is that of the modelled unit.

#pragma once

#include <atomic>
#include <vector>

#include "Chassis.h"
#include "ClosedFormFilter.h"
#include "LimCard.h"
#include "OutputBody.h"
#include "Precision.h"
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

    // Additions. Master takes the place of HD while both are on. In NOS mode
    // there is no filter, so Soft filter does nothing.
    void setHd(bool on) { hd_.store(on, std::memory_order_relaxed); }
    void setSoftFilter(bool on) { soft_.store(on, std::memory_order_relaxed); }
    void setBody(bool on) { body_.store(on, std::memory_order_relaxed); }
    void setMaster(bool on) { master_.store(on, std::memory_order_relaxed); }

    // One or two channels in place. Mono drives both channels of the unit
    // and returns the left output. Before prepare() audio passes unchanged.
    void process(float* const* channels, int numChannels, int numSamples);
    void process(double* const* channels, int numChannels, int numSamples);

    int latencySamples() const { return latency_; }
    int oversampling() const { return L_; }
    double conversionRate() const { return convRate_; }
    double worstInl(int ch) const { return lim_[0][ch].worstInl(); }

private:
    template <typename Sample>
    void run(Sample* const* channels, int numChannels, int numSamples);
    // A voice is a model at a precision: Unit, Hd and Master of the LIM, then
    // of the Singular. Only the one playing runs, or two during a cross-fade.
    static constexpr int kPrecisions = 3, kVoices = 2 * kPrecisions;
    int wantedVoice() const;
    void runVoice(int voice, double left, double right, double out[2]);
    void resetVoice(int voice);

    double fs_ = 48000.0, convRate_ = 384000.0;
    int L_ = 8, latency_ = 0;
    bool prepared_ = false;

    ClosedFormFilter filter_[2];
    LimCard lim_[kPrecisions][2];
    SingularCard singular_[kPrecisions][2];
    Chassis chassis_[kVoices];
    OutputBody bodyStage_[2];
    DecimatingFir decimator_[2];

    std::atomic<int> model_ {0};
    std::atomic<bool> nos_ {false}, invert_ {false}, hd_ {false}, soft_ {false}, body_ {false}, master_ {false};

    int active_ = 0;            // voice now playing
    int fadeLeft_ = 0, fadeLength_ = 1; // conversions left in a voice change
    int fadeFrom_ = 0;
    double softMix_ = 0.0, bodyMix_ = 0.0, nosMix_ = 0.0, polarity_ = 1.0, step_ = 1.0;
};

} // namespace yggdrasil
