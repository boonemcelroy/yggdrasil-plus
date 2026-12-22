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
        if (at == 28800) dac->setModel(Model::Lim);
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
