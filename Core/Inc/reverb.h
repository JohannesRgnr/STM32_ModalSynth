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

#define AUDIO_BUF 8977      // allpass lines: 1345 + 3936 + 996 (+33 gap) + 2667, last one ends at 6310 + 2667
#define DELAY_BUF 23047     // delay lines: 6249 + 4687 (+1 gap) + 6598 + 5512, last one ends at 17535 + 5512


void reverb_Init(void);
void reverb_process(float in,float *reverbLout,float *reverbRout); // Tom's code



#endif //MODAL_SYNTH_REVERB_H
