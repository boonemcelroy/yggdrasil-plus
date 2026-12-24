# Yggdrasil+ emulation

![The plugin's window](docs/panel.png)

**wavRely Yggdrasil Plus 1.4.0** puts your audio through a model of the Schiit Yggdrasil+ DAC. Choose either converter: **LIM** (Less Is More) or **Singular**. It runs as VST3 and standalone on Windows, macOS and Linux, Audio Unit on macOS and LV2 on Linux.

This is an independent project. It is not made, endorsed or supported by Schiit Audio.

## Controls

The window shows the whole black unit on a black glass table, modelled in Blender. The viewpoint, sizes and light were matched to Schiit's product photograph. Click the buttons, or the lamps and symbols themselves. Drag the window's edge to resize it.

| On the panel | What it does |
|---|---|
| Left button | Switches between LIM (first lamp) and Singular (second lamp) |
| Centre button | Bypass: passes the input through bit for bit. The input and rate lamps go out |
| Right button | Steps through NOS (triangle), phase invert (cross), both, neither |
| Square, ring, ring with line, three dots | HD, Soft filter, Body, Master (see below) |
| 44, 48, X1 to X8 lamps | Show the session's sample rate |

- **LIM:** four 16-bit DAC8812 converters with an op-amp output stage.
- **Singular:** 7-bit, 6 MHz modulator, resistor ladder and discrete output stage.
- **NOS:** bypasses the closed-form digital filter.

The line at the bottom of the window says what is on. The choice of what each button and lamp does is this project's: I could not read the owner's manual, so the hardware's may differ. The maker's logo is replaced by a plain emblem, on the front and on the top.

The level is unchanged: 0 dBFS in is 0 dBFS out. The real unit is very clean, so expect a very small effect. NOS is the one setting that changes the tone clearly, because it rolls off the treble by 2.6 dB at 20 kHz in a 48 kHz session.

## Four additions

These are this project's own. The real unit does not have them. All are off at first, and with all four off the output is bit for bit that of version 1.3.0. They work with either converter and can be combined.

| Symbol | Switch | What it does |
|---|---|---|
| Square | **HD** | Keeps the converters, but nothing is lost to their rounding, and noise and hum are 12 dB lower. Silence drops from -106 to -126 dBFS on LIM and from -103 to -133 dBFS or lower on Singular. The harmonics stay |
| Ring | **Soft filter** | A gentler digital filter with the figures of the PMD-200. At 44.1 kHz it is flat to 20 kHz and 5.5 dB down at 21 kHz. No effect in NOS |
| Ring with line | **Body** | Added warmth: second harmonic at -50 dB and third at -64 dB for a full-scale 1 kHz tone, about twice as much in the deep bass, and up to 0.6 dB more lows |
| Three dots | **Master** | The unit's tone in 64-bit floating point: its harmonics, response and crosstalk, without converter rounding, dither, noise or hum. It does not clip above 0 dBFS. Takes the place of HD while both are on |

Without Master, peaks beyond full scale clip as in the modelled converters: LIM above about +10 dBFS, Singular above about +1.9 dBFS.

## Sample rate and bit depth

What goes in is what comes out: the same sample rate, number of samples and precision.

- **In a host,** audio stays 32-bit or 64-bit float, whichever the host sends, at the session's rate. The rates and bit depths of the converters exist only inside the model.
- **With the WAV renderer,** the output file keeps the input file's rate, bit depth, sample type, channels and length. 8, 16, 24 and 32-bit PCM and 32 and 64-bit float work. Depths up to 24 bits are dithered.
- **The host sets the depth of exported files.** A plugin never sees whether a file was 16 or 24-bit, so choose the export format in the host.
- **The standalone app** starts with its input muted, to prevent feedback. Turn that off in its audio settings to hear anything.

## Known and inferred

| | LIM | Singular |
|---|---|---|
| Level, distortion, noise, crosstalk, hum | Schiit's lab report, 2021 | Schiit's lab report, 2025 |
| Converter | DAC8812 data sheet. Individual chips chosen to match the report's harmonics | Architecture published. Modulator order and ladder details inferred |
| Analog stage | Layout read from Schiit's photograph. Component values inferred | Response and distortion only. No photograph or schematic was found |
| Digital filter | Published behaviour, inferred coefficients | Same |

No public schematic exists that I could find, so this is a reconstruction, not a trace of the real board. Every part is listed with its basis in [docs/BOARD.md](docs/BOARD.md) and [docs/COMPONENTS.md](docs/COMPONENTS.md).

## Against Schiit's lab reports

| | LIM, Schiit | LIM, plugin | Singular, Schiit | Singular, plugin |
|---|---|---|---|---|
| Output, V rms | 4.032 / 4.027 | 4.032 / 4.027 | 4.096 / 4.094 | 4.096 / 4.094 |
| THD+N, % | 0.00118 / 0.00176 | 0.00105 / 0.00163 | 0.00098 / 0.00100 | 0.00095 / 0.00098 |
| SNR, A-weighted, dB | 110.8 / 110.7 | 110.8 / 110.8 | 105.1 / 105.3 | 105.3 / 105.3 |
| Second harmonic, dB | -125.8 / -121.2 | -123.5 / -119.1 | -123.7 / -115.9 | -123.0 / -115.9 |
| Third harmonic, dB | -108.4 / -101.7 | -109.0 / -101.3 | -102.4 / -102.1 | -102.4 / -102.1 |
| Crosstalk at 10 kHz, dB | -126.6 / -119.2 | -125.8 / -119.2 | -121.9 / -116.3 | -122.5 / -116.2 |

Left / right. The model was tuned to these reports, so the table confirms the tuning. It has not been compared with a real unit. The full set is in [docs/MEASUREMENTS.md](docs/MEASUREMENTS.md).

## Install

- **Windows:** run the Setup program, or copy the whole `wavRely Yggdrasil Plus.vst3` folder to `C:\Program Files\Common Files\VST3`.
- **Linux:** copy `wavRely Yggdrasil Plus.vst3` to `~/.vst3`, or the `.lv2` folder to `~/.lv2`.
- **macOS (11 or later, Apple silicon or Intel):** copy the `.component` to `~/Library/Audio/Plug-Ins/Components` and the `.vst3` to `~/Library/Audio/Plug-Ins/VST3`. If macOS refuses to open them, run `xattr -dr com.apple.quarantine` on each. To build them yourself, install Xcode and [CMake](https://cmake.org/download) and double-click `build-mac.command`.

The ready-made plugins are not code-signed, so Windows and macOS may warn about them.

## Testing status

- **Linux:** the VST3 passes pluginval at strictness 10 and the included host test, in 32 and 64 bits, at 44.1 to 384 kHz.
- **Windows:** built on Windows by GitHub, where the installer is run and the installed VST3 passes pluginval at strictness 5.
- **macOS:** built on a Mac by GitHub for Apple silicon and Intel, where the Audio Unit passes Apple's `auval` and the VST3 passes pluginval at strictness 5.
- **Renderer:** 216 files, at 17 sample rates from 8 to 768 kHz and 6 bit depths, came out in the format they went in.
- It has not been tried in a commercial DAW.

## Build from source

You need CMake 3.22 or later, a C++17 compiler and an internet connection. CMake downloads JUCE 9.0.7 itself. The Linux packages are listed in [build.yml](.github/workflows/build.yml).

```sh
cmake -S . -B build -DYGGDRASIL_BUILD_PLUGIN=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

On GitHub, the included workflow builds all three systems, with a Windows installer, on every push.

Check that files keep their format: `python3 tools/format_test.py build/yggdrasil_render`

Render the pictures again (needs `pip install bpy shapely pillow numpy`): `python3 faceplate/faceplate.py --out assets`. The finished scene is `faceplate/panel.blend`.

Render a WAV file without a host: `build/yggdrasil_render in.wav out.wav [lim|singular] [nos] [invert] [hd] [soft] [body] [master]`

## Documents

- [Design and latency](docs/DESIGN.md)
- [Board map](docs/BOARD.md)
- [Component models](docs/COMPONENTS.md)
- [Measurements](docs/MEASUREMENTS.md)
- [Sources](docs/SOURCES.md)

## Licences

JUCE 9 has its own [licence terms](https://github.com/juce-framework/JUCE/blob/9.0.7/LICENSE.md). No licence has been chosen for this project's own code.
