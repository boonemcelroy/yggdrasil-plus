// Yggdrasil+ emulation
// Precision.h - how the converter cards treat the audio.
//
//   Unit    as the hardware does it: LIM rounds to 16 bits with dither and
//           noise shaping, Singular to 7 bits at 6 MHz. Tuned to Schiit's lab
//           reports.
//   Hd      the same converters, with nothing lost to rounding: LIM's ladder
//           still switches on 16-bit codes, but what lies below the last bit
//           travels alongside. Analog noise and hum are 12 dB lower, and the
//           Singular's ladder noise is shaped out of the audio band.
//   Master  the tone without the converter: the card's transfer curve,
//           response and crosstalk in 64-bit floating point. No codes, no
//           dither, no noise, no hum, and no ceiling at full scale.

#pragma once

namespace yggdrasil {

enum class Precision { Unit = 0, Hd = 1, Master = 2 };

constexpr double kHdQuieterDb = 12.0;

} // namespace yggdrasil
