/**
 * @file usb_midi.c
 * @brief USB MIDI device on the OTG HS port (TinyUSB, external ULPI PHY USB3320)
 * @note  The hardware setup (pins, clocks, interrupt) is done here by hand, not by CubeMX, so that
 *        regenerating the CubeMX code cannot interfere: TinyUSB drives the USB controller registers itself
 *        and does not use ST's HAL PCD driver.
 */
#include "usb_midi.h"
#include "stm32f7xx_hal.h"
#include "tusb.h"
#include <math.h>
#include "help_func.h"    // line_t, mtof
#include "exciter.h"      // Trigger_NoteLevel
#include "lcd.h"          // GUI_setControl
#include "audio.h"        // pitchBendTarget, AUDIO_SetPitchGlideTime, GLIDE_TIME
#include <stdbool.h>

/* The synth state that a note changes (same as a tap in the trigger area, see touchpad.c) */
extern line_t exciterAmp, freq;
extern volatile uint8_t freqJump;

/** Velocity range: velocity 127 = a full strike (like a tap), velocity 1 = VELOCITY_RANGE_DB quieter */
#define VELOCITY_RANGE_DB   40.0f

/* Pitch bend state. The bend itself is applied on the audio side (pitchBendTarget), as an offset
   to whatever pitch is sounding, from MIDI or from a tap; the clamp to the MIDI note range is there too. */
static float bendRange = 2.0f;      // semitones up and down (1..12, set from the settings tab)
static float bendNorm  = 0.0f;      // last bend wheel position, -1 .. +1

static void apply_bend(void)
{
    pitchBendTarget = bendRange * bendNorm * (0.693147f / 12.0f);   // semitones -> log frequency ratio
}

void USB_MIDI_SetBendRange(int semitones)
{
    bendRange = (float)((semitones < 1) ? 1 : (semitones > 12) ? 12 : semitones);
    apply_bend();                   // a held bend follows the new range at once
}

/* Legato: a note played while another key is held glides to its pitch (and still strikes) */
static uint32_t heldKeys[4];        // one bit per MIDI note, set by note-on, cleared by note-off
static float portamentoTime = 0.1f; // legato glide time constant (s), CC 5

static bool any_key_held(void)
{
    return (heldKeys[0] | heldKeys[1] | heldKeys[2] | heldKeys[3]) != 0;
}

/* ---- Hand-over to the main loop: LVGL may only be called from there ----
   The MIDI handler writes the latest value, then sets its bit in pendingMask; USB_MIDI_GuiTask()
   takes all bits at once. Several CCs to one control within a GUI frame collapse into the last value.
   The atomics matter from S3 on, when the handler runs in an interrupt and can preempt the main loop. */
#define PEND_SPECTRUM_A   (1u << 24)
#define PEND_SPECTRUM_B   (1u << 25)
#define PEND_NOTE         (1u << 26)
_Static_assert(GUI_CTRL_COUNT <= 24, "pendingMask: control bits overlap the other flags");

static uint32_t         pendingMask;                // bit i = control i (gui_control_t), plus the flags above
static volatile uint8_t pendingCC[GUI_CTRL_COUNT];  // latest MIDI value per control
static volatile uint8_t pendingSpectrum[2];         // latest program change per side (A, B)
static volatile uint8_t pendingNote, pendingVelocity;

/** Publish: the values written before are visible to the main loop when it sees the bits */
static void pend(uint32_t bits)
{
    __atomic_fetch_or(&pendingMask, bits, __ATOMIC_RELEASE);
}

/**
 * ULPI interface to the USB3320 PHY: 12 pins, all on alternate function 10 (OTG_HS).
 * CLK PA5, D0 PA3, D1 PB0, D2 PB1, D3 PB10, D4 PB11, D5 PB12, D6 PB13, D7 PB5,
 * STP PC0, NXT PH4, DIR PI11 (the same pins as the ULPI labels in Modal_synth.ioc)
 */
