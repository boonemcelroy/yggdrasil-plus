# Component models

Each part of the model, what it is based on, and what was chosen to make it fit.

## Closed-form filter (both models)

| Property | Value | Basis |
|---|---|---|
| Original samples pass unchanged | Yes, exactly | Published |
| Output rate | 352.8 or 384 kHz | Published |
| Passband | 0.968 of Nyquist | Published by Schiit's development site |
| Linear phase | Yes | Stereophile's measurements of the 2014 unit |
| Coefficients | Windowed sinc, 256 taps per output phase, 125 dB | Inferred. Schiit's are secret |

A linear-phase filter that leaves the original samples alone has to be a Nyquist filter, which passes half its level at exactly half the sample rate. That narrows the choice a lot, but not to one filter. Reviews at launch quoted more than 18,000 taps, which would sharpen the last 3% below Nyquist and add delay.

## DAC8812 (LIM)

| Property | Value | Basis |
|---|---|---|
| Structure | Two 16-bit R-2R ladders, four per channel in use, true and complement | Data sheet, Schiit |
| Bit-weight errors | Fixed per chip, 0.6 LSB sigma on the top bit | Spread inferred. Worst INL 0.74 and 1.01 LSB; the data sheet allows 1 (C grade) or 2 (B grade) |
| Switching charge | 25 LSB-samples at 384 kHz for a full-scale event | Data sheet: 5 nV·s glitch |
| Which chips | Best 2 of 20,000 random ones | Fitted to H2 to H9 of the two channels in Schiit's report |
| 24 to 16 bits | First-order noise shaping with dither | Inferred from the report: a -140 dBFS tone is still there, and the idle noise rises towards 20 kHz |
| Digital level | 0 dBFS at 0.3 of the converter's range | Inferred from the idle noise |
| Static offset | 6 LSB | Inferred: idle noise is clean but noise at -60 dBFS is higher, so silence cannot sit on the major carry |
| Reference noise | -104.8 / -102.3 dB relative to the signal | Fitted to the noise with signal present |
| Card noise | -114.2 dB | Fitted to the SNR. The ideal circuit alone is lower, about -121 dB |

## Modulator and ladder (Singular)

| Property | Value | Basis |
|---|---|---|
| Resolution and rate | 7 bits at 5.6448 or 6.144 MHz | Schiit: 7 bits, 6 MHz |
| Noise shaping | Third order | Inferred. Second order or higher makes no audible-band difference |
| Hold between filter and modulator | Yes | Inferred: its droop at 20 kHz is 0.046 dB, and the report's total deviation is 0.046 dB |
| Ladder | 127 equal elements picked at random, 0.05% sigma | Inferred. It explains both the white noise floor in the report and its 1.5 dB drop with a full-level tone |
| Digital level | 0 dBFS at 0.8 of the range, so peaks between samples clip above about +1.9 dBFS | Inferred |

## Nexus stage (Singular)

| Property | Value | Basis |
|---|---|---|
| Topology | Discrete, differential, current feedback, class A | Published |
| Response | One pole, -1 dB at 170 kHz | Published figure |
| Transfer curve | Second and third order terms | H2 and H3 of each channel in the report |
| Transistor-level circuit | Not modelled | No schematic, photograph or part list was found |

The higher harmonics in the report, H4 to H10 at -128 to -137 dB, are close to its noise and are not modelled.

## Chassis (both models)

Hum lines, crosstalk and channel balance are set directly from each lab report. Crosstalk rises 6 dB per octave.

## Additions, not part of the unit

| Switch | Values | Basis |
|---|---|---|
| Soft filter | 168 taps per phase, passband to 0.4535 of the sample rate, 120 dB down from 0.5 | Figures of the PMD-200 filter. Windowed sinc, not its coefficients |
| Body | Second harmonic -50 dB and third -64 dB at 0 dBFS and 1 kHz, more below 180 Hz, +0.6 dB shelf below 120 Hz | Own voicing |
| HD | Noise and hum 12 dB lower | Own choice |
| Master, LIM second harmonic | -123.4 / -119.0 dB | Set to the full model's |
