/**
 * @file multiLFO.c
 * @author Johannes R.
 * @brief A multi-phase sinusoidal oscillator
 * @version 
 * @date 04.05.26
 * @note
 */

#include <string.h>

#include "multiLFO.h"
#include "help_func.h"
#include "consts.h"
#include "LUTs.h"


// void multiLFO_init(lfo_t *lfo, float amp, float freq)
// {
//     lfo->amp = amp;
//     lfo->freq = freq;
//     lfo->phase = 0.0f;
//     lfo->phaseShift = 0.0f;
//     lfo->shape = sawdown;
//
//     for (int i = 0; i < BANDS; ++i)
//     {
//         lfo->output[i] = 0;
//     }
// }
//
// /**
//  * Generate n=BANDS sine waves, driven by the same phasor
//  * @param lfo
//  */
// void multiLFO_SineProcess(lfo_t *lfo)
// {
//     lfo->phase = wrap(lfo->phase, 1.0f);
//     float sine, phase;
//
//     for (int i = 0; i < BANDS; ++i)
//     {
//         phase = lfo->phase + lfo->phaseShift * i;
//         phase = wrap(phase, 1.0f);
//
//         sine = lutLerp(lut_sine, LUT_SINE_SIZE,LUT_SINE_SIZE * phase); // linear-interpolated sinewave
//
//         lfo->output[i] = 1.0f - lfo->amp * (sine * 0.5f + 0.5f);
//     }
//     lfo->phase += TS * lfo->freq; // increment phase (phase normalized from 0 to 1)
// }


#define LUT_BITS        10                          // LUT_SINE_SIZE = 1024 = 2^10
#define FRAC_BITS       (32 - LUT_BITS)             // low 22 bits of the phase = position between two table points
#define FRAC_MASK       ((1UL << FRAC_BITS) - 1UL)
#define FRAC_SCALE      (1.0f / (float)(1UL << FRAC_BITS))
#define PHASE_PER_CYCLE 4294967296.0f               // 2^32


void multiLFO_init(lfo_t *lfo, float amp, float freq)
{
    memset(lfo, 0, sizeof(*lfo));   // may live in DTCM, which is not zeroed at startup

    lfo->phase = 0;
    lfo->shape = sawdown;
    multiLFO_setParams(lfo, freq, amp, 0.0f);

    for (int i = 0; i < BANDS; ++i)
    {
        lfo->output[i] = 0;
    }
}


/**
 * Set the LFO parameters and precompute the integer phase increments.
 * Call once per audio block (not per sample).
 * @param freq frequency in Hz
 * @param amp modulation depth, 0..1
 * @param phaseShift phase offset between two consecutive partials, in cycles (0..1)
 */
void multiLFO_setParams(lfo_t *lfo, float freq, float amp, float phaseShift)
{
    lfo->freq = freq;
    lfo->amp = amp;
    lfo->phaseShift = phaseShift;

    lfo->phaseInc = (uint32_t)(freq * (PHASE_PER_CYCLE / FS));

    // keep the offset in [0, 1) so the conversion to uint32 cannot overflow (1.0 cycle == 0)
    const float shift = phaseShift - (float)(int32_t)phaseShift;
    lfo->phaseOffset = (uint32_t)(shift * PHASE_PER_CYCLE);
}


/**
 * Generate n=BANDS sine waves, driven by the same phasor
 * @param lfo
 */
void multiLFO_SineProcess(lfo_t *lfo)
{
    const float halfAmp = 0.5f * lfo->amp;
    const float offset  = 1.0f - halfAmp;          // output = 1 - amp * (0.5 * sine + 0.5)
    uint32_t phase = lfo->phase;

    for (int i = 0; i < BANDS; ++i)
    {
        const uint32_t idx  = phase >> FRAC_BITS;                   // 0..1023
        const float    frac = (float)(phase & FRAC_MASK) * FRAC_SCALE;
        const float    x0   = lut_sine[idx];
        const float    x1   = lut_sine[idx + 1];                    // table has a guard point at [1024]
        const float    sine = x0 + (x1 - x0) * frac;

        lfo->output[i] = offset - halfAmp * sine;

        phase += lfo->phaseOffset;                                  // next partial: wraps around by itself
    }

    lfo->phase += lfo->phaseInc;                                    // advance the common phasor
}