/**
* @file usb_midi.h
 * @brief USB MIDI device on the OTG HS port (TinyUSB, external ULPI PHY USB3320)
 */
#ifndef MODAL_SYNTH_USB_MIDI_H
#define MODAL_SYNTH_USB_MIDI_H

#include <stdint.h>

/** Set up the ULPI pins, USB clocks and interrupt, and start the TinyUSB device stack. Call once, after HAL_Init. */
void USB_MIDI_Init(void);

/** Run the USB stack and MIDI parsing. Called from PendSV_Handler only (pended by the USB interrupt). */
void USB_MIDI_PendSV(void);

/** Apply the MIDI changes that need the GUI (CCs, program changes, the note display). Main loop only (LVGL). */
void USB_MIDI_GuiTask(void);

/** Pitch bend range in semitones up and down (clamped to 1..12). A held bend follows at once. */
void USB_MIDI_SetBendRange(int semitones);

#endif //MODAL_SYNTH_USB_MIDI_H

