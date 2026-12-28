/**
 * @file tusb_config.h
 * @brief TinyUSB configuration: USB MIDI device on the OTG HS port (external ULPI PHY USB3320)
 * @note  Read by TinyUSB (Middlewares/Third_Party/tinyusb). Only the device stack is used, no host.
 */
#ifndef TUSB_CONFIG_H
#define TUSB_CONFIG_H

/*------------------------- MCU and OS --------------------------*/
#define CFG_TUSB_MCU                OPT_MCU_STM32F7
#define CFG_TUSB_OS                 OPT_OS_NONE         // bare metal: tud_task() is called from the main loop
#define CFG_TUSB_DEBUG              0

/*------------------------- Port --------------------------------*/
// The F769I-Discovery only has a connector on OTG HS, the USB controller number 1 for TinyUSB
#define BOARD_TUD_RHPORT            1
#define CFG_TUD_ENABLED             1
#define CFG_TUD_MAX_SPEED           OPT_MODE_HIGH_SPEED // 480 Mbit/s through the ULPI PHY

/*------------------------- Memory ------------------------------*/
// The USB controller is used without its DMA (slave mode): the CPU copies the packets,
// so the D-cache needs no special handling.
#define CFG_TUD_DWC2_DMA_ENABLE     0
#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN          __attribute__((aligned(4)))

/*------------------------- Device ------------------------------*/
#define CFG_TUD_ENDPOINT0_SIZE      64

/*------------------------- Classes -----------------------------*/
#define CFG_TUD_MIDI                1                   // one MIDI interface (1 in + 1 out port)
#define CFG_TUD_CDC                 0
#define CFG_TUD_MSC                 0
#define CFG_TUD_HID                 0
#define CFG_TUD_VENDOR              0

// MIDI FIFO sizes: at high speed a bulk packet is up to 512 bytes
#define CFG_TUD_MIDI_RX_BUFSIZE     512
#define CFG_TUD_MIDI_TX_BUFSIZE     512

#endif // TUSB_CONFIG_H
