/**
* @file LUTs.h
* @author Johannes R.
* @brief
* @version
* @date 11.09.25
* @note
*/

#ifndef MODAL_SYNTH_LUTS_H
#define MODAL_SYNTH_LUTS_H

#define LUT_SINE_SIZE   1024
/** One sine cycle, LUT_SINE_SIZE points + 1 guard point (defined in LUTs.c) */
extern const float lut_sine[LUT_SINE_SIZE + 1];

/** 1/x table, 512 entries (defined in LUTs.c, currently unused) */
extern const float oneoverx[512];

#endif //MODAL_SYNTH_LUTS_H
