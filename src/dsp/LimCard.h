// Yggdrasil+ emulation
// LimCard.h - one channel of the "Less Is More" analog card (photographed
// card: Yggy-Analog-3.02, SA2059).
//
//   digital     16-bit words from LimRequantizer, true and complement
//   U9, U10     2 x DAC8812, one ladder per polarity ............ LimConverter
//   VR node     buffered reference (U4/U5)
//   I/V         on-chip Rfb 5 kOhm with C40/C41 ................. one pole
//   R20-R24 +   multiple-feedback differential filter around an
//   3 WIMAs     LME49724 fully differential op amp .............. two poles
//   R39/R40     XLR build-out, 75 Ohm
//
// Which parts are on the card and how they connect is read from Schiit's
// photograph. Their values are not legible: they are chosen to meet the
// published response (-1 dB at 200 kHz) and level (4 V rms). See
// docs/BOARD.md and circuit/lim_analog.cir.

#pragma once

#include <cmath>
#include <cstdint>

#include "DAC8812.h"
#include "Decimate.h"
#include "Filters.h"

namespace yggdrasil {

struct LimValues {
    double vref = 10.0;            // V, DAC8812 data-sheet test condition
    double rfb = 5000.0;           // on-chip
    double civ = 75e-12;           // C40, C41
    double rin = 1000.0;           // R20-R23, 2.00 k each, two per leg in parallel
    double rf = 1910.0;            // R24 and its twin
    double rs = 499.0;             // series resistors into the op amp
    double cmid = 2.0 * 470e-12;   // centre WIMA across the pair, per-leg equivalent
    double cfb = 150e-12;          // the two outer WIMAs

    double ivPole() const { return 1.0 / (2.0 * kPi * rfb * civ); }
    double f0() const { return 1.0 / (2.0 * kPi * std::sqrt(rf * rs * cmid * cfb)); }
    double q() const { return 2.0 * kPi * f0() * cmid / (1.0 / rin + 1.0 / rf + 1.0 / rs); }
    double gain() const { return rf / rin; }
};

// Settings of the two emulated cards. chipSeed comes from tools/fit_lim;
// the rest is set so that the unit repeats Schiit's August 2021 report.
struct LimCalibration {
    uint64_t chipSeed;
    double gainDb;              // channel match
    double a2;                  // second-order term of the reference/output stage
    double referenceNoiseDb;    // 20 kHz bandwidth, relative to the signal
    double cardNoiseDb;         // 20 kHz bandwidth, re 0 dBFS
};

inline const LimCalibration& limCalibration(int ch) {
    static const LimCalibration cal[2] = {
        {16493u, 0.0, 0.0, -104.8, -114.2},
        {10007u, -0.011, 0.0, -102.3, -114.2},
    };
    return cal[ch];
}

class LimCard {
public:
    static constexpr int kRatio = 4;            // analog simulation steps per conversion
    static constexpr double kDigitalLevel = 0.3; // 0 dBFS as a fraction of DAC full scale (inferred)
    static constexpr double kOffsetLsb = 6.0;    // static word offset (inferred)

    void prepare(double convRate, int factor, int ch) {
        const LimCalibration& cal = limCalibration(ch);
        const LimValues v;
        DAC8812Spread spread;
        spread.glitchLsbSamples = 25.0;
        spread.glitchAsymmetry = 0.25;
        dac_.build(cal.chipSeed, spread, convRate);
        requantizer_.prepare(0x4C494Du + (uint64_t)ch);
        rng_.reseed(0x594731u + 17u * (uint64_t)ch);
        const double fsa = convRate * kRatio;
        iv_.setup(v.ivPole(), fsa);
        mfb_.setup(v.f0(), v.q(), fsa);
        CardDecimator::setup(fir_, kRatio, factor);
        a2_ = cal.a2;
        gain_ = std::pow(10.0, cal.gainDb / 20.0);
        const double perSample = std::sqrt(convRate / 40000.0) / std::sqrt(2.0);
        refNoise_ = std::pow(10.0, cal.referenceNoiseDb / 20.0) * std::sqrt(convRate / 40000.0);
        cardNoise_ = std::pow(10.0, cal.cardNoiseDb / 20.0) * perSample;
        // The unit's DC offset (8 mV and 4 mV in the report) is of no use in
        // a plugin: measure the converter's at rest and remove it.
        dc_ = 0.0;
        double sum = 0.0;
        constexpr int n = 8192;
        for (int i = 0; i < n; ++i) sum += dac_.convert(requantizer_.process(kOffsetLsb)) / kScale;
        dc_ = sum / n;
        reset();
    }

    void reset() {
        dac_.reset();
        requantizer_.reset();
        iv_.reset();
        mfb_.reset();
        fir_.reset();
    }

    // One conversion: x = 1 is 0 dBFS, same scale out.
    double process(double x) {
        double y = dac_.convert(requantizer_.process(x * kScale + kOffsetLsb)) / kScale - dc_;
        y *= gain_ * (1.0 + refNoise_ * rng_.fastGaussian());
        y += a2_ * y * y + cardNoise_ * rng_.fastGaussian();
        for (int i = 0; i < kRatio; ++i) fir_.push(mfb_.process(iv_.process(y))); // the DAC holds its output
        return fir_.compute();
    }

    double worstInl() const { return dac_.worstInl(); }

private:
    static constexpr double kScale = 32768.0 * kDigitalLevel;
    LimConverter dac_;
    LimRequantizer requantizer_;
    OnePoleLowpass iv_;
    SecondOrderLowpass mfb_;
    DecimatingFir fir_;
    Rng rng_;
    double a2_ = 0.0, gain_ = 1.0, refNoise_ = 0.0, cardNoise_ = 0.0, dc_ = 0.0;
};

} // namespace yggdrasil
