/**
 * @file multiLFO.h
 * @author Johannes R.
 * @brief 
 * @version 
 * @date 04.05.26
 * @note
 */

#ifndef MODAL_SYNTH_MULTILFO_H
#define MODAL_SYNTH_MULTILFO_H
#include "filterbank.h"


typedef enum shapes
{
    sine,
    sawup,
    sawdown
} shapes_t;

// typedef struct
// {
//     float amp;
//     float freq;
//     float phase;
//     float phaseShift;
//     uint8_t shape;
//     float output[BANDS];
// } lfo_t;

typedef struct
{
    float amp;
    float freq;
    float phaseShift;
    uint8_t shape;
    uint32_t phase;         // phase accumulator: full 32-bit range = one cycle (wraps by itself)
    uint32_t phaseInc;      // phase increment per sample      (from freq,       see multiLFO_setParams)
    uint32_t phaseOffset;   // phase offset between partials   (from phaseShift, see multiLFO_setParams)
    float output[BANDS];
} lfo_t;


void multiLFO_init(lfo_t *lfo, float amp, float freq);
void multiLFO_setParams(lfo_t *lfo, float freq, float amp, float phaseShift);
void multiLFO_SineProcess(lfo_t *lfo);


// void multiLFO_init(lfo_t *lfo, float amp, float freq);
// void multiLFO_SineProcess(lfo_t *lfo);



#endif //MODAL_SYNTH_MULTILFO_H