static void USB_ULPI_PinsInit(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_NOPULL;
    gpio.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;     // ULPI runs at 60 MHz
    gpio.Alternate = GPIO_AF10_OTG_HS;

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOH_CLK_ENABLE();
    __HAL_RCC_GPIOI_CLK_ENABLE();

    gpio.Pin = GPIO_PIN_3 | GPIO_PIN_5;                                     // D0, CLK
    HAL_GPIO_Init(GPIOA, &gpio);

    gpio.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_5 | GPIO_PIN_10 |         // D1, D2, D7, D3,
               GPIO_PIN_11 | GPIO_PIN_12 | GPIO_PIN_13;                     // D4, D5, D6
    HAL_GPIO_Init(GPIOB, &gpio);

    gpio.Pin = GPIO_PIN_0;                                                  // STP
    HAL_GPIO_Init(GPIOC, &gpio);

    gpio.Pin = GPIO_PIN_4;                                                  // NXT
    HAL_GPIO_Init(GPIOH, &gpio);

    gpio.Pin = GPIO_PIN_11;                                                 // DIR
    HAL_GPIO_Init(GPIOI, &gpio);
}

void USB_MIDI_Init(void)
{
    USB_ULPI_PinsInit();

    // USB OTG HS controller and its ULPI interface (the 60 MHz ULPI clock comes from the PHY)
    __HAL_RCC_USB_OTG_HS_ULPI_CLK_ENABLE();
    __HAL_RCC_USB_OTG_HS_CLK_ENABLE();

    // Lowest priority (15): below the audio DMA (14), so USB can never delay the audio.
    // The interrupt only queues events; the work happens in tud_task(), in PendSV (USB_MIDI_PendSV).
    HAL_NVIC_SetPriority(OTG_HS_IRQn, 15, 0);

    // No VBUS sensing on this board's HS port: the device connects as soon as the stack starts
    tud_configure_dwc2_t cfg = CFG_TUD_CONFIGURE_DWC2_DEFAULT;
    cfg.vbus_sensing = false;
    tud_configure(BOARD_TUD_RHPORT, TUD_CFGID_DWC2, &cfg);

    // Start the device stack on OTG HS (TinyUSB enables the interrupt itself)
    const tusb_rhport_init_t init = { .role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_AUTO };

    // PendSV runs the USB stack and MIDI (see USB_MIDI_PendSV): lowest priority, below the audio
    HAL_NVIC_SetPriority(PendSV_IRQn, 15, 0);

    tusb_init(BOARD_TUD_RHPORT, &init);
}

/**
 * CC numbers -> parameters. Standard meanings where MIDI has one (1 mod wheel, 7 volume, 10 pan,
 * 71-74 sound controllers, 76-78 vibrato, 91 reverb, 93 effect 3), general purpose 16-20 for the rest.
 */
static const struct { uint8_t cc; gui_control_t control; } cc_map[] =
{
    {  1, GUI_CTRL_MORPH      },    // mod wheel          -> morph A / B
    {  7, GUI_CTRL_VOLUME     },    // channel volume     -> volume
    { 10, GUI_CTRL_SPREAD     },    // pan                -> stereo spread
    { 16, GUI_CTRL_DELAY_TIME },    // general purpose 1
    { 17, GUI_CTRL_DELAY_FBK  },    // general purpose 2
    { 18, GUI_CTRL_RVB_TIME   },    // general purpose 3
    { 19, GUI_CTRL_RVB_FBK    },    // general purpose 4
    { 20, GUI_CTRL_MOTION     },    // undefined          -> pan motion
    { 70, GUI_CTRL_STRIKE     },    // sound variation    -> strike position
    { 71, GUI_CTRL_MATERIAL   },    // resonance          -> material
    { 72, GUI_CTRL_DECAY      },    // release time       -> decay
    { 74, GUI_CTRL_TILT       },    // brightness         -> tilt
    { 76, GUI_CTRL_LFO_SPEED  },    // vibrato rate       -> LFO speed
    { 77, GUI_CTRL_LFO_AMP    },    // vibrato depth      -> LFO amount
    { 78, GUI_CTRL_LFO_PHASE  },    // vibrato delay      -> LFO phase spread
    { 91, GUI_CTRL_RVB_AMOUNT },    // reverb send        -> reverb amount
    { 93, GUI_CTRL_DELAY_WET  },    // effect 3 (chorus)  -> delay wet
};

