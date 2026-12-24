// Yggdrasil+ emulation
// DAC8812.h - Texas Instruments DAC8812, dual 16-bit multiplying R-2R DAC.
//
// Data sheet (TI SBAS349F):
//   * two current-steering R-2R ladders, each with its own reference pin and
//     a matching 5 kOhm feedback resistor for an external I/V op amp;
//   * INL +/-1 LSB (C grade) or +/-2 LSB (B grade); DNL +/-1 LSB;
//   * major-carry glitch 5 nV-s; settling 0.5 us to +/-0.0015 %;
//   * reference multiplying THD -105 dB; output noise 12 nV/sqrt(Hz).
//
// Model of one ladder, per conversion:
//   1. the weight of each of the 16 bits, with a fixed error;
//   2. glitch charge that depends on which bits switched on and which off.
// Errors are fixed per chip. LimUnit.h holds the seeds of the emulated ones,
// chosen by tools/fit_lim against Schiit's own lab report.

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "Random.h"

namespace yggdrasil {

struct DAC8812Spread {
    double msbErrorLsb = 0.6;        // 1 sigma weight error of the top bit
    double errorExponent = 0.5;      // error of bit k ~ (weight ratio)^exponent
    double glitchLsbSamples = 12.0;  // charge of a full-scale switching event at 384 kHz
    double glitchAsymmetry = 0.05;   // on/off mismatch; only this part survives
    double gainErrorSigma = 0.0002;  // +/-0.75 mV typ at a 10 V reference, trimmed pair
};

// One ladder as built: what each bit adds, in LSBs.
struct DAC8812Ladder {
    static constexpr int kBits = 16;
    std::array<double, kBits> error {}, on {}, off {};
    double gain = 1.0;

    void build(uint64_t seed, const DAC8812Spread& s, double convRate) {
        Rng rng(seed);
        // Charge per event is fixed, so its average over a conversion
        // period scales with the rate.
        const double charge = s.glitchLsbSamples * convRate / 384000.0;
        for (int k = 0; k < kBits; ++k) {
            const double rel = std::ldexp(1.0, k - (kBits - 1));
            error[(size_t)k] = s.msbErrorLsb * std::pow(rel, s.errorExponent) * rng.gaussian();
            const double asym = s.glitchAsymmetry * (1.0 + 0.5 * rng.gaussian());
            on[(size_t)k] = charge * rel * (1.0 + asym);
            off[(size_t)k] = charge * rel * (1.0 - asym);
        }
        gain = 1.0 + s.gainErrorSigma * rng.gaussian();
    }

    // Largest end-point integral non-linearity, in LSBs.
    double worstInl() const {
        double all = 0.0;
        for (double e : error) all += e;
        // Bit errors add independently, so the extremes are the sum of the
        // positive and of the negative deviations from the end-point line.
        double up = 0.0, down = 0.0;
        for (int k = 0; k < kBits; ++k) {
            const double d = error[(size_t)k] - all * std::ldexp(1.0, k) / 65535.0;
            (d > 0.0 ? up : down) += d;
        }
        return std::fmax(up, -down);
    }
};

// The four ladders of one channel: two DAC8812s, each driven with the word on
// half A and its complement on half B ("dual hardware balanced"). Where one
// half switches a bit on, the other switches it off, so the four can be added
// up bit by bit beforehand and looked up a byte at a time.
class LimConverter {
public:
    void build(uint64_t seed, const DAC8812Spread& s, double convRate) {
        for (int i = 0; i < 4; ++i) half_[i].build(seed * uint64_t {0x9E3779B97F4A7C15} + (uint64_t)i * uint64_t {0xC2B2AE3D27D4EB4F}, s, convRate);
        std::array<double, 16> bit {}, on {}, off {};
        offset_ = 0.0;
        for (int i = 0; i < 4; ++i) {
            const DAC8812Ladder& h = half_[i];
            const bool complement = (i & 1) != 0;
            const double g = 0.25 * h.gain;
            for (size_t k = 0; k < 16; ++k) {
                const double weight = g * (std::ldexp(1.0, (int)k) + h.error[k]);
                bit[k] += weight; // the complement half subtracts the bits that are off
                if (complement) offset_ -= weight;
                on[k] += complement ? g * h.off[k] : g * h.on[k];
                off[k] += complement ? g * h.on[k] : g * h.off[k];
            }
        }
        fill(bit, bit_);
        fill(on, on_);
        fill(off, off_);
        reset();
    }
    void reset() { prev_ = 0x8000; }

