// Yggdrasil+ emulation
// render.cpp - offline renderer: runs a WAV file through the emulated unit.
//
//   yggdrasil_render input.wav output.wav [lim|singular] [nos] [invert]
//                    [hd] [soft] [body] [master]
//
// The output file has the same sample rate, bit depth, sample type, channel
// count and length as the input file: its format header is copied as it is.
// Takes 8, 16, 24 and 32-bit PCM and 32 and 64-bit float, mono or stereo.
// The plugin's latency is removed. Depths up to 24 bits are dithered (TPDF).

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../src/dsp/Random.h"
#include "../src/dsp/YggdrasilDAC.h"

namespace {

struct Wav {
    std::vector<unsigned char> format; // the fmt chunk, untouched
    int tag = 0, channels = 0, rate = 0, bits = 0;
    std::vector<std::vector<double>> data;

    bool supported() const {
        const bool pcm = tag == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32);
        const bool real = tag == 3 && (bits == 32 || bits == 64);
        return (pcm || real) && (channels == 1 || channels == 2) && rate > 0;
    }
};

uint32_t rd32(const unsigned char* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
uint16_t rd16(const unsigned char* p) { return (uint16_t)(p[0] | (p[1] << 8)); }

double decode(const unsigned char* s, int tag, int bits) {
    if (tag == 3) {
        if (bits == 32) { float v; std::memcpy(&v, s, 4); return (double)v; }
        double v;
        std::memcpy(&v, s, 8);
        return v;
    }
    if (bits == 8) return ((double)s[0] - 128.0) / 128.0; // 8-bit WAV is unsigned
    uint32_t v = 0;
    for (int b = 0; b < bits / 8; ++b) v |= (uint32_t)s[b] << (32 - bits + 8 * b);
    return (double)(int32_t)v / 2147483648.0;
}

void encode(unsigned char* s, double x, int tag, int bits, yggdrasil::Rng& rng) {
    if (tag == 3) {
        if (bits == 32) { const float v = (float)x; std::memcpy(s, &v, 4); }
        else std::memcpy(s, &x, 8);
        return;
    }
    const double scale = std::ldexp(1.0, bits - 1);
    const double dither = bits <= 24 ? rng.uniform() - rng.uniform() : 0.0;
    const int64_t v = (int64_t)std::min(std::max(std::floor(x * scale + dither + 0.5), -scale), scale - 1.0);
    if (bits == 8) { s[0] = (unsigned char)(v + 128); return; }
    for (int b = 0; b < bits / 8; ++b) s[b] = (unsigned char)((uint64_t)v >> (8 * b));
}

bool readWav(const char* path, Wav& w) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    std::vector<unsigned char> buf;
    unsigned char tmp[65536];
    size_t got;
    while ((got = std::fread(tmp, 1, sizeof(tmp), f)) > 0) buf.insert(buf.end(), tmp, tmp + got);
    std::fclose(f);
    if (buf.size() < 12 || std::memcmp(buf.data(), "RIFF", 4) || std::memcmp(buf.data() + 8, "WAVE", 4)) return false;

    size_t pos = 12, pcm = 0, pcmBytes = 0;
    while (pos + 8 <= buf.size()) {
        const size_t size = rd32(&buf[pos + 4]), body = pos + 8;
        const size_t here = std::min(size, buf.size() - body);
        if (!std::memcmp(&buf[pos], "fmt ", 4) && here >= 16) {
            const unsigned char* p = &buf[body];
            w.format.assign(p, p + here);
            w.tag = rd16(p);
            w.channels = rd16(p + 2);
            w.rate = (int)rd32(p + 4);
            w.bits = rd16(p + 14);
            if (w.tag == 0xFFFE && here >= 26) w.tag = rd16(p + 24);
        } else if (!std::memcmp(&buf[pos], "data", 4)) {
            pcm = body;
            pcmBytes = here;
        }
        pos = body + size + (size & 1);
    }
    if (pcm == 0 || !w.supported()) return false;

    const size_t bytes = (size_t)w.bits / 8, channels = (size_t)w.channels;
    const size_t frames = pcmBytes / (bytes * channels);
    w.data.assign(channels, std::vector<double>(frames));
    for (size_t i = 0; i < frames; ++i)
        for (size_t c = 0; c < channels; ++c) w.data[c][i] = decode(&buf[pcm + (i * channels + c) * bytes], w.tag, w.bits);
    return true;
}

