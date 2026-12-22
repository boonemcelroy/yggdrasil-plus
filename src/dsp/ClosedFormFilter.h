// Yggdrasil+ emulation
// ClosedFormFilter.h - the SHARC DSP board: Schiit's closed-form
// interpolation filter, or NOS mode.
//
// Documented by Schiit:
//   * it "retains the original samples, performing a true interpolation":
//     at the 8x rate, 7 new samples are placed between untouched originals;
//   * output at 352.8 / 384 kHz;
//   * passband 0.968 of Nyquist (against 0.907 for off-the-shelf filters);
//   * linear phase (Stereophile's impulse response of the 2014 unit).
//
// A linear-phase filter that keeps the original samples has to be an L-th
// band (Nyquist) filter: h[0] = 1 and h[kL] = 0. A windowed sinc with its
// cutoff at exactly fs/2 has that property, and is what is used here. With
// 256 taps per phase the transition band is the published 0.968 to 1.032 of
// Nyquist with 125 dB of rejection beyond it. Schiit's own coefficients are
// secret; the press quoted "18,000+ taps" at launch, which would narrow the
// transition further at the cost of 25 ms of latency.
//
// NOS mode bypasses the filter (YggdrasilDAC.cpp): each original is held for a full
// input period. The delay is the same, so switching does not shift the audio.

#pragma once

#include <vector>

#include "Filters.h"

namespace yggdrasil {

class ClosedFormFilter {
public:
    static constexpr int kTaps = 256;            // input samples spanned per phase
    static constexpr double kAttenuationDb = 125.0;

    static int factorFor(double fs) {
        if (fs <= 50000.0) return 8;
        if (fs <= 100000.0) return 4;
        if (fs <= 200000.0) return 2;
        return 1;
    }

    void prepare(int factor) {
        L_ = factor;
        const int half = kTaps / 2;
        const double beta = kaiserBeta(kAttenuationDb);
        const double i0b = besselI0(beta);
        phases_.assign((size_t)(L_ * kTaps), 0.0);
        for (int p = 1; p < L_; ++p) {
            double sum = 0.0;
            for (int k = 0; k < kTaps; ++k) {
                const double t = (double)(k - half) + (double)p / (double)L_; // in input samples
                const double r = t / (double)half;
                const double w = std::fabs(r) < 1.0 ? besselI0(beta * std::sqrt(1.0 - r * r)) / i0b : 0.0;
                const double s = std::sin(kPi * t) / (kPi * t);
                phases_[(size_t)(p * kTaps + k)] = s * w;
                sum += s * w;
            }
            for (int k = 0; k < kTaps; ++k) phases_[(size_t)(p * kTaps + k)] /= sum;
        }
        history_.assign((size_t)(2 * kTaps), 0.0);
        pos_ = 0;
    }

    void reset() {
        std::fill(history_.begin(), history_.end(), 0.0);
        pos_ = 0;
    }

    int delayHighRate() const { return kTaps / 2 * L_; }

    // One input sample in, L samples out. out[0] is always an original.
    void process(double x, double* out) {
        pos_ = (pos_ == 0) ? kTaps - 1 : pos_ - 1;
        history_[(size_t)pos_] = x;
        history_[(size_t)(pos_ + kTaps)] = x;
        const double* h = &history_[(size_t)pos_];
        out[0] = h[kTaps / 2];
        for (int p = 1; p < L_; ++p)
            out[p] = dot(&phases_[(size_t)(p * kTaps)], h, kTaps);
    }

private:
    int L_ = 8, pos_ = 0;
    std::vector<double> phases_, history_;
};

} // namespace yggdrasil