static void midi_controlChange(uint8_t cc, uint8_t value)
{
    // CCs handled here, without a screen control
    if (cc == 5)                    // portamento time: legato glide 10 ms .. 1 s, exponential
    {
        portamentoTime = 0.01f * powf(100.0f, (float)value / 127.0f);
        return;
    }
    if (cc == 120 || cc == 123)     // all sound off / all notes off: forget held keys (missed note-offs)
    {
        heldKeys[0] = heldKeys[1] = heldKeys[2] = heldKeys[3] = 0;
        return;
    }

    for (unsigned i = 0; i < sizeof(cc_map) / sizeof(cc_map[0]); i++)
    {
        if (cc_map[i].cc == cc)
        {
            pendingCC[cc_map[i].control] = value;       // the GUI applies it in the main loop
            pend(1u << cc_map[i].control);
            return;
        }
    }
}

/**
 * Note-on: new pitch and a strike whose level follows the velocity.
 * Played while another key is held (legato), the pitch glides there with the portamento time;
 * otherwise it jumps.
 * @param note MIDI note number 0..127
 * @param velocity 1..127
 */
static void midi_noteOn(uint8_t note, uint8_t velocity)
{
    // velocity -> strike amplitude in dB (0 dB at 127), then to the envelope start value:
    // amplitude = level^2, so level = 10^(dB / 40)
    const float dB    = -VELOCITY_RANGE_DB * (127.0f - (float)velocity) / 126.0f;
    const float level = powf(10.0f, dB / 40.0f);

    if (any_key_held())
        AUDIO_SetPitchGlideTime(portamentoTime);    // legato: glide from the sounding pitch
    else
        AUDIO_SetPitchGlideTime(GLIDE_TIME);

    // Order matters once this runs in an interrupt (S3): the audio interrupt can come in between
    // any two lines. The new pitch first, then the jump flag (else it could jump to the old pitch),
    // then the strike.
    freq.dst = mtof((float)note);
    if (!any_key_held())
        freqJump = 1;                               // new phrase: jump, no glide
    Trigger_NoteLevel(&exciterAmp, level);

    heldKeys[note >> 5] |= 1u << (note & 31);

    pendingNote = note;                             // the ripple on the pad, drawn by the main loop
    pendingVelocity = velocity;
    pend(PEND_NOTE);
}

/** Note-off: only tracks which keys are held (for legato); the sound rings out */
static void midi_noteOff(uint8_t note)
{
    heldKeys[note >> 5] &= ~(1u << (note & 31));
}

/**
 * Pitch bend: shift the sounding pitch (from MIDI or from a tap) by up to +-bendRange semitones.
 * The audio side smooths the bend with the short glide (GLIDE_TIME), so bend steps are smooth.
 * @param value 14-bit bend value, 0..16383, centre 8192
 */
static void midi_pitchBend(uint16_t value)
{
    bendNorm = ((float)value - 8192.0f) / 8192.0f;      // -1 .. +0.9999
    apply_bend();
}

