#!/usr/bin/env python3
"""Yggdrasil+ emulation - checks that a file comes out in the format it went in.

Renders a tone through both models at every common sample rate and every bit
depth, mono and stereo, and compares the two files: format header, length,
level and timing.

    python3 tools/format_test.py build/yggdrasil_render
"""

import concurrent.futures
import os
import struct
import subprocess
import sys
import tempfile

import numpy as np

RATES = (8000, 11025, 16000, 22050, 32000, 44100, 48000, 64000, 88200, 96000, 128000, 176400, 192000, 352800, 384000,
         705600, 768000)
DEPTHS = (("PCM", 8), ("PCM", 16), ("PCM", 24), ("PCM", 32), ("float", 32), ("float", 64))


def encode(x, kind, bits):
    if kind == "float":
        return x.astype("<f4" if bits == 32 else "<f8").tobytes()
    v = np.clip(np.round(x * 2.0 ** (bits - 1)), -(2.0 ** (bits - 1)), 2.0 ** (bits - 1) - 1).astype(np.int64)
    if bits == 8:
        return (v + 128).astype(np.uint8).tobytes()
    return v.astype("<i8").reshape(-1, 1).view(np.uint8)[:, : bits // 8].tobytes()


def decode(raw, kind, bits):
    if kind == "float":
        return np.frombuffer(raw, "<f4" if bits == 32 else "<f8").astype(float)
    if bits == 8:
        return (np.frombuffer(raw, np.uint8).astype(float) - 128) / 128
    b = np.frombuffer(raw, np.uint8).reshape(-1, bits // 8)
    wide = np.zeros((len(b), 4), np.uint8)
    wide[:, 4 - bits // 8:] = b
    return wide.view("<i4")[:, 0] / 2.0 ** 31


def chunks(b):
    assert b[:4] == b"RIFF" and struct.unpack("<I", b[4:8])[0] == len(b) - 8, "bad RIFF size"
    out, pos = {}, 12
    while pos + 8 <= len(b):
        size = struct.unpack("<I", b[pos + 4:pos + 8])[0]
        out[b[pos:pos + 4]] = b[pos + 8:pos + 8 + size]
        pos += 8 + size + (size & 1)
    return out


def check(exe, folder, rate, kind, bits, channels, model, extensible):
    frames = int(rate * 0.12) + 1501  # odd on purpose
    tone = 0.5 * np.sin(2 * np.pi * 500 * np.arange(frames) / rate)
    tag, frame = (3 if kind == "float" else 1), channels * bits // 8
    fmt = struct.pack("<HHIIHH", 0xFFFE if extensible else tag, channels, rate, rate * frame, frame, bits)
    if extensible:
        fmt += struct.pack("<HHIH", 22, bits, 3 if channels == 2 else 4, tag) + bytes.fromhex("000000001000800000AA00389B71")
    body = encode(np.repeat(tone, channels), kind, bits)
    pad = b"\0" * (len(body) & 1)
    rest = b"WAVEfmt " + struct.pack("<I", len(fmt)) + fmt + b"data" + struct.pack("<I", len(body)) + body + pad
    name = f"{rate}-{kind}{bits}-{channels}-{model}-{extensible}"
    i, o = os.path.join(folder, name + "-in.wav"), os.path.join(folder, name + "-out.wav")
    with open(i, "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", len(rest)) + rest)
    r = subprocess.run([exe, i, o, model], capture_output=True, text=True)
    if r.returncode:
        return name, "renderer: " + r.stderr.strip()
    with open(o, "rb") as f:
        out = chunks(f.read())
    os.remove(i)
    os.remove(o)
    if out[b"fmt "] != fmt:
        return name, "format header changed"
    if len(out[b"data"]) != len(body):
        return name, "length changed"
    y = decode(out[b"data"], kind, bits).reshape(-1, channels)
    mid = slice(500, frames - 500)
    worst = np.max(np.abs(y[mid] - tone[mid, None]))
    limit = 0.013 + 3.0 / 2 ** (bits - 1) if kind == "PCM" else 0.013
    return name, None if worst < limit else f"differs from the input by {worst:.4f}"


def main():
    exe = sys.argv[1] if len(sys.argv) > 1 else "build/yggdrasil_render"
    jobs = [(r, k, b, 2, m, False) for r in RATES for k, b in DEPTHS for m in ("lim", "singular")]
    jobs += [(48000, k, b, c, "lim", True) for k, b in DEPTHS for c in (1, 2)]
    with tempfile.TemporaryDirectory() as d, concurrent.futures.ThreadPoolExecutor(4) as pool:
        results = list(pool.map(lambda j: check(exe, d, *j), jobs))
    bad = [r for r in results if r[1]]
    for name, why in bad:
        print("FAIL", name, why)
    print(f"{len(results) - len(bad)} of {len(results)} files came out in the format they went in, with the audio intact")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
