# Board map

What is on the boards, how they connect, and how sure each statement is.

- **Seen:** read from Schiit's own internal photograph of the Yggdrasil+.
- **Published:** stated by Schiit or by the part's data sheet.
- **Inferred:** worked out here. Values marked this way are not readings of the real board.

No public schematic of the Yggdrasil+ was found. The photograph shows a unit with the integrated-DAC analog cards, the type the LIM uses. **No photograph of the Singular's converter card was found**, so that card is modelled from Schiit's description and lab report only.

## Whole unit

```
mains ─ IEC filter ┬─ transformer, digital ─ rectifiers ─ local regulators ─ input, USB, DSP boards
                   └─ transformer, analog ─ rectifier ─ choke ─ 2,200 µF × 4 ─ ±24 V shunt regulators × 2
                                                                                  │            │
USB ×2, AES, coax, BNC, optical ─ input boards ─ DSP board (SHARC) ─ isolators ─ card L      card R
                                                 44 / 48 oscillators              │            │
                                                                              XLR, 2 × RCA  (one card per channel)
```

| Board | Markings seen in the photograph | Contents |
|---|---|---|
| Motherboard | Schiit Audio Yggdrasil MB V1_06 | Two EI transformers, choke L1, 2,200 µF / 50 V reservoirs C27 to C30, test points ±35PS and ±24A, eight TO-220 devices on heatsinks |
| Digital input | SA2025 | XLR, optical, coax and BNC receivers |
| USB | Unison USB v1.1, 2020 | USB input. The photograph predates the Unison 384 boards that the Singular uses |
| DSP | Yggdrasil DSP YD Ver 1.0, 2014 | SHARC processor, two oscillators marked 44 and 48, 16x/8x jumpers J4 and J5, isolators U20 to U23 |
| Analog card, one per channel | Yggy-Analog-3.02, SA2059, 2020 | Converters, I/V, filter, outputs and local regulators. S1 sets left or right |

## LIM analog card, one channel

```
 word ──────► U9A ─ I/V ─ R20 ─┐                 ┌── C ───┐
              U10A ─ I/V ─ R21 ┴─┬── R series ───┴─ LME49724 ─┬─ R39 ─ XLR 2
                                 C across                     │
 complement ► U9B ─ I/V ─ R22 ┬──┴── R series ───┬─ LME49724 ─┼─ R40 ─ XLR 3
              U10B ─ I/V ─ R23 ┘                 └── C ───┘   └─ U8 ─ RCA
```

| Part | Role | Part identity | Value in the model | Value basis |
|---|---|---|---|---|
| U9, U10 | Two dual 16-bit converters | TSSOP-16 seen; DAC8812 published by Schiit, 4 per unit | See [COMPONENTS.md](COMPONENTS.md) | Data sheet and lab report |
| VR node, U4, U5, R14, R26 | Reference and its buffer | Seen, chips not legible | 10 V | Inferred: data-sheet test condition |
| Rfb | I/V feedback, inside the DAC8812 | Published | 5 kΩ | Data sheet |
| C40, C41 | I/V feedback capacitors | Film capacitors, seen | 75 pF | Inferred |
| R20 to R23 | Filter inputs, two per leg | Four through-hole resistors, seen | 2.00 kΩ | Inferred |
| R24 and its twin | Filter feedback | Seen | 1.91 kΩ | Inferred |
| Two series resistors | Filter to op amp | Seen, not legible | 499 Ω | Inferred |
| Centre film capacitor | Across the two legs | Seen | 470 pF | Inferred |
| Two outer film capacitors | Filter feedback | Seen | 150 pF | Inferred |
| Differential op amp | Filter amplifier | LME49724, published by Schiit | 50 MHz, 125 dB | Data sheet |
| R39, R40 | XLR build-out | Seen | 37.4 Ω each | 75 Ω published; the even split is inferred |
| U8, R37, R38, R41 to R43 | Balanced to single-ended | Seen | Not modelled | The plugin's output is the XLR |
| C3, C4, C10 to C28, VR1, U3 | Local regulation, decoupling, logic | Seen. VR1 is a 14-pin part, consistent with the LM723 Schiit names | Only in the supply sketch | Inferred |

The inferred filter values were chosen to give the two published figures: 4.0 V rms at 0 dBFS and about -1 dB at 200 kHz. Other values would give the same result, so they are one possible set.

## Circuit check

[circuit/lim_analog.cir](../circuit/lim_analog.cir) is the card above as an ngspice netlist, and [circuit/psu.cir](../circuit/psu.cir) is the analog supply. `python3 circuit/check.py` runs both:

| | ngspice | Compared with |
|---|---|---|
| Level at the XLR, 0 dBFS | 4.050 V rms | 4.032 V in Schiit's report |
| Response at 20 kHz | -0.008 dB | -0.009 dB in the plugin's filter |
| Response at 200 kHz | -0.93 dB | -0.96 dB in the plugin's filter, -1 dB published |
| Raw supply ripple at 120 Hz | 52 mV | nothing published |
| Ripple after the shunt regulator | below 1 µV | 0.4 to 0.7 µV of 120 Hz at the LIM's output |

The supply's residue at the output depends on wiring and layout that no document describes, so the plugin takes its hum lines from the lab reports instead of from this netlist.
