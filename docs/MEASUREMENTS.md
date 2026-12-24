# Measurements

Schiit's APx555 lab reports beside the same tests on the emulation. Made by `python3 tools/measure.py build/yggdrasil_render`.

The tables show how closely the model was tuned to the reports. They are not a comparison with a real unit on the bench. CCIF distortion was not tuned: the reports show about -107 and -100 dB (second-order product only) for the LIM, and -98.8 and -97 dB for the Singular.

### LIM, 48 kHz

| Test | Schiit ch 1 | Emulation L | Schiit ch 2 | Emulation R |
|---|---|---|---|---|
| Output, V rms | 4.032 | 4.032 | 4.027 | 4.027 |
| THD+N at 0 dBFS, % | 0.001177 | 0.001050 | 0.001762 | 0.001631 |
| THD, % | 0.000918 | 0.000734 | 0.001525 | 0.001362 |
| Noise with signal, % | 0.000748 | 0.000751 | 0.000903 | 0.000898 |
| SNR, A-weighted, dB | 110.8 | 110.8 | 110.7 | 110.8 |
| H2, dB | -125.8 | -123.5 | -121.2 | -119.0 |
| H3, dB | -108.4 | -109.0 | -101.7 | -101.3 |
| H4, dB | -126.4 | -125.2 | -115.6 | -117.3 |
| H5, dB | -108.5 | -108.3 | -104.6 | -104.4 |
| H6, dB | -124.5 | -117.0 | -122.9 | -117.4 |
| H7, dB | -126.6 | -112.7 | -116.7 | -119.2 |
| H8, dB | -125.8 | -124.9 | -120.0 | -116.2 |
| H9, dB | -120.9 | -122.8 | -117.9 | -114.3 |
| H10, dB | -126.2 | below -140 | -119.6 | -118.7 |
| Crosstalk at 10 kHz, dB | -126.6 | -125.8 | -119.2 | -119.2 |

Other results from the emulation:

- Response: 5 kHz -0.000 dB, 10 kHz -0.008 dB, 15 kHz -0.021 dB, 20 kHz -0.039 dB
- Impulse arrives 0 samples from where it was sent, after latency compensation
- THD+N at -1 dBFS: -99.3 / -94.5 dB (unweighted residual -100.3 / -95.5 dBFS)
- THD+N at -20 dBFS: -83.9 / -76.8 dB (unweighted residual -103.9 / -96.8 dBFS)
- THD+N at -60 dBFS: -34.2 / -30.2 dB (unweighted residual -94.3 / -90.1 dBFS)
- Linearity at -100 dBFS: -0.00 / -0.02 dB
- Linearity at -120 dBFS: -0.04 / +0.00 dB
- Silence, unweighted 20 Hz to 20 kHz: -106.4 / -106.5 dBFS
- CCIF 18 + 19 kHz, 0 dBFS peak, d2 + d3: -95.8 / -95.3 dB

### Singular, 44.1 kHz

| Test | Schiit ch 1 | Emulation L | Schiit ch 2 | Emulation R |
|---|---|---|---|---|
| Output, V rms | 4.096 | 4.096 | 4.094 | 4.094 |
| THD+N at 0 dBFS, % | 0.000975 | 0.000951 | 0.000997 | 0.000980 |
| THD, % | 0.000764 | 0.000760 | 0.000805 | 0.000802 |
| Noise with signal, % | 0.000596 | 0.000572 | 0.000596 | 0.000563 |
| SNR, A-weighted, dB | 105.1 | 105.3 | 105.3 | 105.3 |
| H2, dB | -123.7 | -123.2 | -115.9 | -115.9 |
| H3, dB | -102.4 | -102.4 | -102.1 | -102.1 |
| H4, dB | -130.9 | below -140 | -130.6 | below -140 |
| H5, dB | -128.4 | below -140 | -130.0 | below -140 |
| H6, dB | -128.0 | below -140 | -127.9 | below -140 |
| H7, dB | -131.3 | below -140 | -127.8 | below -140 |
| H8, dB | -131.9 | below -140 | -137.2 | below -140 |
| H9, dB | -136.8 | below -140 | -137.3 | below -140 |
| H10, dB | -132.4 | below -140 | -131.3 | -137.9 |
| Crosstalk at 10 kHz, dB | -121.9 | -122.5 | -116.3 | -116.2 |

Other results from the emulation:

