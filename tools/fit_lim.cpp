// Yggdrasil+ emulation
// fit_lim.cpp - picks the DAC8812s of the emulated LIM.
//
// Builds random pairs of data-sheet-conforming DAC8812s, measures each at
// 48 kHz input / 384 kHz conversion exactly as Schiit's APx555 report does,
// and ranks them by how closely they reproduce the report's two channels.
//
//   fit_lim headroom offset msbErr exponent glitch asymmetry count [seed]
//
// With a seed, prints that one unit in detail.

#include <algorithm>
#include <atomic>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <thread>
#include <vector>

#include "../src/dsp/DAC8812.h"
#include "../src/dsp/Filters.h"

using namespace yggdrasil;
using cplx = std::complex<double>;

static void fft(std::vector<cplx>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double ang = -2.0 * kPi / (double)len;
        std::vector<cplx> w(len / 2);
        for (size_t k = 0; k < len / 2; ++k) w[k] = std::polar(1.0, ang * (double)k);
        for (size_t i = 0; i < n; i += len)
            for (size_t k = 0; k < len / 2; ++k) {
                const cplx u = a[i + k], v = a[i + k + len / 2] * w[k];
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
            }
    }
}

constexpr int kN = 1 << 16;
constexpr double kFs = 384000.0;
// Coherent: 171 cycles, 1001.95 Hz
constexpr int kCycles = 171;

struct Result { double h[11] {}; double noise = 0.0, noiseA = 0.0, amp = 0.0; };

static double aWeight(double f) {
    const double f2 = f * f;
    const double r = 12194.0 * 12194.0 * f2 * f2 / ((f2 + 20.6 * 20.6) * std::sqrt((f2 + 107.7 * 107.7) * (f2 + 737.9 * 737.9)) * (f2 + 12194.0 * 12194.0));
    return r * r * 1.584893;
}

// All results in dB relative to a 0 dBFS sine.
static Result measure(LimConverter& dac, double dbfs, double headroom, double offset) {
    const double fsLsb = 32768.0 * headroom;
    const double a = dbfs < -190.0 ? 0.0 : fsLsb * std::pow(10.0, dbfs / 20.0);
    LimRequantizer q;
    q.prepare(99);
    dac.reset();
    std::vector<cplx> x((size_t)kN);
    for (int i = -256; i < kN; ++i) {
        const double v = dac.convert(q.process(a * std::sin(2.0 * kPi * kCycles * i / kN) + offset));
        if (i >= 0) x[(size_t)i] = v / fsLsb;
    }
    fft(x);
    Result r;
    const int top = (int)(20000.0 / kFs * kN);
    double n = 0.0, na = 0.0;
    for (int k = 4; k <= top; ++k) {
        const double p = std::norm(x[(size_t)k]) * 4.0 / ((double)kN * kN); // amplitude^2, 1 = 0 dBFS sine
        if (k % kCycles == 0) { if (k / kCycles <= 10) r.h[k / kCycles] = 10.0 * std::log10(p + 1e-30); continue; }
        n += p;
        na += p * aWeight(k * kFs / kN);
    }
    r.noise = 10.0 * std::log10(n + 1e-30);
    r.noiseA = 10.0 * std::log10(na + 1e-30);
    return r;
}

struct Target { double h[11]; double noise60; };
// Schiit APx report, Yggdrasil Less Is More, 26 Aug 2021, balanced output.
// noise60 is read from the -60 dBFS spectrum plot.
static const Target kTargets[2] = {
    {{0, 0, -125.82, -108.36, -126.44, -108.48, -124.53, -126.63, -125.84, -120.89, -126.20}, -93.0},
    {{0, 0, -121.21, -101.74, -115.61, -104.60, -122.88, -116.67, -119.95, -117.94, -119.56}, -98.5}};

static double score(const Result& r0, const Result& r60, const Target& t) {
    double s = 0.0;
    // H2 is left out unless it is too high: the reference's a2 term in
    // AnalogCards.h supplies the rest.
    if (r0.h[2] > t.h[2]) s += 3.0 * (r0.h[2] - t.h[2]);
    for (int h = 3; h <= 9; ++h) {
        const double m = std::max(r0.h[h], -127.0), g = std::max(t.h[h], -127.0);
        const double w = t.h[h] > -112.0 ? 3.0 : (t.h[h] > -119.0 ? 1.0 : 0.3);
        s += w * std::fabs(m - g);
    }
    return s + std::fabs(r60.noise - t.noise60);
}

int main(int argc, char** argv) {
    if (argc < 8) { std::fprintf(stderr, "usage: fit_lim headroom offset msbErr exponent glitch asymmetry count [seed]\n"); return 1; }
    const double headroom = std::atof(argv[1]), offset = std::atof(argv[2]);
    DAC8812Spread sp;
    sp.msbErrorLsb = std::atof(argv[3]);
    sp.errorExponent = std::atof(argv[4]);
    sp.glitchLsbSamples = std::atof(argv[5]);
    sp.glitchAsymmetry = std::atof(argv[6]);
    const int count = std::atoi(argv[7]);
    auto show = [&](uint64_t seed) {
        LimConverter d;
        d.build(seed, sp, kFs);
        std::printf("seed %llu  worst INL %.2f LSB\n", (unsigned long long)seed, d.worstInl());
        for (double l : {0.0, -20.0, -60.0, -120.0, -200.0}) {
            const Result r = measure(d, l, headroom, offset);
            std::printf("  %6.0f dBFS: noise %.1f (A %.1f) | H1 %.2f H2..H9", l, r.noise, r.noiseA, r.h[1]);
            for (int h = 2; h <= 9; ++h) std::printf(" %.1f", r.h[h]);
            std::printf("\n");
        }
    };
    if (argc > 8) { show(std::strtoull(argv[8], nullptr, 10)); return 0; }

    struct Entry { double s; uint64_t seed; };
    std::vector<Entry> best[2];
    double med0 = 0, med60 = 0;
    std::mutex m;
    std::atomic<int> next {1};
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < std::max(1u, std::thread::hardware_concurrency()); ++t)
        pool.emplace_back([&] {
            for (int i; (i = next++) <= count;) {
                LimConverter d;
                d.build((uint64_t)i, sp, kFs);
                if (d.worstInl() > 2.0) continue; // outside the data sheet
                const Result r0 = measure(d, 0.0, headroom, offset), r60 = measure(d, -60.0, headroom, offset);
                std::lock_guard<std::mutex> g(m);
                med0 += r0.noise / count;
                med60 += r60.noise / count;
                for (int c = 0; c < 2; ++c) best[c].push_back({score(r0, r60, kTargets[c]), (uint64_t)i});
            }
        });
    for (auto& t : pool) t.join();
    std::printf("mean noise: %.1f dB at 0 dBFS, %.1f dB at -60 dBFS (%zu of %d chips in spec)\n", med0, med60, best[0].size(), count);
    for (int c = 0; c < 2; ++c) {
        std::sort(best[c].begin(), best[c].end(), [](const Entry& a, const Entry& b) { return a.s < b.s; });
        std::printf("channel %d best: score %.1f\n", c + 1, best[c].empty() ? -1.0 : best[c][0].s);
        if (!best[c].empty()) show(best[c][0].seed);
    }
    return 0;
}
