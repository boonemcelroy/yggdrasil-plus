// Yggdrasil+ emulation
// OutputBody.h - the Body switch: warmth from a class A output stage.
//
// This is a voicing of our own. The real unit has no such stage.
//
//   * mostly second harmonic with some third, following the level as a real
//     stage does: at 0 dBFS and 1 kHz, H2 is at -50 dB and H3 at -64 dB, and
//     both fall as the music gets quieter;
//   * more of it below about 200 Hz, as with an output transformer;
//   * a low shelf of 0.6 dB below about 120 Hz.
//
// Above +12 dBFS the added harmonics stop growing, so peaks beyond full scale
// pass without clipping.

#pragma once

#include <algorithm>

#include "Filters.h"

namespace yggdrasil {

class OutputBody {
public:
    void prepare(double rate) {
        shelf_.setup(120.0, rate);
        weight_.setup(180.0, rate);
        dc_.setup(5.0, rate);
    }
    void reset() {
        shelf_.reset();
        weight_.reset();
        dc_.reset();
    }

    // What the stage adds to x.
    double added(double x) {
        const double w = std::min(std::max(x + kLowWeight * weight_.process(x), -kLimit), kLimit);
        const double curve = w * w * (kSecond - kThird * w);
        return curve - dc_.process(curve) + kShelf * shelf_.process(x);
    }

private:
    static constexpr double kSecond = 6.4e-3;    // H2 = kSecond / 2
    static constexpr double kThird = 2.5e-3;     // H3 = kThird / 4
    static constexpr double kLowWeight = 0.5;
    static constexpr double kShelf = 0.0715;     // +0.6 dB
    static constexpr double kLimit = 4.0;
    OnePoleLowpass shelf_, weight_, dc_;
};

} // namespace yggdrasil
