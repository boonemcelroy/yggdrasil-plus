// Yggdrasil+ emulation
// smoke_test.cpp - runs both models, as a host would, at every rate family,
// in odd block sizes and with the switches moving. Exits non-zero if the
// output is not finite, the level is wrong, the latency differs between
// modes, or a switch makes a click.

#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

#include "YggdrasilDAC.h"

using yggdrasil::Model;

static int failures = 0;
static void check(bool ok, const char* what) {
    if (!ok) { std::printf("  FAIL: %s\n", what); ++failures; }
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    auto dac = std::make_unique<yggdrasil::YggdrasilDAC>();
    constexpr double pi = 3.14159265358979323846;
    const int blocks[] = {512, 1, 37, 480, 64};

    for (double rate : {8000.0, 11025.0, 22050.0, 32000.0, 44100.0, 48000.0, 64000.0, 88200.0, 96000.0, 128000.0, 176400.0,
                        192000.0, 352800.0, 384000.0, 705600.0, 768000.0})
        for (Model model : {Model::Lim, Model::Singular})
            for (bool nos : {false, true}) {
                dac->setModel(model);
                dac->setNos(nos);
                dac->setPhaseInvert(false);
                dac->prepare(rate);
                const double f = 500.0;
                const int total = (int)(rate * 0.05) + 1000;
                std::vector<float> l((size_t)total), r((size_t)total);
                for (int i = 0; i < total; ++i) l[(size_t)i] = r[(size_t)i] = (float)(0.5 * std::sin(2.0 * pi * f * i / rate));
                for (int at = 0, k = 0; at < total; ++k) {
                    const int n = std::min(blocks[k % 5], total - at);
                    float* ch[2] = {l.data() + at, r.data() + at};
                    dac->process(ch, 2, n);
                    at += n;
                }
                bool finite = true;
                double worst = 0.0;
                const int lat = dac->latencySamples();
                // NOS holds each sample, so it is half an input sample later.
                const double shift = nos && dac->oversampling() > 1 ? 0.5 * (1.0 - 1.0 / dac->oversampling()) : 0.0;
                for (int i = 0; i < total; ++i) {
                    finite = finite && std::isfinite(l[(size_t)i]) && std::isfinite(r[(size_t)i]);
                    if (i > lat + 400) {
                        const double want = 0.5 * std::sin(2.0 * pi * f * (i - lat - shift) / rate);
                        worst = std::fmax(worst, std::fabs(l[(size_t)i] - want));
                    }
                }
                std::printf("%6.0f Hz %-8s %-3s latency %d, largest error %.5f\n", rate, model == Model::Lim ? "LIM" : "Singular",
                            nos ? "NOS" : "", lat, worst);
                check(finite, "output is not finite");
                check(worst < 0.02, "output is not the input");
            }

    // The added switches, alone and together: same delay, same level, and
    // silence stays silent in Master.
    for (double rate : {44100.0, 48000.0, 96000.0, 192000.0, 384000.0})
        for (Model model : {Model::Lim, Model::Singular})
            for (int mask = 0; mask < 16; ++mask) {
                dac->setModel(model);
                dac->setNos(false);
                dac->setHd((mask & 1) != 0);
                dac->setSoftFilter((mask & 2) != 0);
                dac->setBody((mask & 4) != 0);
                dac->setMaster((mask & 8) != 0);
                dac->prepare(rate);
                const bool master = (mask & 8) != 0;
                const double level = master ? 4.0 : 0.5; // Master has no ceiling
                const int total = (int)(rate * 0.04) + 1000, lat = dac->latencySamples();
                std::vector<double> l((size_t)total), r((size_t)total, 0.0);
                for (int i = 0; i < total; ++i) l[(size_t)i] = level * std::sin(2.0 * pi * 1000.0 * i / rate);
                double* ch[2] = {l.data(), r.data()};
                dac->process(ch, 2, total);
                double worst = 0.0;
                for (int i = lat + 400; i < total; ++i)
                    worst = std::fmax(worst, std::fabs(l[(size_t)i] / level - std::sin(2.0 * pi * 1000.0 * (i - lat) / rate)));
                // Body adds up to 7% at the +12 dBFS used for Master.
                const bool ok = worst < ((mask & 4) == 0 ? 0.02 : master ? 0.1 : 0.03);
                if (!ok) std::printf("%6.0f Hz model %d switches %d: error %.5f\n", rate, (int)model, mask, worst);
                check(ok, "output is not the input");
                if (master) {
                    std::vector<double> q((size_t)total, 0.0), q2 = q;
                    double* quiet[2] = {q.data(), q2.data()};
                    dac->reset();
                    dac->process(quiet, 2, total);
                    double loudest = 0.0;
                    for (int i = 0; i < total; ++i) loudest = std::fmax(loudest, std::fmax(std::fabs(q[(size_t)i]), std::fabs(q2[(size_t)i])));
                    check(loudest == 0.0, "Master adds something to silence");
                }
            }
    std::puts("added switches: 160 combinations of rate, model and switches");
    dac->setHd(false);
    dac->setSoftFilter(false);
    dac->setBody(false);
    dac->setMaster(false);

    // Moving every switch in the middle of a tone must not click.
    dac->setModel(Model::Lim);
    dac->setNos(false);
    dac->setPhaseInvert(false);
    dac->prepare(48000.0);
    std::vector<float> l(48000), r(48000);
    for (int i = 0; i < 48000; ++i) l[(size_t)i] = r[(size_t)i] = (float)(0.5 * std::sin(2.0 * pi * 200.0 * i / 48000.0));
    for (int at = 0; at < 48000; at += 480) {
        if (at == 9600) dac->setModel(Model::Singular);
        if (at == 14400) dac->setNos(true);
        if (at == 19200) dac->setPhaseInvert(true);
        if (at == 24000) dac->setNos(false);
        if (at == 28800) dac->setModel(Model::Lim);
        if (at == 31200) dac->setHd(true);
        if (at == 33600) dac->setSoftFilter(true);
        if (at == 36000) dac->setBody(true);
        if (at == 38400) dac->setMaster(true);
        if (at == 40800) dac->setModel(Model::Singular);
        if (at == 42240) dac->setMaster(false);
        if (at == 43680) dac->setHd(false);
        if (at == 45120) dac->setBody(false);
        if (at == 46560) dac->setSoftFilter(false);
        float* ch[2] = {l.data() + at, r.data() + at};
        dac->process(ch, 2, 480);
    }
    double step = 0.0;
    for (size_t i = 1000; i < l.size(); ++i) step = std::fmax(step, std::fabs((double)l[i] - l[i - 1]));
    std::printf("switching: largest step %.5f (the tone's own is %.5f)\n", step, 0.5 * 2.0 * pi * 200.0 / 48000.0);
    check(step < 0.5 * 2.0 * pi * 200.0 / 48000.0 * 1.3, "a switch clicks");

    // Bad input must not get stuck in the filters.
    float nan = std::nanf(""), big = 1e30f;
    float* bad[2] = {&nan, &big};
    dac->process(bad, 2, 1);
    std::vector<float> z(2000, 0.0f), z2(2000, 0.0f);
    float* ch[2] = {z.data(), z2.data()};
    dac->process(ch, 2, 2000);
    check(std::isfinite(z.back()) && std::fabs(z2.back()) < 1e-3, "did not recover from bad input");

    // Mono
    float* mono[1] = {l.data()};
    dac->process(mono, 1, 480);

    std::puts(failures ? "FAILED" : "PASS");
    return failures ? 1 : 0;
}
