// Yggdrasil+ emulation
// Chassis.h - what the two channels share: mains residue and crosstalk.
//
// The supply (two EI transformers, input choke, shunt-regulated +/-24 V,
// local regulators) is drawn up in circuit/psu.cir. Its component values are
// partly inferred and the last step, how much of its ripple reaches the
// output, depends on wiring and layout that no document describes. The
// residue is therefore taken straight from the spectra of Schiit's lab
// reports, line by line, rather than from the circuit.

#pragma once

#include <cmath>

#include "Filters.h"
#include "Precision.h"

namespace yggdrasil {

enum class Model { Lim = 0, Singular = 1 };

struct ChassisCalibration {
    double hum[2][4];          // dBV at 60, 120, 180, 240 Hz, per channel; -200 = below the report's floor
    double fullScaleVrms;      // balanced
    double crosstalk10k[2];    // dB into this channel at 10 kHz
};

inline const ChassisCalibration& chassisCalibration(Model m) {
    static const ChassisCalibration cal[2] = {
        {{{-133.0, -123.0, -132.0, -137.0}, {-133.0, -127.0, -132.0, -137.0}}, 4.032, {-126.6, -119.2}},
        {{{-200.0, -110.0, -200.0, -200.0}, {-200.0, -117.0, -200.0, -200.0}}, 4.096, {-121.9, -116.3}},
    };
    return cal[(int)m];
}

class Chassis {
public:
    void prepare(double convRate, Model m, Precision precision) {
        const double level = precision == Precision::Master ? 0.0 : precision == Precision::Hd ? std::pow(10.0, -kHdQuieterDb / 20.0) : 1.0;
        const ChassisCalibration& c = chassisCalibration(m);
        const double w = 2.0 * kPi * 60.0 / convRate;
        cosW_ = std::cos(w);
        sinW_ = std::sin(w);
        for (int ch = 0; ch < 2; ++ch) {
            for (int k = 0; k < 4; ++k)
                hum_[ch][k] = c.hum[ch][k] <= -199.0 ? 0.0 : std::pow(10.0, c.hum[ch][k] / 20.0) / c.fullScaleVrms;
            for (double& h : hum_[ch]) h *= level;
            // Capacitive coupling: rises 6 dB per octave.
            couple_[ch] = std::pow(10.0, c.crosstalk10k[ch] / 20.0) * convRate / (2.0 * kPi * 10000.0);
        }
        reset();
    }

    void reset() {
        re_ = 1.0;
        im_ = 0.0;
        prev_[0] = prev_[1] = 0.0;
    }

    void process(double& left, double& right) {
        const double r = re_ * cosW_ - im_ * sinW_;
        im_ = re_ * sinW_ + im_ * cosW_;
        const double g = 1.5 - 0.5 * (r * r + im_ * im_); // keep the phasor on the unit circle
        re_ = r * g;
        im_ *= g;
        const double s1 = im_, s2 = 2.0 * im_ * re_, s3 = s1 * (3.0 - 4.0 * s1 * s1), s4 = 2.0 * s2 * (1.0 - 2.0 * im_ * im_);
        const double dl = left - prev_[0], dr = right - prev_[1];
        prev_[0] = left;
        prev_[1] = right;
        left += couple_[0] * dr + hum_[0][0] * s1 + hum_[0][1] * s2 + hum_[0][2] * s3 + hum_[0][3] * s4;
        right += couple_[1] * dl + hum_[1][0] * s1 + hum_[1][1] * s2 + hum_[1][2] * s3 + hum_[1][3] * s4;
    }

private:
    double cosW_ = 1.0, sinW_ = 0.0, re_ = 1.0, im_ = 0.0;
    double hum_[2][4] {}, couple_[2] {}, prev_[2] {};
};

} // namespace yggdrasil
