/**
 * @file consts.h
 * @author Johannes R.
 * @brief 
 * @version 
 * @date 11.09.25
 * @note
 */

#ifndef MODAL_SYNTH_CONSTS_H
#define MODAL_SYNTH_CONSTS_H


#define FS                  44100.f     // samplerate
/*  BSP_AUDIO_OUT_Init() clocks SAI1 from PLLI2S (1 MHz * 429 / 2 / 19 = 11.289 MHz = 256 * 44.1 kHz),
 *  overriding the PLLSAI setting from CubeMX, so the real rate is 44.1 kHz (44099.6 Hz).  */



#define A0                  (FS/correctedFS)  // correcting factor for tuning
#define TS		            (1.0f/FS)        // sampling period
#define NYQUIST		        (FS/2.0f)         // Nyquist frequency



#define PI                  3.14159265359f
#define TWOPI               6.28318530718f
#define ONEOVERPI           (1.0f/PI)
#define PIOVERFS            (PI / FS)

#endif //MODAL_SYNTH_CONSTS_H