bool writeWav(const char* path, const Wav& w) {
    const size_t bytes = (size_t)w.bits / 8, channels = w.data.size(), frames = w.data[0].size();
    std::vector<unsigned char> body(frames * channels * bytes);
    yggdrasil::Rng rng(0x44495448u);
    for (size_t i = 0; i < frames; ++i)
        for (size_t c = 0; c < channels; ++c) encode(&body[(i * channels + c) * bytes], w.data[c][i], w.tag, w.bits, rng);

    std::vector<unsigned char> head;
    auto text = [&](const char* s) { head.insert(head.end(), s, s + 4); };
    auto u32 = [&](size_t v) { for (int b = 0; b < 4; ++b) head.push_back((unsigned char)(v >> (8 * b))); };
    const size_t formatPad = w.format.size() & 1, bodyPad = body.size() & 1;
    text("RIFF");
    u32(4 + 8 + w.format.size() + formatPad + 8 + body.size() + bodyPad);
    text("WAVE");
    text("fmt ");
    u32(w.format.size());
    head.insert(head.end(), w.format.begin(), w.format.end());
    if (formatPad) head.push_back(0);
    text("data");
    u32(body.size());

    FILE* f = std::fopen(path, "wb");
    if (!f) return false;
    bool ok = std::fwrite(head.data(), 1, head.size(), f) == head.size();
    ok = std::fwrite(body.data(), 1, body.size(), f) == body.size() && ok;
    if (bodyPad) ok = std::fputc(0, f) != EOF && ok;
    return std::fclose(f) == 0 && ok;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: %s input.wav output.wav [lim|singular] [nos] [invert]\n", argv[0]);
        return 1;
    }
    Wav wav;
    if (!readWav(argv[1], wav)) {
        std::fprintf(stderr, "could not read %s (8 to 32-bit PCM or 32/64-bit float WAV, mono or stereo)\n", argv[1]);
        return 1;
    }

    yggdrasil::YggdrasilDAC dac;
    bool singular = false, nos = false, invert = false;
    for (int a = 3; a < argc; ++a) {
        const std::string opt = argv[a];
        if (opt == "singular") singular = true;
        else if (opt == "nos") nos = true;
        else if (opt == "invert") invert = true;
        else if (opt == "hd") dac.setHd(true);
        else if (opt == "soft") dac.setSoftFilter(true);
        else if (opt == "body") dac.setBody(true);
        else if (opt == "master") dac.setMaster(true);
        else if (opt != "lim") { std::fprintf(stderr, "unknown option %s\n", argv[a]); return 1; }
    }
    dac.setModel(singular ? yggdrasil::Model::Singular : yggdrasil::Model::Lim);
    dac.setNos(nos);
    dac.setPhaseInvert(invert);
    dac.prepare((double)wav.rate);

    // Feed the file plus `latency` samples of silence, drop the first `latency` outputs.
    const int latency = dac.latencySamples();
    const size_t frames = wav.data[0].size(), total = frames + (size_t)latency;
    for (auto& ch : wav.data) ch.resize(total, 0.0);
    const auto t0 = std::chrono::steady_clock::now();
    for (size_t s = 0; s < total; s += 512) {
        double* ptrs[2] = {wav.data[0].data() + s, wav.channels > 1 ? wav.data[1].data() + s : nullptr};
        dac.process(ptrs, wav.channels, (int)std::min<size_t>(512, total - s));
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    for (auto& ch : wav.data) ch.erase(ch.begin(), ch.begin() + latency);

    if (!writeWav(argv[2], wav)) {
        std::fprintf(stderr, "could not write %s\n", argv[2]);
        return 1;
    }
    std::fprintf(stderr, "%s: %zu frames, %d Hz, %d-bit %s in and out, %s%s%s, latency %d removed, %.2fx realtime\n", argv[2],
                 frames, wav.rate, wav.bits, wav.tag == 3 ? "float" : "PCM", singular ? "Singular" : "LIM", nos ? ", NOS" : "",
                 invert ? ", inverted" : "", latency, (double)frames / wav.rate / secs);
    return 0;
}
