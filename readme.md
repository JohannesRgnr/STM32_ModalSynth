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

### Build
- Clone with submodules: `git clone --recursive …` (LVGL, TinyUSB)
- MIDI: connect the **USB OTG HS** port with a plain micro-B cable (no OTG adapter)


_____________________________________________________

Except as otherwise noted, all files are

    Copyright (c) 2026 Johannes Regnier

For information on usage and redistribution, and for a Disclaimer of Warranty and Limitation of Liability, see LICENSE.
