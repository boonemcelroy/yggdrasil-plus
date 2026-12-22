#!/usr/bin/env python3
"""Runs the rebuilt circuits in ngspice and compares the LIM analog card with
the filters used in src/dsp/LimCard.h.

    python3 circuit/check.py        (needs ngspice and numpy)
"""

import os
import re
import subprocess

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))


def spice(name):
    r = subprocess.run(["ngspice", "-b", name], cwd=HERE, capture_output=True, text=True, timeout=100)
    return r.stdout + r.stderr


def value(text, name):
    m = re.search(rf"{name}\s*=\s*([-+0-9.eE]+)", text)
    return float(m.group(1)) if m else float("nan")


log = spice("lim_analog.cir")
f, re_, im = np.loadtxt(os.path.join(HERE, "lim_ac.txt"), skiprows=1).T
os.remove(os.path.join(HERE, "lim_ac.txt"))
h = re_ + 1j * im
volts = abs(h[0])
print("LIM analog card")
print(f"  0 dBFS at the XLR: {volts / np.sqrt(2):.3f} V rms")

# LimCard.h
rfb, civ, rin, rf, rs, cmid, cfb = 5e3, 75e-12, 1000.0, 1910.0, 499.0, 940e-12, 150e-12
w0 = 1 / np.sqrt(rf * rs * cmid * cfb)
q = w0 * cmid / (1 / rin + 1 / rf + 1 / rs)
s = 2j * np.pi * f
model = 1 / (1 + s * rfb * civ) / (1 + s / (q * w0) + (s / w0) ** 2)
db = lambda x: 20 * np.log10(abs(x))
for want in (20e3, 100e3, 200e3, 1e6):
    k = np.argmin(abs(f - want))
    print(f"  {f[k] / 1e3:7.1f} kHz: circuit {db(h[k] / h[0]):+.3f} dB, plugin's filter {db(model[k]):+.3f} dB")
band = f <= 200e3
print(f"  largest difference up to 200 kHz: {np.max(abs(db(h / h[0]) - db(model))[band]):.3f} dB")
print(f"  I/V outputs at rest: {value(log, 'va1'):.2f} V")

log = spice("psu.cir")
print("Analog supply")
for label, key in (("raw rail, V", "vraw"), ("raw ripple, V p-p", "rawpp"), ("regulated rail, V", "vreg"),
                   ("regulated ripple, V p-p", "regpp")):
    print(f"  {label}: {value(log, key):.4g}")
for line in log.splitlines():
    m = re.match(r"\s*(\d+)\s+(60|120|180|240|360|480)\s+(\S+)\s+", line)
    if m:
        print(f"  raw ripple at {m.group(2)} Hz: {float(m.group(3)):.3g} V")
