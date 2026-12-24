#!/usr/bin/env python3
"""Yggdrasil+ emulation - measurement suite.

Repeats, on the emulated unit, the tests of Schiit's two APx555 reports and
prints the results side by side:

  LIM        "Yggdrasil Less Is More", 26 August 2021, 48 kHz
  Singular   "Yggdrasil Singular", November 2025, 44.1 kHz

    python3 tools/measure.py build/yggdrasil_render [lim|singular] [hd] [soft] [body] [master]

The last four are the added switches. The reports only apply with all of them off.
"""

import concurrent.futures
import os
import subprocess
import sys
import tempfile

import numpy as np

REPORT = {
    "lim": {
        "rate": 48000,
        "volts": (4.032, 4.027),
        "thdn": (0.001177, 0.001762),
        "thd": (0.000918, 0.001525),
        "noise": (0.000748, 0.000903),
        "snr_a": (110.82, 110.68),
        "h": ((-125.82, -108.36, -126.44, -108.48, -124.53, -126.63, -125.84, -120.89, -126.20),
              (-121.21, -101.74, -115.61, -104.60, -122.88, -116.67, -119.95, -117.94, -119.56)),
        "xtalk10k": (-126.6, -119.2),
    },
    "singular": {
        "rate": 44100,
        "volts": (4.096, 4.094),
        "thdn": (0.000975, 0.000997),
        "thd": (0.000764, 0.000805),
        "noise": (0.000596, 0.000596),
        "snr_a": (105.13, 105.32),
        "h": ((-123.71, -102.43, -130.93, -128.40, -128.02, -131.28, -131.91, -136.78, -132.43),
              (-115.92, -102.11, -130.61, -130.04, -127.92, -127.76, -137.24, -137.27, -131.26)),
        "xtalk10k": (-121.9, -116.3),
    },
}


def write_wav(path, data, rate):
    raw = np.asarray(data).T.reshape(-1).astype("<f4").tobytes()
    ch = len(data)
    with open(path, "wb") as f:
        f.write(b"RIFF" + (36 + len(raw)).to_bytes(4, "little") + b"WAVEfmt " + (16).to_bytes(4, "little"))
        f.write((3).to_bytes(2, "little") + ch.to_bytes(2, "little") + int(rate).to_bytes(4, "little"))
        f.write((int(rate) * ch * 4).to_bytes(4, "little") + (ch * 4).to_bytes(2, "little") + (32).to_bytes(2, "little"))
        f.write(b"data" + len(raw).to_bytes(4, "little") + raw)


def read_wav(path):
    with open(path, "rb") as f:
        b = f.read()
    ch = int.from_bytes(b[22:24], "little")
    return np.frombuffer(b[44:], dtype="<f4").reshape(-1, ch).T.astype(np.float64)


def render(exe, sig, rate, *options):
    with tempfile.TemporaryDirectory() as d:
        i, o = os.path.join(d, "in.wav"), os.path.join(d, "out.wav")
        write_wav(i, sig, rate)
        r = subprocess.run([exe, i, o, *options], capture_output=True, text=True)
        if r.returncode:
            raise RuntimeError(r.stderr)
        return read_wav(o), r.stderr.strip()


def bh7(n):
    a = [0.27105140069342, -0.43329793923448, 0.21812299954311, -0.06592544638803,
         0.01081174209837, -0.00077658482522, 0.00001388721735]
    k = np.arange(n) / n * 2 * np.pi
    return sum(c * np.cos(i * k) for i, c in enumerate(a))


def a_weight(f):
    f2 = np.maximum(f, 1e-3) ** 2
    return 10 ** 0.1 * (12194 ** 2 * f2 ** 2 / ((f2 + 20.6 ** 2) * np.sqrt((f2 + 107.7 ** 2) * (f2 + 737.9 ** 2))
                                                 * (f2 + 12194 ** 2)))


def spectrum(x, rate):
    """Power per bin; a 0 dBFS sine sums to 1."""
    w = bh7(len(x))
    p = np.abs(np.fft.rfft(x * w)) ** 2 * 4 / (len(x) * np.sum(w * w))
    return np.fft.rfftfreq(len(x), 1 / rate), p


def db(p):
    return 10 * np.log10(np.maximum(p, 1e-30))


