/**
 * @file filters.c
 * @author Johannes R.
 * @brief 
 * @version 
 * @date 15.09.25
 * @note
 */

#include "../Inc/filters.h"

#include <math.h>

#include "CONSTS.h"


/**
 * @brief A simple lowpass filter, useful to smooth data. Specified via coefficient alpha.
 * @param f
 * @param sample input sample
 * @param alpha Filter coeff. alpha = 0: no filtering. alpha close to 1: strong smoothing/filtering
 * @return filtered sample
 */
float smoothingLP(smoothingLP_t *f, const float sample, const float alpha){
    const float output = alpha * f->old_value + (1 - alpha) * sample;
    f->old_value = output;
    return output;
}

/**
 * @brief A simple lowpass filter. Specified via cutoff frequency in Hz.
 * @param f
 * @param sample Input sample
 * @param cutoff Cutoff frequency in Hz
 * @return filtered sample
 */
float onepoleLP(onepoleLP_t *f, const float sample, const float cutoff){
    float c = expf(-TWOPI * cutoff * TS);
    const float output = c * f->old_value + (1 - c) * sample;
    f->old_value = output;
    return output;
}

// /**
//  * @brief 2-pole resonant state variable filter, in bandpass mode
//  * @param f
//  * @param sample input sample
//  * @return filtered sample
//  */
// float SVF_BP_compute(reson_t *f, const float sample)
// {
//     const float hp = (sample - 2.0f * f->r * f->s1 - f->g * f->s1 - f->s2) / (1.0f + 2.0f * f->r * f->g + f->g * f->g);
//     const float bp = f->g * hp + f->s1;
//     f->s1 = f->g * hp + bp; // state update in 1st integrator
//     f->s2 += 2 * f->g * bp; // state update in 2nd integrator
//     return bp;
// }



// void SVF_LP_init(ZDFLP_t * filter){
//     filter->s1 = 0.0f;
//     filter->s2 = 0.0f;
//     filter->r = 0.8f;           // slight resonance (!!! resonance = 1 - r)
//     filter->cutoff = 2000.f;
// }

void SVF_LP_init(ZDFLP_t * filter){
    filter->s1 = 0.0f;
    filter->s2 = 0.0f;
    filter->r = 0.8f;           // slight resonance (!!! resonance = 1 - r)
    SVF_LP_setCutoff(filter, 2000.f);
}


/**
 * @brief Set the cutoff of the lowpass SVF and precompute its coefficients
 * @note  Call again if cutoff or r change (not from the per-sample code)
 * @param f
 * @param cutoff cutoff frequency in Hz
 */
void SVF_LP_setCutoff(ZDFLP_t *f, const float cutoff)
{
    f->cutoff = cutoff;
    f->g  = freq_to_g(cutoff);
    f->a1 = 1.0f / (1.0f + f->g * (f->g + 2.0f * f->r));
    f->a2 = f->g * f->a1;
    f->a3 = f->g * f->a2;
}


/**
 * @brief calculate g coefficient for SVF
 *
 * @param freq_hz cutoff frequency in Hz
 * @return float
 */
float freq_to_g(float freq_hz)
{
    return tanf(PIOVERFS * freq_hz);
}


// /**
//  * @brief 2-pole resonant state variable filter, in lowpass mode
//  * @param f
//  * @param sample
//  * @return float
//  */
// float SVF_LP_compute(ZDFLP_t *f, float sample)
// {
//     float bp, lp, hp;
//     f->g = freq_to_g(f->cutoff);
//     hp = (sample - 2.0f * f->r * f->s1 - f->g * f->s1 - f->s2) / (1.0f + 2.0f * f->r * f->g + f->g * f->g);
//     bp = f->g * hp + f->s1;
//     f->s1 = f->g * hp + bp; // state in 1st trapezoidal integrator
//     lp = f->g * bp + f->s2;
//     f->s2 = f->g * bp + lp; // state in 2nd trapezoidal integrator
//     return lp;
// }