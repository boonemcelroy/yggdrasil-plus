// Yggdrasil+ emulation
// SingularCard.h - one channel of the Singular converter.
//
// Documented by Schiit: a 7-bit, 6 MHz delta-sigma modulator in a Xilinx
// FPGA drives a ladder of precision discrete resistors, hardware balanced,
// followed by a Nexus stage: differential, current feedback, fully discrete,
// class A, low loop gain. -1 dB at 170 kHz.
//
// Not published, inferred here:
//   * samples are held between the 352.8/384 kHz filter output and the
//     modulator (its droop, 0.046 dB at 20 kHz, equals the report's);
//   * third-order noise shaping (any order from 2 up is inaudible at 7 bits
//     and 6 MHz, so this has no effect on the audio band);
//   * the elements are picked in random order, which turns their tolerance
//     into white noise. 127 resistors with a spread of
//     0.05 % (1 sigma, so 0.1 % parts) give the white floor of
//     Schiit's report, and its drop of 1.5 dB under a full-scale signal.
//
// No photograph of this card has been published, as far as could be found.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "Decimate.h"
#include "Filters.h"
#include "Precision.h"
#include "Random.h"

namespace yggdrasil {

struct SingularCalibration {
    double gainDb;
    double a2, a3;           // Nexus transfer curve: y = x + a2 x^2 + a3 x^3
    double elementSigma;     // tolerance of one ladder element, 1 sigma
};

inline const SingularCalibration& singularCalibration(int ch) {
    // a2 = 2 H2, a3 = 4 H3 from the November 2025 report's harmonic levels.
    static const SingularCalibration cal[2] = {
        {0.0, 1.305e-6, 3.023e-5, 0.525e-3},
        {-0.004, 3.199e-6, 3.137e-5, 0.520e-3},
    };
    return cal[ch];
}

class SingularCard {
public:
    static constexpr int kRatio = 16;             // 5.6448 / 6.144 MHz
    static constexpr int kElements = 127;         // 7 bits, 128 levels
    static constexpr double kDigitalLevel = 0.8;  // 0 dBFS as a fraction of the ladder's range (inferred)
    static constexpr double kNexusPoleHz = 334.0e3;

    void prepare(double convRate, int factor, int ch, Precision precision) {
        precision_ = precision;
        const SingularCalibration& cal = singularCalibration(ch);
        gain_ = std::pow(10.0, cal.gainDb / 20.0);
        a2_ = cal.a2;
        a3_ = cal.a3;
        rng_.reseed(0x534E47u + 29u * (uint64_t)ch);
        nexus_.setup(kNexusPoleHz, convRate * kRatio);
        CardDecimator::setup(fir_, kRatio, factor);
        for (int n = 0; n <= kElements; ++n)
            ladderNoise_[n] = cal.elementSigma / kScale
                              * std::sqrt((double)n * (double)(kElements - n) / (double)kElements);
        reset();
    }

    void reset() {
        e1_ = e2_ = e3_ = bell_ = 0.0;
        nexus_.reset();
        fir_.reset();
    }

    // One conversion of both channels, x = 1 is 0 dBFS. They share the loop
    // only because a processor gets through two independent feedback loops in
    // little more time than one.
    static void process(SingularCard& left, SingularCard& right, const double in[2], double out[2]) {
        switch (left.precision_) {
            case Precision::Unit: run<Precision::Unit>(left, right, in); break;
            case Precision::Hd: run<Precision::Hd>(left, right, in); break;
            case Precision::Master: run<Precision::Master>(left, right, in); break;
        }
        out[0] = left.fir_.compute();
        out[1] = right.fir_.compute();
    }

private:
    template <Precision P>
    static void run(SingularCard& left, SingularCard& right, const double in[2]) {
        if (P == Precision::Master) {
            for (int i = 0; i < kRatio; ++i) {
                left.output(left.nexus_.process(in[0]) * left.gain_);
                right.output(right.nexus_.process(in[1]) * right.gain_);
            }
            return;
        }
        const double heldL = in[0] * kScale, heldR = in[1] * kScale;
        for (int i = 0; i < kRatio; ++i) {
            left.step<P>(heldL);
            right.step<P>(heldR);
        }
    }

    // The Nexus stage's curve, for Master: beyond +6 dBFS, further than the
    // unit can go, it stops growing.
    void output(double y) {
        const double c = std::min(std::max(y, -2.0), 2.0);
        fir_.push(y + c * c * (a2_ + a3_ * c));
    }

    template <Precision P>
    void step(double held) {
        const uint64_t r = rng_.next(); // 16 bits of dither, 48 bits of element noise
        // 7-bit quantiser with noise transfer function (1 - z^-1)^3. Rounds
        // with one LSB of dither; the 64 keeps the integer cast a floor.
        const double u = held - (3.0 * (e1_ - e2_) + e3_);
        const int code = (int)(u + (kHalf + 64.0) + (double)(int)(r & 0xFFFF) * (1.0 / 65536.0)) - 64;
        const int n = std::min(std::max(code, 0), kElements);
        const double level = (double)n - kHalf;
        const double e = level - u;
        e3_ = e2_;
        e2_ = e1_;
        e1_ = std::min(std::max(e, -1.5), 1.5); // overload: do not wind up
        // n of the 127 elements on, picked at random
        double random = bell(r >> 16);
        if (P == Precision::Hd) {
            // Each element's error is cancelled by its next use, which moves
            // the noise up out of the audio band.
            const double now = random;
            random -= bell_;
            bell_ = now;
        }
        const double ladder = level * (1.0 / kScale) + ladderNoise_[n] * random;
        const double y = nexus_.process(ladder) * gain_;
        fir_.push(y + y * y * (a2_ + a3_ * y));
    }

    // Sum of three 16-bit uniforms, scaled to unit variance.
    static double bell(uint64_t r) {
        const int sum = (int)(r & 0xFFFF) + (int)((r >> 16) & 0xFFFF) + (int)(r >> 32);
        return ((double)sum - 98302.5) * (1.0 / 32768.0);
    }

    static constexpr double kHalf = 0.5 * kElements;
    static constexpr double kScale = kHalf * kDigitalLevel;
    OnePoleLowpass nexus_;
    DecimatingFir fir_;
    Rng rng_;
    Precision precision_ = Precision::Unit;
    double e1_ = 0.0, e2_ = 0.0, e3_ = 0.0, bell_ = 0.0;
    double gain_ = 1.0, a2_ = 0.0, a3_ = 0.0;
    double ladderNoise_[kElements + 1] {};
};

} // namespace yggdrasil