def analyse(x, rate, f0):
    f, p = spectrum(x, rate)
    band = (f >= 20) & (f <= 20000)
    width = 12 * rate / len(x)
    near = lambda c: np.abs(f - c) <= width
    # Power in a line, less the noise that falls in the same bins.
    floor = np.median(p[(f > 300) & (f < 20000)]) / np.log(2)
    line = lambda c: max(p[near(c)].sum() - floor * near(c).sum(), 1e-30)
    fund = p[near(f0)].sum()
    lines = np.zeros(len(f), bool)
    for k in range(1, int(20000 / f0) + 1):
        lines |= near(k * f0)
    total = p[band & ~near(f0)].sum()
    noise = p[band & ~lines].sum()
    h = [line(k * f0) / fund for k in range(2, 11)]
    return {
        "level": db(fund), "thdn": 100 * np.sqrt(total / fund), "noise": 100 * np.sqrt(noise / fund),
        "thd": 100 * np.sqrt(max(total - noise, 1e-30) / fund), "h": db(np.array(h)),
        "band": db(total), "band_a": db((p * a_weight(f) ** 2)[band].sum()),
        "line": lambda c: db(line(c)),
    }


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    exe = args[0] if args else "build/yggdrasil_render"
    models = [a for a in args[1:] if a in REPORT] or ["lim", "singular"]
    options = [a for a in args[1:] if a not in REPORT]
    for model in models:
        rep = REPORT[model]
        fs = rep["rate"]
        n = 1 << 17
        lead = fs // 4
        t = np.arange(n + 2 * lead) / fs
        cut = slice(lead, lead + n)
        sine = lambda level, f=1000.0: 10 ** (level / 20) * np.sin(2 * np.pi * f * t)
        zero = np.zeros_like(t)
        imp = zero.copy()
        imp[len(t) // 2] = 0.99
        sweep = 0.5 * np.sin(np.pi * fs * t * t / (2 * t[-1]))  # 0 Hz to fs/2
        rng = np.random.default_rng(1)
        dither = lambda x: x + (rng.random(len(x)) - rng.random(len(x))) / 2 ** 23

        jobs = {"silence": [zero, zero], "impulse": [imp, imp], "sweep": [sweep, sweep], "x1": [zero, sine(0, 10000)], "x2": [sine(0, 10000), zero],
                "ccif": [0.5 * (np.sin(2 * np.pi * 18000 * t) + np.sin(2 * np.pi * 19000 * t))] * 2}
        for lv in (0, -1, -20, -60, -100, -120):
            jobs[f"s{lv}"] = [dither(sine(lv))] * 2
        with concurrent.futures.ThreadPoolExecutor(4) as pool:
            fut = {k: pool.submit(render, exe, v, fs, model, *options) for k, v in jobs.items()}
            out = {k: f.result()[0][:, cut] for k, f in fut.items()}

        full = [analyse(out["s0"][c], fs, 1000.0) for c in (0, 1)]
        quiet = [analyse(out["silence"][c], fs, 1000.0) for c in (0, 1)]
        ref = rep["volts"][0]
        rows = [("Output, V rms", rep["volts"], [ref * 10 ** (full[c]["level"] / 20) for c in (0, 1)], "{:.3f}"),
                ("THD+N at 0 dBFS, %", rep["thdn"], [full[c]["thdn"] for c in (0, 1)], "{:.6f}"),
                ("THD, %", rep["thd"], [full[c]["thd"] for c in (0, 1)], "{:.6f}"),
                ("Noise with signal, %", rep["noise"], [full[c]["noise"] for c in (0, 1)], "{:.6f}"),
                ("SNR, A-weighted, dB", rep["snr_a"], [-quiet[c]["band_a"] for c in (0, 1)], "{:.1f}")]
        for k in range(2, 11):
            rows.append((f"H{k}, dB", [rep["h"][c][k - 2] for c in (0, 1)], [full[c]["h"][k - 2] for c in (0, 1)], "{:.1f}"))
        rows.append(("Crosstalk at 10 kHz, dB", rep["xtalk10k"],
                     [analyse(out["x1"][0], fs, 10000.0)["line"](10000), analyse(out["x2"][1], fs, 10000.0)["line"](10000)], "{:.1f}"))

        name = {"lim": "LIM", "singular": "Singular"}[model]
        print(f"\n### {name}{"".join(" + " + o for o in options)}, {fs / 1000:g} kHz\n")
        print("| Test | Schiit ch 1 | Emulation L | Schiit ch 2 | Emulation R |\n|---|---|---|---|---|")
        for label, want, got, fmt in rows:
            show = lambda v: "below -140" if label.startswith("H") and v < -140 else fmt.format(v)
            print("| " + " | ".join([label, show(want[0]), show(got[0]), show(want[1]), show(got[1])]) + " |")

        print("\nBeyond the tuned rows:\n")
        # Gain against frequency: energy of the output sweep over that of the input, around each instant.
        def at(c):
            m = int(c / (fs / 2) * len(t)) - lead
            w = slice(max(m - 1500, 0), m + 1500)
            return 10 * np.log10(np.sum(out["sweep"][0][w] ** 2) / np.sum(sweep[cut][w] ** 2))
        print("- Response: " + ", ".join(f"{c / 1000:g} kHz {at(c) - at(4500):+.3f} dB" for c in (5000, 10000, 15000, 20000)))
        peak = int(np.argmax(np.abs(out["impulse"][0]))) + lead
        print(f"- Impulse arrives {peak - len(t) // 2} samples from where it was sent, after latency compensation")
        for lv in (-1, -20, -60):
            r = [analyse(out[f"s{lv}"][c], fs, 1000.0) for c in (0, 1)]
            print(f"- THD+N at {lv} dBFS: {20 * np.log10(r[0]['thdn'] / 100):.1f} / {20 * np.log10(r[1]['thdn'] / 100):.1f} dB"
                  f" (unweighted residual {r[0]['band']:.1f} / {r[1]['band']:.1f} dBFS)")
        for lv in (-100, -120):
            r = []
            for c in (0, 1):
                x = out[f"s{lv}"][c]
                e = np.exp(-2j * np.pi * 1000 * t[cut])
                r.append(20 * np.log10(2 * abs(np.mean(x * e * np.hanning(n) * 2))) - lv)
            print(f"- Linearity at {lv} dBFS: {r[0]:+.2f} / {r[1]:+.2f} dB")
        print(f"- Silence, unweighted 20 Hz to 20 kHz: {quiet[0]['band']:.1f} / {quiet[1]['band']:.1f} dBFS")
        cc = [analyse(out["ccif"][c], fs, 1000.0) for c in (0, 1)]
        imd = [db(sum(10 ** (cc[c]["line"](q) / 10) for q in (1000, 17000, 20000))) + 6.02 for c in (0, 1)]
        print(f"- CCIF 18 + 19 kHz, 0 dBFS peak, d2 + d3: {imd[0]:.1f} / {imd[1]:.1f} dB")


if __name__ == "__main__":
    main()
