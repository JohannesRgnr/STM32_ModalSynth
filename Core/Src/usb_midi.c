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

void USB_MIDI_Task(void)
{
    tud_task();     // enumeration, transfers: everything the USB interrupt queued

    // Read the received MIDI packets (4 bytes each: cable/code index, then up to 3 MIDI bytes).
    // For now only counted; step M3 turns them into notes.
    uint8_t packet[4];
    while (tud_midi_available() && tud_midi_packet_read(packet))
        midiRxCount++;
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
