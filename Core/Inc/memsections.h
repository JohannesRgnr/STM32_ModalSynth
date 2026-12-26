/**
 * @file memsections.h
 * @author Johannes R.
 * @brief  Placement of code and data in the tightly coupled memories (see the linker script)
 * @version 
 * @date 26.12.26
 * @note
 */

#ifndef MODAL_SYNTH_MEMSECTIONS_H
#define MODAL_SYNTH_MEMSECTIONS_H


/** Function runs from ITCM (zero wait state, no instruction cache involved).
 *  Copied there at startup by ITCM_Init(): must not be called before it. */
#define ITCM_CODE   __attribute__((section(".itcm_text")))

/** Variable lives in DTCM (never cached). NOT zeroed or initialised at startup. */
#define DTCM_DATA   __attribute__((section(".dtcm")))

#endif //MODAL_SYNTH_MEMSECTIONS_H