- Response: 5 kHz -0.001 dB, 10 kHz -0.012 dB, 15 kHz -0.031 dB, 20 kHz -0.058 dB
- Impulse arrives 0 samples from where it was sent, after latency compensation
- THD+N at -1 dBFS: -100.9 / -100.7 dB (unweighted residual -101.9 / -101.7 dBFS)
- THD+N at -20 dBFS: -83.2 / -83.3 dB (unweighted residual -103.2 / -103.3 dBFS)
- THD+N at -60 dBFS: -43.2 / -43.3 dB (unweighted residual -103.2 / -103.3 dBFS)
- Linearity at -100 dBFS: +0.01 / -0.06 dB
- Linearity at -120 dBFS: +0.14 / -0.57 dB
- Silence, unweighted 20 Hz to 20 kHz: -103.2 / -103.3 dBFS
- CCIF 18 + 19 kHz, 0 dBFS peak, d2 + d3: -102.0 / -101.5 dB

## The added switches

Made by the same script with the switch's name added, such as `python3 tools/measure.py build/yggdrasil_render lim hd`.

### LIM

| Test, L / R | All off | HD | Master | Body |
|---|---|---|---|---|
| Output, V rms | 4.032 / 4.027 | 4.032 / 4.027 | 4.032 / 4.027 | 4.028 / 4.023 |
| THD+N at 0 dBFS, % | 0.001050 / 0.001631 | 0.000743 / 0.001377 | 0.000638 / 0.001305 | 0.339265 / 0.338986 |
| SNR, A-weighted, dB | 110.8 / 110.8 | 128.2 / 128.0 | no noise / no noise | 110.8 / 110.8 |
| H2, dB | -123.5 / -119.0 | -123.2 / -118.7 | -123.4 / -119.2 | -49.6 / -49.6 |
| H3, dB | -109.0 / -101.3 | -109.1 / -101.2 | -109.2 / -101.2 | -63.6 / -63.5 |
| H4, dB | -125.2 / -117.3 | -124.9 / -117.1 | below -140 / below -140 | -124.4 / -117.4 |
| H5, dB | -108.3 / -104.4 | -108.4 / -104.4 | -108.3 / -104.3 | -108.3 / -104.4 |
| H7, dB | -112.7 / -119.2 | -112.6 / -119.8 | -113.0 / -119.2 | -112.7 / -119.2 |
| THD+N at -60 dBFS, dB | -34.2 / -30.2 | -38.4 / -32.6 | -82.9 / -64.5 | -34.2 / -30.2 |
| Silence, unweighted 20 Hz to 20 kHz, dBFS | -106.4 / -106.5 | -126.1 / -126.0 | no noise / no noise | -106.4 / -106.5 |

### Singular

| Test, L / R | All off | HD | Master | Body |
|---|---|---|---|---|
| Output, V rms | 4.096 / 4.094 | 4.096 / 4.094 | 4.096 / 4.094 | 4.092 / 4.090 |
| THD+N at 0 dBFS, % | 0.000951 / 0.000980 | 0.000760 / 0.000800 | 0.000759 / 0.000800 | 0.339328 / 0.339246 |
| SNR, A-weighted, dB | 105.3 / 105.3 | 144.9 / 145.9 | no noise / no noise | 105.3 / 105.3 |
| H2, dB | -123.2 / -115.9 | -123.7 / -115.9 | -123.7 / -115.9 | -49.6 / -49.6 |
| H3, dB | -102.4 / -102.1 | -102.4 / -102.1 | -102.4 / -102.1 | -63.7 / -63.7 |
| H4, dB | below -140 / below -140 | below -140 / below -140 | below -140 / below -140 | below -140 / below -140 |
| H5, dB | below -140 / below -140 | below -140 / below -140 | below -140 / below -140 | below -140 / below -140 |
| H7, dB | below -140 / below -140 | below -140 / below -140 | below -140 / below -140 | below -140 / below -140 |
| THD+N at -60 dBFS, dB | -43.2 / -43.3 | -73.0 / -77.1 | -83.6 / -83.6 | -43.2 / -43.3 |
| Silence, unweighted 20 Hz to 20 kHz, dBFS | -103.2 / -103.3 | -133.4 / -138.2 | no noise / no noise | -103.2 / -103.3 |

### Above full scale

1 kHz tone, right channel: change in level, and total distortion.

| Input | LIM | LIM, Master | Singular | Singular, Master |
|---|---|---|---|---|
| +6 dBFS | 0.0 dB, -103 dB | 0.0 dB, -104 dB | -2.6 dB, -15 dB | 0.0 dB, -90 dB |
| +12 dBFS | -0.7 dB, -23 dB | 0.0 dB, -106 dB | -8.1 dB, -10 dB | 0.0 dB, -96 dB |
| +20 dBFS | -7.6 dB, -10 dB | 0.0 dB, -99 dB | -16.0 dB, -8 dB | 0.0 dB, -99 dB |

### Soft filter at 44.1 kHz

| | 18 kHz | 20 kHz | 21 kHz | 21.8 kHz |
|---|---|---|---|---|
| Normal filter | 0.0 dB | 0.0 dB | -0.1 dB | -1.7 dB |
| Soft filter | 0.0 dB | 0.0 dB | -5.5 dB | -54.9 dB |