static void midi_process(void)
{
    tud_task();     // enumeration, transfers: everything the USB interrupt queued

    // Received MIDI, as USB-MIDI packets of 4 bytes:
    //   [0] cable number (high nibble) and code index number (low nibble, = the message type)
    //   [1] status byte (message type + channel), [2] [3] data bytes
    // All channels are accepted (omni).
    uint8_t packet[4];
    while (tud_midi_available() && tud_midi_packet_read(packet))
    {
        switch (packet[0] & 0x0F)
        {
            case 0x9:                                   // note-on (velocity 0 = note-off)
                if (packet[3] > 0)
                    midi_noteOn(packet[2], packet[3]);
                else
                    midi_noteOff(packet[2]);
                break;

            case 0x8:                                   // note-off
                midi_noteOff(packet[2]);
                break;

            case 0xB:                                   // control change
                midi_controlChange(packet[2], packet[3]);
                break;

            case 0xC:                                   // program change: 0-63 -> spectrum A, 64-127 -> B
                pendingSpectrum[packet[2] >= 64] = packet[2] & 63;
                pend((packet[2] >= 64) ? PEND_SPECTRUM_B : PEND_SPECTRUM_A);
                break;

            case 0xE:                                   // pitch bend: LSB, MSB (7 bits each)
                midi_pitchBend((uint16_t)(packet[2] | (packet[3] << 7)));
                break;

            default:                                    // everything else: for now ignored
                break;
        }
    }
}

/* ---- MIDI processing in PendSV ----
   The USB interrupt only queues events. TinyUSB calls tud_event_hook_cb() for each one; it pends
   PendSV, the Cortex-M's own software interrupt (a core exception like SysTick, tied to no peripheral,
   triggered only by software). PendSV_Handler (stm32f7xx_it.c) calls USB_MIDI_PendSV(), which runs the
   USB stack and the MIDI parsing.
   Priority 15 (lowest, like the USB interrupt): it preempts the main loop and LVGL at any moment,
   but never the audio DMA interrupt (14). So MIDI no longer waits for the GUI.
   Note: an RTOS (FreeRTOS) would take PendSV for itself; MIDI would then become a task. */

/* TEMP (S3): worst time from the USB interrupt to the MIDI handling, in µs (Live Watch) */
volatile uint32_t midiDelayMaxUs = 0;
static volatile uint32_t usbIrqCyc;     // DWT cycle count at the last USB interrupt

void tud_event_hook_cb(uint8_t rhport, uint32_t eventid, bool in_isr)
{
    (void)rhport; (void)eventid; (void)in_isr;
    SCB->ICSR = SCB_ICSR_PENDSVSET_Msk;     // pend PendSV: midi_process() runs as soon as nothing more important runs
}

void USB_MIDI_PendSV(void)
{
    /* TEMP (S3) measurement: delay since the last USB interrupt, worst value per second */
    // static uint32_t delayMax = 0, windowStart = 0;
    // const uint32_t d = DWT->CYCCNT - usbIrqCyc;
    // if (d > delayMax) delayMax = d;
    // if (HAL_GetTick() - windowStart >= 1000) {
    //     midiDelayMaxUs = delayMax / (SystemCoreClock / 1000000);
    //     delayMax = 0;
    //     windowStart = HAL_GetTick();
    // }

    midi_process();
}


void USB_MIDI_GuiTask(void)
{
    // Take all pending bits at once (atomic: from S3 on, the MIDI interrupt may set new ones meanwhile;
    // those then wait for the next pass)
    const uint32_t bits = __atomic_exchange_n(&pendingMask, 0, __ATOMIC_ACQUIRE);
    if (bits == 0)
        return;

    for (unsigned c = 0; c < GUI_CTRL_COUNT; c++)
        if (bits & (1u << c))
            GUI_setControl((gui_control_t)c, pendingCC[c]);     // slider + its callback, as before

    if (bits & PEND_SPECTRUM_A) GUI_selectSpectrum(0, pendingSpectrum[0]);
    if (bits & PEND_SPECTRUM_B) GUI_selectSpectrum(1, pendingSpectrum[1]);
    if (bits & PEND_NOTE)       GUI_triggerNote((float)pendingNote, pendingVelocity);
}

/** USB OTG HS interrupt (the name comes from the vector table in startup_stm32f769xx.s) */
void OTG_HS_IRQHandler(void)
{
    // usbIrqCyc = DWT->CYCCNT;            // TEMP (S3) measurement
    tusb_int_handler(BOARD_TUD_RHPORT, true);
}

/** Millisecond time for TinyUSB (needed without an RTOS) */
uint32_t tusb_time_millis_api(void)
{
    return HAL_GetTick();
}
 