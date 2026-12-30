## Physical Modeling Modal synthesizer on STM32F769i-Disco board, with touchscreen support, USB MIDI and built-in effects.


- 16-band resonator filterbank, with live level display per partial
- Spectrum interpolation/morphing by finger swiping the spectrum area
- Timbre controls: material (frequency-dependent damping), strike tilt, strike position
- 16-phase LFO for individual amplitude modulation of each partial, with up to audio-rate modulation (= ring modulation)
- Per-partial stereo spread, with traveling pan motion
- Stereo ping-pong delay (tape-delay style) and stereo reverberation
- USB MIDI device: notes with velocity, legato glide, pitch bend (±1–12 semitones), CCs, program changes (see [MIDI.md](MIDI.md))
- Touchscreen support, LVGL-based GUI


![GUI](IMG_0895.jpg "GUI")


### TODO:
- [x] 2nd GUI page for effects settings
- [ ] Load new spectra definitions via SD Card
- [x] USB device mode for MIDI control
- [x] double buffering to prevent display flickering

## Building

Two toolchains are supported, both as CMake presets (CLion shows them as profiles):

| Preset | Compiler | Notes |
|---|---|---|
| `Debug` | GCC (`arm-none-eabi-gcc` on the PATH) | `-Og -g3` |
| `Release` | GCC | `-O3`, LTO |
| `Release-clang` | ST Arm Clang (`starm-clang`) | `-O3`, full LTO with lld, full newlib: the fastest build (audio ~41 % vs ~51 % with GCC) |

**GCC:** Arm GNU Toolchain, `arm-none-eabi-gcc` must be on the PATH.

**ST Arm Clang:** install [STM32CubeCLT](https://www.st.com/en/development-tools/stm32cubeclt.html) (contains `st-arm-clang` and `GNU-tools-for-STM32`). The preset expects it in `/opt/ST/STM32CubeCLT_1.23.0`; for another version, change `STM32CLT` in `CMakePresets.json`. The hybrid configuration uses clang with GNU newlib and the same linker script, linked by lld (needed for LTO).

After changing a toolchain file or the CubeCLT path: Tools → CMake → Reset Cache and Reload.

With lld there is no memory usage summary after the build; check the sizes with
`arm-none-eabi-size -A build/Release-clang/Modal_synth.elf`.



_____________________________________________________

Except as otherwise noted, all files are

    Copyright (c) 2026 Johannes Regnier

For information on usage and redistribution, and for a Disclaimer of Warranty and Limitation of Liability, see LICENSE.
