/**
 * @file usb_midi.h
 * @brief USB MIDI device on the OTG HS port (TinyUSB, external ULPI PHY USB3320)
 */
#ifndef MODAL_SYNTH_USB_MIDI_H
#define MODAL_SYNTH_USB_MIDI_H

#include <stdint.h>

/** Set up the ULPI pins, USB clocks and interrupt, and start the TinyUSB device stack. Call once, after HAL_Init. */
void USB_MIDI_Init(void);

/** Run the USB stack and handle received MIDI. Call often from the main loop (never from an interrupt). */
void USB_MIDI_Task(void);

/** USB state for testing, as four digits 0/1: stack started, bus connected (reset seen), configured by the host, high speed */
void USB_MIDI_StatusText(char *buf, unsigned len);

/** Pitch bend range in semitones up and down (clamped to 1..12). A held bend follows at once. */
void USB_MIDI_SetBendRange(int semitones);

/** Number of MIDI messages received since startup (test counter, shown on the load label) */
extern volatile uint32_t midiRxCount;

#endif //MODAL_SYNTH_USB_MIDI_H
