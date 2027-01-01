# Modal Synth: MIDI implementation

MIDI input over USB on the STM32F769I-Discovery. 

## Connection

| | |
|---|---|
| Port | **USB OTG HS** connector (CN15, micro-AB), high speed (480 Mbit/s) |
| Cable | plain micro-B data cable to the computer. **No OTG adapter**  |
| Device name | **Modal Synth** (manufacturer "Johannes Regnier") |
| USB IDs | 1209:0001 (pid.codes test ID, private development only) |
| Class | USB MIDI 1.0, one MIDI in and one MIDI out port, class-compliant|
| Stack | TinyUSB 0.21.0 (submodule `Middlewares/Third_Party/tinyusb`), code in `Core/Src/usb_midi.c` |

The ST-LINK USB stays connected for power and debugging. MIDI out (synth → computer) is declared
but not used yet.

## Channels

**Omni:** every message type is accepted on all 16 channels.

## Messages

### Note-on / note-off

| Message | Effect |
|---|---|
| Note-on, velocity 1–127 | sets the pitch (`mtof(note)`, MIDI 69 = 440 Hz)  |
| Note-off, or note-on with velocity 0 | no sound change; only tracked for legato |

- **Velocity → strike level:** 127 = a full strike, the same as a tap on the touchscreen.
- **Legato:** **glides** to the new pitch with the portamento time (CC 5).
- **Decay** is not set by notes: it is the last tap's height in the trigger area, or CC 72.


### Pitch bend

| | |
|---|---|
| Range | ±1 to ±12 semitones, set on the **settings tab**; default ±2 |
| Resolution | 14 bit, centre 8192 |
|

### Control changes

 Controls with a center (material, tilt) are centred at **64**.

| CC | MIDI meaning | Synth parameter | Range |
|---:|---|---|---|
| 1 | modulation wheel | morph between spectra A and B | 0 = A … 127 = B |
| 5 | portamento time | legato glide time | 10 ms … 1 s, exponential (default 100 ms) |
| 7 | channel volume | output volume (codec) | 0 … 100 % |
| 10 | pan | stereo spread of the partials | 0 = mono … 127 = wide |
| 16 | general purpose 1 | delay time | ≈ 7 … 743 ms |
| 17 | general purpose 2 | delay feedback | 0 … 1 |
| 18 | general purpose 3 | reverb time | 0 … 1 |
| 19 | general purpose 4 | reverb feedback | 0 … 1 |
| 20 | (undefined) | pan motion (travelling wave) | 0 = still, then 0.02 … 2 Hz |
| 70 | sound variation| strike position| 0 = off, then edge … middle|
| 71 | resonance | material: frequency-dependent damping | 0 = glass, 64 = neutral, 127 = wood |
| 72 | release time | decay | short … long (the same range as a tap's height) |
| 74 | brightness | strike tilt | 0 = dark, 64 = neutral, 127 = bright |
| 76 | vibrato rate | LFO speed | ≈ 0.14 Hz … 3 kHz, exponential (audio rate: ring modulation) |
| 77 | vibrato depth | LFO amount | 0 … 1 |
| 78 | vibrato delay | LFO phase spread across the bands | 0 … 16/16, in 1/16 steps |
| 91 | reverb send | reverb amount | 0 … 1 |
| 93 | effect 3 (chorus) | delay wet | 0 = dry … 127 = wet |
| 120 | all sound off | clears the held-key list (legato) | — |
| 123 | all notes off | clears the held-key list (legato) | — |



### Program change

| Program (0-based) | Program (1-based, e.g. Ableton Live "Pgm") | Effect |
|---|---|---|
| 0 … 63 | 1 … 64 | selects spectrum **A**: list position = program |
| 64 … 127 | 65 … 128 | selects spectrum **B**: list position = program − 64 |

Current spectra, in list order (positions 0–6): bell 1, bell 2, gong, chord, saw, square, 808 CB.

## Timing

MIDI is processed in interrupts, independently of the GUI:

- The USB interrupt (priority 15, below the audio DMA at 14) queues the received data and pends
  PendSV (priority 15), which parses the MIDI about 5 µs later. It preempts the GUI.
- **Notes and pitch bend** go straight to the audio side. The audio computes 256 frames at a time
  and picks them up at the start of its next block: 0–5.8 ms at 44.1 kHz. Within that block, pitch
  and the smoothed parameters are updated every 32 samples (0.73 ms).
- **Control changes and program changes** move the controls on screen, and the controls set the
  parameters. They are applied in the main loop before the next GUI frame (typically within ~20 ms,
  up to ~45 ms while switching tabs). 
 

