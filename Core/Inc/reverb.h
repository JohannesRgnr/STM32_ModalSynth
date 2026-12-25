/**
 * @file reverb.h
 * @author Johannes R., code originally from Tom Erbe
 * @brief 
 * @version 
 * @date 01.05.26
 * @note
 */

#ifndef MODAL_SYNTH_REVERB_H
#define MODAL_SYNTH_REVERB_H

#include <stdint.h>

#define AUDIO_BUF 16384
#define DELAY_BUF 25090


void reverb_Init(void);
void reverb_process(float in,float *reverbLout,float *reverbRout); // Tom's code



#endif //MODAL_SYNTH_REVERB_H
