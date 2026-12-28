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
#include "lvgl.h"         // lv_snprintf (status text)

#include <math.h>
#include "help_func.h"    // line_t, mtof
#include "exciter.h"      // Trigger_NoteLevel
#include "lcd.h"          // GUI_setControl

/* The synth state that a note changes (same as a tap in the trigger area, see touchpad.c) */
extern line_t exciterAmp, freq;
extern volatile uint8_t freqJump;

/** Velocity range: velocity 127 = a full strike (like a tap), velocity 1 = VELOCITY_RANGE_DB quieter */
#define VELOCITY_RANGE_DB   40.0f


/** Pitch limits: the frequencies of MIDI notes 0 and 127, so a bend can't push the pitch out of range */
#define PITCH_MIN_HZ        8.1758f
#define PITCH_MAX_HZ        12543.85f

/* Pitch bend state */
static float bendRange = 2.0f;      // semitones up and down (1..12, set from the settings tab)
static float bendNorm  = 0.0f;      // last bend wheel position, -1 .. +1
static float pitchBase = 0.0f;      // the unbent pitch of the sounding note (Hz)
static float pitchSent = 0.0f;      // the last value this file wrote into freq.dst

/**
 * Set the target pitch = unbent pitch * bend, clamped to the MIDI note range.
 * If freq.dst changed since our last write, a tap set a new (unbent) pitch: it becomes the base.
 */
static void apply_pitch(void)
{
    if (freq.dst != pitchSent)
        pitchBase = freq.dst;

    float f = pitchBase * exp2f(bendRange * bendNorm / 12.0f);
    f = (f < PITCH_MIN_HZ) ? PITCH_MIN_HZ : (f > PITCH_MAX_HZ) ? PITCH_MAX_HZ : f;

    freq.dst  = f;                  // the audio side glides there (30 ms)
    pitchSent = f;
}

void USB_MIDI_SetBendRange(int semitones)
{
    bendRange = (float)((semitones < 1) ? 1 : (semitones > 12) ? 12 : semitones);
    apply_pitch();                  // a held bend follows the new range at once
}

volatile uint32_t midiRxCount = 0;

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
    // The interrupt only queues events; the real work happens in tud_task(), in the main loop.
    HAL_NVIC_SetPriority(OTG_HS_IRQn, 15, 0);

    // No VBUS sensing on this board's HS port: the device connects as soon as the stack starts
    tud_configure_dwc2_t cfg = CFG_TUD_CONFIGURE_DWC2_DEFAULT;
    cfg.vbus_sensing = false;
    tud_configure(BOARD_TUD_RHPORT, TUD_CFGID_DWC2, &cfg);

    // Start the device stack on OTG HS (TinyUSB enables the interrupt itself)
    const tusb_rhport_init_t init = { .role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_AUTO };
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
    for (unsigned i = 0; i < sizeof(cc_map) / sizeof(cc_map[0]); i++)
    {
        if (cc_map[i].cc == cc)
        {
            GUI_setControl(cc_map[i].control, value);
            return;
        }
    }
}

/**
 * Note-on: new pitch (no glide) and a strike whose level follows the velocity
 * @param note MIDI note number 0..127
 * @param velocity 1..127
 */
static void midi_noteOn(uint8_t note, uint8_t velocity)
{
    // velocity -> strike amplitude in dB (0 dB at 127), then to the envelope start value:
    // amplitude = level^2, so level = 10^(dB / 40)
    const float dB    = -VELOCITY_RANGE_DB * (127.0f - (float)velocity) / 126.0f;
    const float level = powf(10.0f, dB / 40.0f);

    pitchBase = mtof((float)note);
    pitchSent = freq.dst;           // so that apply_pitch keeps the new base
    apply_pitch();                  // includes a held bend; the audio side picks it up at the next control update
    freqJump = 1;                   // new note: jump, no glide
    Trigger_NoteLevel(&exciterAmp, level);
}

/**
 * Pitch bend: shift the sounding pitch (from MIDI or from a tap) by up to +-bendRange semitones.
 * The pitch glides there (the audio side's 30 ms glide), so bend steps are smooth.
 * @param value 14-bit bend value, 0..16383, center 8192
 */
static void midi_pitchBend(uint16_t value)
{
    bendNorm = ((float)value - 8192.0f) / 8192.0f;      // -1 .. +0.9999
    apply_pitch();
}

void USB_MIDI_Task(void)
{
    tud_task();     // enumeration, transfers: everything the USB interrupt queued

    // Received MIDI, as USB-MIDI packets of 4 bytes:
    //   [0] cable number (high nibble) and code index number (low nibble, = the message type)
    //   [1] status byte (message type + channel), [2] [3] data bytes
    // All channels are accepted (omni).
    uint8_t packet[4];
    while (tud_midi_available() && tud_midi_packet_read(packet))
    {
        midiRxCount++;

        switch (packet[0] & 0x0F)
        {
        case 0x9:                                   // note-on
            if (packet[3] > 0)
                midi_noteOn(packet[2], packet[3]);
            // velocity 0 = note-off: ignored, like any note-off (struck instrument, rings out)
            break;
        case 0xB:                                   // control change
            midi_controlChange(packet[2], packet[3]);
            break;
        case 0xE:                                   // pitch bend: LSB, MSB (7 bits each)
            midi_pitchBend((uint16_t)(packet[2] | (packet[3] << 7)));
            break;
        case 0x8:                                   // note-off: ignored
        default:                                    // everything else: for now ignored
            break;
        }
    }
}

void USB_MIDI_StatusText(char *buf, unsigned len)
{
    lv_snprintf(buf, len, "%d%d%d%d", tusb_inited() ? 1 : 0, tud_connected() ? 1 : 0, tud_mounted() ? 1 : 0,
                tud_speed_get() == TUSB_SPEED_HIGH ? 1 : 0);
}

/** USB OTG HS interrupt (the name comes from the vector table in startup_stm32f769xx.s) */
void OTG_HS_IRQHandler(void)
{
    tusb_int_handler(BOARD_TUD_RHPORT, true);
}

/** Millisecond time for TinyUSB (needed without an RTOS) */
uint32_t tusb_time_millis_api(void)
{
    return HAL_GetTick();
}
