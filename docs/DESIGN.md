# Design

## Signal path

1. **Input.** Samples at the host's own precision, 32 or 64-bit float, without shortening. Input jitter has no effect, as in both lab reports.
2. **DSP board.** Closed-form filter to 352.8 or 384 kHz, or NOS, then phase invert.
3. **LIM card.** Noise-shaped 16-bit words, four converter ladders per channel, I/V pole, second-order filter. The analog part runs at four times the conversion rate, with the converter's output held between conversions.
   **Singular card.** Third-order 7-bit modulator at 6 MHz, resistor ladder, Nexus stage, all at the modulator's rate.
4. **Chassis.** Hum lines and crosstalk.
5. **Body,** only when switched on.
6. **XLR output.** Back to the host's rate and precision through a linear-phase filter, flat to 0.484 of the sample rate with 130 dB rejection from 0.516.

| Host rate | Interpolation | Latency, samples |
|---|---|---|
| 44.1, 48 kHz | 8x | 262 |
| 88.2, 96 kHz | 4x | 263 |
| 176.4, 192 kHz | 2x | 266 |
| 352.8, 384 kHz | none | 155 |

Latency does not change with the model, NOS or any other switch. The hardware LIM stops at 192 kHz; the plugin lets it run higher.

## The added switches

- **HD.** LIM: the 16-bit codes are rounded with dither, and what the rounding removed, dither included, is added back after the ladder. No noise shaping is needed. Singular: each ladder element's random error is cancelled at its next use, which moves that noise out of the audio band. Reference noise, card noise and hum are 12 dB lower in both.
- **Master.** The converters are replaced by their transfer curves. For LIM that is the ladder's own error averaged over about 16 neighbouring codes, as dither would do, and interpolated. Its even harmonics come from switching glitches in the full model, so a second-order term stands in for them; the fourth and higher even ones, at -117 dB and below, are left out. For Singular it is the Nexus stage's curve. The curves stop bending beyond the converter's range instead of clipping.
- **Soft filter.** Centred in the same number of taps as the normal filter, so the latency stays the same. The original samples no longer pass unchanged.
- **Body.** Works on the card's output, before the return to the host's rate.
- **Switching.** Changes cross-fade in 5 to 20 ms.

## Choices worth knowing

- **Bypass.** Returns the input bit for bit, delayed by the plugin's latency so it stays in time.
- **NOS inside a session.** Holding each sample rolls off the treble: at 48 kHz the output is 0.6 dB down at 10 kHz and 2.6 dB down at 20 kHz, and it arrives almost half a sample later. A real NOS output also carries images above half the sample rate. A plugin cannot return those in a 44.1 or 48 kHz session, so that part is missing.
- **Peaks between samples.** The LIM model has 10 dB of room for them. The Singular model has 1.9 dB, then clips. Master has no limit. The two figures are inferred.
- **DC offset.** The reports show up to 8 mV. It is left out.
- **Forkbeard.** The Singular's volume, equaliser and loudness are not modelled.
- **RCA outputs.** Not modelled.

## Files

| Path | Contents |
|---|---|
| `src/dsp/ClosedFormFilter.h` | Interpolation filter |
| `src/dsp/DAC8812.h`, `LimCard.h` | LIM converter and analog card |
| `src/dsp/SingularCard.h` | Singular modulator, ladder and Nexus stage |
| `src/dsp/Chassis.h` | Hum and crosstalk |
| `src/dsp/Precision.h`, `OutputBody.h` | The HD and Master modes, the Body stage |
| `src/dsp/YggdrasilDAC.*` | The complete unit |
| `src/dsp/Decimate.h`, `Filters.h`, `Random.h` | Shared filters and random numbers |
| `src/plugin/` | JUCE plugin and front panel |
| `faceplate/` | Blender model of the unit, and the script that builds and renders it |
| `assets/` | The rendered unit: at rest, lamps lit, buttons pressed, and where each one is |
| `circuit/` | ngspice netlists and their check |
| `tools/measure.py` | Repeats Schiit's lab tests on the model |
| `tools/fit_lim.cpp` | Picks the emulated LIM's converter chips |
| `tools/format_test.py` | Checks that files keep their rate, depth and length |
| `tools/render.cpp`, `smoke_test.cpp`, `hosttest.cpp` | WAV renderer, core test, VST3 host test |