    // Signed 16-bit word in, differential output in LSBs of one ladder.
    double convert(int32_t word) {
        const uint32_t code = (uint32_t)(word + 32768);
        const uint32_t up = code & ~prev_, down = prev_ & ~code;
        prev_ = code;
        return look(bit_, code) + offset_ + look(on_, up) - look(off_, down);
    }
    // The same word on a converter that has settled: no switching glitch.
    double settled(int32_t word) const { return look(bit_, (uint32_t)(word + 32768)) + offset_; }

    double worstInl() const {
        double w = 0.0;
        for (auto& h : half_) w = std::fmax(w, h.worstInl());
        return w;
    }

private:
    using Table = std::array<std::array<double, 256>, 2>;

    static void fill(const std::array<double, 16>& bits, Table& t) {
        for (int byte = 0; byte < 2; ++byte)
            for (int v = 0; v < 256; ++v) {
                double sum = 0.0;
                for (int b = 0; b < 8; ++b)
                    if ((v >> b) & 1) sum += bits[(size_t)(byte * 8 + b)];
                t[(size_t)byte][(size_t)v] = sum;
            }
    }
    static double look(const Table& t, uint32_t bits) { return t[0][bits & 0xFF] + t[1][(bits >> 8) & 0xFF]; }

    DAC8812Ladder half_[4];
    Table bit_ {}, on_ {}, off_ {};
    double offset_ = 0.0;
    uint32_t prev_ = 0x8000;
};

// Master: the converter's bending of the signal as a continuous curve, free of
// steps. It is the settled ladder error averaged over neighbouring words, as
// dither would, and read between words by interpolation.
class LimCurve {
public:
    void build(const LimConverter& dac, double restWord) {
        std::vector<double> error((size_t)kWords);
        for (int i = 0; i < kWords; ++i) error[(size_t)i] = dac.settled(i - 32768) - (double)(i - 32768);
        std::vector<double> bell((size_t)(2 * kReach + 1));
        for (int k = -kReach; k <= kReach; ++k) bell[(size_t)(k + kReach)] = std::exp(-0.5 * (double)(k * k) / (kSigma * kSigma));
        curve_.assign((size_t)kWords, 0.0);
        for (int i = 0; i < kWords; ++i) {
            double sum = 0.0, weight = 0.0;
            for (int k = std::max(-kReach, -i); k <= std::min(kReach, kWords - 1 - i); ++k) {
                sum += bell[(size_t)(k + kReach)] * error[(size_t)(i + k)];
                weight += bell[(size_t)(k + kReach)];
            }
            curve_[(size_t)i] = sum / weight;
        }
        rest_ = 0.0;
        rest_ = at(restWord); // silence in is silence out
    }
    // Error in LSBs at any word. Constant beyond the converter's range.
    double at(double word) const {
        const double p = std::fmin(std::fmax(word + 32768.0, 0.0), (double)(kWords - 1) - 1e-6);
        const int i = (int)p;
        return curve_[(size_t)i] + (p - (double)i) * (curve_[(size_t)i + 1] - curve_[(size_t)i]) - rest_;
    }

private:
    static constexpr int kWords = 65536, kReach = 48;
    static constexpr double kSigma = 16.0;
    std::vector<double> curve_;
    double rest_ = 0.0;
};

// 24-bit (or longer) words to the DAC8812's 16 bits: TPDF dither and
// first-order error feedback. Schiit does not describe this step. It is
// inferred from the LIM's lab report, where a -140 dBFS tone is still
// reproduced linearly and the idle noise rises 6 dB per octave to 20 kHz.
class LimRequantizer {
public:
    void prepare(uint64_t seed) { rng_.reseed(seed); reset(); }
    void reset() { e_ = 0.0; }
    // HD: plain rounding with dither. The caller adds back what was rounded
    // away, dither included, so neither is left in the audio.
    int32_t round(double lsbs) {
        const double y = std::floor(lsbs + rng_.uniform() - rng_.uniform() + 0.5);
        return (int32_t)std::fmin(std::fmax(y, -32768.0), 32767.0);
    }
    int32_t process(double lsbs) {
        const double u = lsbs - e_;
        const double y = std::floor(u + rng_.uniform() - rng_.uniform() + 0.5);
        const double c = y < -32768.0 ? -32768.0 : (y > 32767.0 ? 32767.0 : y);
        e_ = c - u;
        if (e_ > 4.0 || e_ < -4.0) e_ = 0.0; // clipped: do not wind up
        return (int32_t)c;
    }

private:
    double e_ = 0.0;
    Rng rng_;
};

} // namespace yggdrasil
