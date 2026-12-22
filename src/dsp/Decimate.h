// Yggdrasil+ emulation
// Decimate.h - brings the continuous-time card output back to the
// conversion rate, with a delay that is a whole number of conversions and
// the same for both models.

#pragma once

#include <algorithm>
#include <cmath>

#include "Filters.h"

namespace yggdrasil {

struct CardDecimator {
    static constexpr double kAttenuationDb = 130.0;
    // Widest passband needed, as a fraction of the conversion rate.
    static double passband(int factor) { return std::min(0.484 / (double)factor, 0.42); }
    static int delay(int factor) {
        const double transition = 1.0 - 2.0 * passband(factor);
        return (int)std::ceil((kAttenuationDb - 7.95) / (14.36 * transition) / 2.0);
    }
    // ratio: analog simulation samples per conversion.
    static void setup(DecimatingFir& fir, int ratio, int factor) {
        fir.setup(designKaiserLowpass(2 * delay(factor) * ratio + 1, 0.5 / (double)ratio, kaiserBeta(kAttenuationDb)));
    }
};

} // namespace yggdrasil
