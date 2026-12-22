// Yggdrasil+ emulation
// YggdrasilDAC.cpp

#include "YggdrasilDAC.h"

#include <algorithm>
#include <cmath>

namespace yggdrasil {

void YggdrasilDAC::prepare(double sampleRate) {
    fs_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    L_ = ClosedFormFilter::factorFor(fs_);
    convRate_ = fs_ * (double)L_;
    for (int ch = 0; ch < 2; ++ch) {
        filter_[ch].prepare(L_);
        lim_[ch].prepare(convRate_, L_, ch);
        singular_[ch].prepare(convRate_, L_, ch);
    }
    chassis_[0].prepare(convRate_, Model::Lim);
    chassis_[1].prepare(convRate_, Model::Singular);

    const int cardDelay = CardDecimator::delay(L_);
    if (L_ > 1) {
        const double atten = 130.0;
        const double transition = (0.516 - 0.484) / (double)L_;
        const int wantedHalf = (int)std::ceil((atten - 7.95) / (14.36 * transition) / 2.0);
        const int m = (wantedHalf + cardDelay + L_ - 1) / L_;
        const auto h = designKaiserLowpass(2 * (m * L_ - cardDelay) + 1, 0.5 / (double)L_, kaiserBeta(atten));
        for (auto& d : decimator_) d.setup(h);
        latency_ = filter_[0].delayHighRate() / L_ + m;
    } else {
        for (auto& d : decimator_) d.setup({1.0});
        latency_ = filter_[0].delayHighRate() + cardDelay;
    }
    step_ = 1.0 / (0.005 * convRate_);
    fadeLength_ = std::max(1, (int)(0.020 * convRate_));
    prepared_ = true;
    reset();
}

void YggdrasilDAC::resetCard(Model m) {
    for (int ch = 0; ch < 2; ++ch) {
        if (m == Model::Lim) lim_[ch].reset();
        else singular_[ch].reset();
    }
    chassis_[(int)m].reset();
}

void YggdrasilDAC::reset() {
    for (auto& f : filter_) f.reset();
    for (auto& d : decimator_) d.reset();
    resetCard(Model::Lim);
    resetCard(Model::Singular);
    active_ = model_.load(std::memory_order_relaxed);
    fadeLeft_ = 0;
    nosMix_ = nos_.load(std::memory_order_relaxed) ? 1.0 : 0.0;
    polarity_ = invert_.load(std::memory_order_relaxed) ? -1.0 : 1.0;
}

void YggdrasilDAC::runCard(Model m, double left, double right, double out[2]) {
    if (m == Model::Lim) {
        out[0] = lim_[0].process(left);
        out[1] = lim_[1].process(right);
    } else {
        const double in[2] = {left, right};
        SingularCard::process(singular_[0], singular_[1], in, out);
    }
    chassis_[(int)m].process(out[0], out[1]);
}

void YggdrasilDAC::process(float* const* channels, int numChannels, int numSamples) {
    run(channels, numChannels, numSamples);
}

void YggdrasilDAC::process(double* const* channels, int numChannels, int numSamples) {
    run(channels, numChannels, numSamples);
}

template <typename Sample>
void YggdrasilDAC::run(Sample* const* channels, int numChannels, int numSamples) {
    if (!prepared_ || numChannels <= 0 || numSamples <= 0) return;
    const double nosTarget = nos_.load(std::memory_order_relaxed) ? 1.0 : 0.0;
    const double polarityTarget = invert_.load(std::memory_order_relaxed) ? -1.0 : 1.0;
    const int wanted = model_.load(std::memory_order_relaxed);
    if (wanted != active_ && fadeLeft_ == 0) {
        fadeFrom_ = active_;
        active_ = wanted;
        fadeLeft_ = fadeLength_;
        resetCard((Model)active_);
    }

    // The converters stop at their own full scale. The limit here is far above
    // it and only keeps broken input (NaN, infinity) out of the filters.
    auto clean = [](Sample x) {
        const double v = std::isfinite(x) ? (double)x : 0.0;
        return std::min(std::max(v, -16.0), 16.0);
    };

    double high[2][8];
    for (int i = 0; i < numSamples; ++i) {
        const double in[2] = {clean(channels[0][i]), clean(channels[numChannels > 1 ? 1 : 0][i])};
        for (int ch = 0; ch < 2; ++ch) filter_[ch].process(in[ch], high[ch]);
        for (int p = 0; p < L_; ++p) {
            nosMix_ += std::min(std::max(nosTarget - nosMix_, -step_), step_);
            polarity_ += std::min(std::max(polarityTarget - polarity_, -2.0 * step_), 2.0 * step_);
            double x[2];
            for (int ch = 0; ch < 2; ++ch)
                x[ch] = polarity_ * (high[ch][p] + nosMix_ * (high[ch][0] - high[ch][p]));

            double y[2];
            runCard((Model)active_, x[0], x[1], y);
            if (fadeLeft_ > 0) {
                // The new card's own filters need a moment before it is heard.
                const double t = 1.0 - (double)fadeLeft_ / (double)fadeLength_;
                const double g = std::min(1.0, std::max(0.0, 2.0 * t - 1.0));
                double old[2];
                runCard((Model)fadeFrom_, x[0], x[1], old);
                for (int ch = 0; ch < 2; ++ch) y[ch] = old[ch] + g * (y[ch] - old[ch]);
                --fadeLeft_;
            }
            for (int ch = 0; ch < 2; ++ch) decimator_[ch].push(y[ch]);
            if (p == 0) {
                channels[0][i] = (Sample)decimator_[0].compute();
                if (numChannels > 1) channels[1][i] = (Sample)decimator_[1].compute();
            }
        }
    }
}

} // namespace yggdrasil
