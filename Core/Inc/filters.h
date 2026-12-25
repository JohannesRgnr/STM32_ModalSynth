/**
 * @file filters.h
 * @author Johannes R.
 * @brief 
 * @version 
 * @date 15.09.25
 * @note
 */

#ifndef MODAL_SYNTH_FILTERS_H
#define MODAL_SYNTH_FILTERS_H

typedef struct
{
    float old_value;
} smoothingLP_t;


typedef struct
{
    float old_value;
    float cutoff;
} onepoleLP_t;


// typedef struct
// {
//     float s1;
//     float s2;
//     float r;
//     float g;
// }	reson_t;


typedef struct
{
    float s1;       // state of 1st integrator
    float s2;       // state of 2nd integrator
    float r;        // damping (k = 2r)
    float g;        // tan(pi * f / fs)
    float a1;       // 1 / (1 + g * (g + 2r))   -- precomputed in filterbank_update()
    float a2;       // g * a1
    float a3;       // g * a2
}	reson_t;

// typedef struct
// {
//     float s1;
//     float s2;
//     float r;
//     float cutoff;
//     float g;
// } ZDFLP_t;

typedef struct
{
    float s1;       // state of 1st integrator
    float s2;       // state of 2nd integrator
    float r;        // damping (k = 2r)
    float cutoff;   // Hz
    float g;        // tan(pi * cutoff / fs)
    float a1;       // 1 / (1 + g * (g + 2r))   -- precomputed in SVF_LP_setCutoff()
    float a2;       // g * a1
    float a3;       // g * a2
} ZDFLP_t;

inline float smoothingLP(smoothingLP_t *f, float sample, float alpha);
inline float onepoleLP(onepoleLP_t *f, float sample, float cutoff);
// float SVF_BP_compute(reson_t *f, float sample);
void  SVF_LP_init(ZDFLP_t *filter);
inline float freq_to_g(float freq_hz);
// float SVF_LP_compute(ZDFLP_t *f, float sample);
void  SVF_LP_setCutoff(ZDFLP_t *f, float cutoff);

/**
 * @brief 2-pole resonant state variable filter (ZDF/TPT), bandpass output.
 * @note  Same filter as before, rearranged so that the division is done once per
 *        coefficient update (a1) instead of once per sample.
 */
static inline float SVF_BP_compute(reson_t *f, const float sample)
{
    const float v3 = sample - f->s2;
    const float v1 = f->a1 * f->s1 + f->a2 * v3;             // bandpass
    const float v2 = f->s2 + f->a2 * f->s1 + f->a3 * v3;     // lowpass
    f->s1 = 2.0f * v1 - f->s1;
    f->s2 = 2.0f * v2 - f->s2;
    return v1;
}

/**
 * @brief 2-pole resonant state variable filter (ZDF/TPT), lowpass output.
 * @note  Coefficients come from SVF_LP_setCutoff(): no tanf() and no division per sample.
 */
static inline float SVF_LP_compute(ZDFLP_t *f, const float sample)
{
    const float v3 = sample - f->s2;
    const float v1 = f->a1 * f->s1 + f->a2 * v3;             // bandpass
    const float v2 = f->s2 + f->a2 * f->s1 + f->a3 * v3;     // lowpass
    f->s1 = 2.0f * v1 - f->s1;
    f->s2 = 2.0f * v2 - f->s2;
    return v2;
}

#endif //MODAL_SYNTH_FILTERS_H