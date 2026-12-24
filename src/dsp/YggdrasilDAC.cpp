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
        bodyStage_[ch].prepare(convRate_);
        for (int p = 0; p < kPrecisions; ++p) {
            lim_[p][ch].prepare(convRate_, L_, ch, (Precision)p);
            singular_[p][ch].prepare(convRate_, L_, ch, (Precision)p);
        }
    }
    for (int p = 0; p < kPrecisions; ++p) {
        chassis_[p].prepare(convRate_, Model::Lim, (Precision)p);
        chassis_[kPrecisions + p].prepare(convRate_, Model::Singular, (Precision)p);
    }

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

int YggdrasilDAC::wantedVoice() const {
    const int precision = master_.load(std::memory_order_relaxed) ? (int)Precision::Master
                          : hd_.load(std::memory_order_relaxed)   ? (int)Precision::Hd
                                                                  : (int)Precision::Unit;
    return model_.load(std::memory_order_relaxed) * kPrecisions + precision;
}

void YggdrasilDAC::resetVoice(int voice) {
    const int p = voice % kPrecisions;
    for (int ch = 0; ch < 2; ++ch) {
        if (voice < kPrecisions) lim_[p][ch].reset();
        else singular_[p][ch].reset();
    }
    chassis_[voice].reset();
}

void YggdrasilDAC::reset() {
    for (auto& f : filter_) f.reset();
    for (auto& d : decimator_) d.reset();
    for (auto& b : bodyStage_) b.reset();
    for (int v = 0; v < kVoices; ++v) resetVoice(v);
    active_ = wantedVoice();
    softMix_ = soft_.load(std::memory_order_relaxed) ? 1.0 : 0.0;
    bodyMix_ = body_.load(std::memory_order_relaxed) ? 1.0 : 0.0;
    fadeLeft_ = 0;
    nosMix_ = nos_.load(std::memory_order_relaxed) ? 1.0 : 0.0;
    polarity_ = invert_.load(std::memory_order_relaxed) ? -1.0 : 1.0;
}

void YggdrasilDAC::runVoice(int voice, double left, double right, double out[2]) {
    const int p = voice % kPrecisions;
    if (voice < kPrecisions) {
        out[0] = lim_[p][0].process(left);
        out[1] = lim_[p][1].process(right);
    } else {
        const double in[2] = {left, right};
        SingularCard::process(singular_[p][0], singular_[p][1], in, out);
    }
    chassis_[voice].process(out[0], out[1]);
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
    const double softTarget = soft_.load(std::memory_order_relaxed) ? 1.0 : 0.0;
    const double bodyTarget = body_.load(std::memory_order_relaxed) ? 1.0 : 0.0;
    const int wanted = wantedVoice();
    if (wanted != active_ && fadeLeft_ == 0) {
        fadeFrom_ = active_;
        active_ = wanted;
        fadeLeft_ = fadeLength_;
        resetVoice(active_);
    }

    if (bodyTarget > 0.0 && bodyMix_ == 0.0)
        for (auto& b : bodyStage_) b.reset();

    // The converters stop at their own full scale. The limit here is far above
    // it and only keeps broken input (NaN, infinity) out of the filters. Master
    // has no full scale, so its limit is higher still (+60 dBFS).
    const double limit = wanted % kPrecisions == (int)Precision::Master ? 1000.0 : 16.0;
    auto clean = [limit](Sample x) {
        const double v = std::isfinite(x) ? (double)x : 0.0;
        return std::min(std::max(v, -limit), limit);
    };

    double high[2][8], soft[2][8];
    for (int i = 0; i < numSamples; ++i) {
        const double in[2] = {clean(channels[0][i]), clean(channels[numChannels > 1 ? 1 : 0][i])};
        for (int ch = 0; ch < 2; ++ch) filter_[ch].process(in[ch], high[ch]);
        const bool useSoft = softTarget > 0.0 || softMix_ > 0.0;
        if (useSoft)
            for (int ch = 0; ch < 2; ++ch) filter_[ch].processSoft(soft[ch]);
        for (int p = 0; p < L_; ++p) {
            softMix_ += std::min(std::max(softTarget - softMix_, -step_), step_);
            nosMix_ += std::min(std::max(nosTarget - nosMix_, -step_), step_);
            polarity_ += std::min(std::max(polarityTarget - polarity_, -2.0 * step_), 2.0 * step_);
            double x[2];
            for (int ch = 0; ch < 2; ++ch) {
                const double filtered = useSoft ? high[ch][p] + softMix_ * (soft[ch][p] - high[ch][p]) : high[ch][p];
                x[ch] = polarity_ * (filtered + nosMix_ * (high[ch][0] - filtered));
            }

            double y[2];
            runVoice(active_, x[0], x[1], y);
            if (fadeLeft_ > 0) {
                // The new card's own filters need a moment before it is heard.
                const double t = 1.0 - (double)fadeLeft_ / (double)fadeLength_;
                const double g = std::min(1.0, std::max(0.0, 2.0 * t - 1.0));
                double old[2];
                runVoice(fadeFrom_, x[0], x[1], old);
                for (int ch = 0; ch < 2; ++ch) y[ch] = old[ch] + g * (y[ch] - old[ch]);
                --fadeLeft_;
            }
            if (bodyTarget > 0.0 || bodyMix_ > 0.0) {
                bodyMix_ += std::min(std::max(bodyTarget - bodyMix_, -0.25 * step_), 0.25 * step_); // 20 ms
                for (int ch = 0; ch < 2; ++ch) y[ch] += bodyMix_ * bodyStage_[ch].added(y[ch]);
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
