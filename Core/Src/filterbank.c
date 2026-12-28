/**
 * @file filterbank.c
 * @author Johannes R.
 * @brief 
 * @version 
 * @date 27.04.26
 * @note
 */

#include "filterbank.h"

#include <math.h>
#include <string.h>

#include "consts.h"
#include "filters.h"
#include "help_func.h"
#include "multiLFO.h"
#include "memsections.h"
#include "LUTs.h"

extern lfo_t lfo;

DTCM_DATA reson_t reson[BANDS];     // read every sample: DTCM, zero wait state, no cache misses (cleared in filterbank_init)


/**
 * Initialize a spectrum to a set of frequency ratios and amplitudes
 * @param s
 * @param freqRatios1
 * @param freqRatios2
 * @param amps1
 * @param amps2
 */
void spectrum_init(spectrum_t *s, const float *freqRatios1, const float *freqRatios2, const float *amps1, const float *amps2)
{
    s->xfade = 0.0f;

    for (int i = 0; i < BANDS; ++i)
    {
        s->freqRatios1[i] = freqRatios1[i];
        s->amps1[i] = amps1[i];
        s->freqRatios2[i] = freqRatios2[i];
        s->amps2[i] = amps2[i];
    }

    spectrum_xfade(s, s->xfade);
}


/**
 * Linear Crossfade between 2 spectra
 * @param s Resulting Spectrum
 * @param xfade crossfade value between 0. and 1.
 */
void spectrum_xfade(spectrum_t *s, float xfade)
{
    s->xfade = xfade;

    for (int i = 0; i < BANDS; ++i)
    {
        s->freqRatios[i]    = Crossfade(s->freqRatios1[i], s->freqRatios2[i], s->xfade);
        s->amps[i]          = Crossfade(s->amps1[i], s->amps2[i], s->xfade);
    }
}


/**
 * Load a spectrum into the left or right slot
 * @param s
 * @param freqRatios
 * @param amps
 * @param leftOrRight
 */
void spectrum_load(spectrum_t *s, const float *freqRatios, const float *amps, uint8_t leftOrRight)
{
    if (leftOrRight == LEFT_SPECTRUM)
    {
        for (int i = 0; i < BANDS; i++)
        {
            s->freqRatios1[i] = freqRatios[i];
            s->amps1[i] = amps[i];
        }
    }
    else if (leftOrRight == RIGHT_SPECTRUM)
    {
        for (int i = 0; i < BANDS; i++)
        {
            s->freqRatios2[i] = freqRatios[i];
            s->amps2[i] = amps[i];
        }
    }

    // update resulting spectrum
    for (int i = 0; i < BANDS; ++i)
    {
        s->freqRatios[i]    = Crossfade(s->freqRatios1[i], s->freqRatios2[i], s->xfade);
        s->amps[i]          = Crossfade(s->amps1[i], s->amps2[i], s->xfade);
    }
}



/**
 * Initialize the filterbank
 * @param f instance of the filterbank
 * @param s instance of the spectrum
 */
void filterbank_init(filterbank_t *f, const spectrum_t *s)
{
    // both may live in DTCM, which is not zeroed at startup: clear them first
    memset(f, 0, sizeof(*f));
    memset(reson, 0, sizeof(reson));

    f->freq = 110.0f;
    f->previousFreq = f->freq;
    f->decay = 8.0f;
    f->previousDecay = f->decay;

    f->material = 0.0f;             // 0 = constant Q (original behaviour)
    f->tilt = 0.0f;                 // 0 = original strike levels
    f->strikePos = 0.5f;            // middle (only heard when strikeDepth > 0)
    f->strikeDepth = 0.0f;          // off
    f->spread = 0.0f;               // 0 = mono (the original output)

    f->panRate = 0.0f;              // 0 = still

    f->panPhase = 0x40000000u;      // a quarter turn: at rest, low partials right, high partials left

    filterbank_spectrumLoad(f, s);
    filterbank_update(f);
}


/**
 * Load a spectrum into the filterbank
 * @param f instance of the filterbank
 * @param s instance of the spectrum
 */
void filterbank_spectrumLoad(filterbank_t *f, const spectrum_t *s)
{
    for (int i = 0; i < BANDS; i++)
    {
        f->band_freqratios[i] = s->freqRatios[i];
        f->band_gains[i] = s->amps[i];
        f->band_logratios[i] = logf(fmaxf(s->freqRatios[i], 0.001f));   // guard against log(0)
    }
}


/** Phase lag between neighboring bands in the pan wave: half a turn spread over all bands */
#define PAN_WAVE_STEP   (0x80000000u / BANDS)

/**
 * Sine of a uint32 phase (full range = one cycle), from the sine table with linear interpolation
 */
static inline float sine_u32(const uint32_t phase)
{
    const uint32_t idx  = phase >> 22;                                  // top 10 bits: 0..1023
    const float    frac = (float)(phase & 0x3FFFFFu) * (1.0f / 4194304.0f);
    return lut_sine[idx] + (lut_sine[idx + 1] - lut_sine[idx]) * frac;  // table has a guard point at [1024]
}

/**
 * Turn the stereo positions of the bands (pan motion). Call once per control block, before filterbank_update.
 * @param f instance of the filterbank
 * @param dt time since the last call, in seconds
 */
ITCM_CODE void filterbank_movePan(filterbank_t *f, const float dt)
{
    if (f->panRate <= 0.0f)
        return;                                                         // still: positions stay where they are

    f->panPhase += (uint32_t)(f->panRate * dt * 4294967296.0f);        // phase step in uint32 units, wraps by itself
}


/**
 * Update the filters of the filterbank according to new frequency and decay inputs
 * @param f instance of the filterbank
 */
ITCM_CODE void filterbank_update(filterbank_t *f)
{
    const float r = expf(-f->decay);   // damping of the fundamental (ratio 1)

    // strike position: partial n (1-based) is excited by |sin(n * pi * pos)|, as on a string or bar.
    // Normalised so that the strongest band keeps its level, then blended in by strikeDepth.
    float strikeW[BANDS];
    float strikeMax = 1e-6f;
    for (int i = 0; i < BANDS; i++)
    {
        const float turns = 0.5f * (float)(i + 1) * f->strikePos;     // sin(pi x) = sin(2 pi * x/2)
        const float frac  = turns - floorf(turns);
        strikeW[i] = fabsf(sine_u32((uint32_t)(frac * 4294967296.0f)));
        if (strikeW[i] > strikeMax)
            strikeMax = strikeW[i];
    }

    for (int i = 0; i < BANDS; i++)
    {
        reson_t *res = &reson[i];
        const float bandFreq = f->freq * f->band_freqratios[i];

        // frequency-dependent damping: r_i = r * ratio_i ^ material
        // (pow written as exp(material * log(ratio)), the log being precomputed per spectrum)
        const float rBand = fminf(r * expf(f->material * f->band_logratios[i]), 1.0f);
        const float k = 2.0f * rBand;

        res->r = rBand;

        // strike tilt: gain_i = amp_i * ratio_i ^ -tilt (tilt 1 cancels the "higher bands ring louder" law)
        const float strike = 1.0f + f->strikeDepth * (strikeW[i] / strikeMax - 1.0f);  // 1 when off
        f->band_effgains[i] = f->band_gains[i] * expf(-f->tilt * f->band_logratios[i]) * strike;


        // stereo position p in [-1, 1]: a wave across the partials, band i lagging i * PAN_WAVE_STEP behind band 0.
        // filterbank_movePan turns the wave, so the partials sweep left <-> right one after the other.
        // Band 0 (the fundamental) always stays centred.
        const float p = (i == 0) ? 0.0f
                                 : f->spread * sine_u32(f->panPhase - (uint32_t)i * PAN_WAVE_STEP);
        // equal-power pan (L^2 + R^2 = 2): 1 / 1 at the centre, sqrt(2) / 0 fully on one side,
        // folded with the band gain and the output scaling, so the audio loop does one multiply per side
        const float gOut = f->band_effgains[i] * ONEOVERBANDS;
        f->gainL[i] = gOut * sqrtf(1.0f - p);
        f->gainR[i] = gOut * sqrtf(1.0f + p);

        if (bandFreq < 0.45f * FS) // safe NYQUIST limit
        {
            const float g = freq_to_g(bandFreq);
            res->g  = g;
            res->a1 = 1.0f / (1.0f + g * (g + k));
            res->a2 = g * res->a1;
            res->a3 = g * res->a2;
        }
        else
        {
            // band above the limit: silence it and clear its state
            res->g = res->a1 = res->a2 = res->a3 = 0.0f;
            res->s1 = res->s2 = 0.0f;
        }
    }
}


/**
 * Process one sample with the filterbank
 * @param f instance of the filterbank
 * @param sample input sample (the excitation)
 * @return processed sample
 */
ITCM_CODE float filterbank_process(const filterbank_t *f, const float sample)
{
    float sumOuts = 0.0f;

    // sum outputs of resonating filters
    for(int i = 0; i < BANDS; i++)
    {
        sumOuts = sumOuts + lfo.output[i] * f->band_effgains[i] * SVF_BP_compute(&reson[i], sample);
    }
    return sumOuts * ONEOVERBANDS;
}


/**
 * Process one sample with the filterbank, stereo output: each band is placed with its own pan gains
 * @param f instance of the filterbank
 * @param sample input sample (the excitation)
 * @param outL, outR output samples
 */
ITCM_CODE void filterbank_process_stereo(const filterbank_t *f, const float sample, float *outL, float *outR)
{
    float sumL = 0.0f;
    float sumR = 0.0f;

    for (int i = 0; i < BANDS; i++)
    {
        const float y = lfo.output[i] * SVF_BP_compute(&reson[i], sample);
        sumL += y * f->gainL[i];
        sumR += y * f->gainR[i];
    }
    *outL = sumL;
    *outR = sumR;
}


#if BANDS_TEST_32
/* ---- TEMPORARY 32-band cost test ----
 * reson2[] = a second set of 16 resonators, driven like the real ones and with their own LFO (lfo2),
 * so that the CPU does the work of 32 bands. Their output is discarded. */
DTCM_DATA static reson_t reson2[BANDS];
extern lfo_t lfo2;

/** Copy the current coefficients (and states) into the shadow bands: keeps them stable, cost negligible */
ITCM_CODE void filterbank_shadowSync(void)
{
    memcpy(reson2, reson, sizeof(reson2));
}

ITCM_CODE void filterbank_process_shadow(const filterbank_t *f, const float sample, float *outL, float *outR)
{
    float sumL = 0.0f;
    float sumR = 0.0f;

    for (int i = 0; i < BANDS; i++)
    {
        const float y = lfo2.output[i] * SVF_BP_compute(&reson2[i], sample);
        sumL += y * f->gainL[i];
        sumR += y * f->gainR[i];
    }
    *outL = sumL;
    *outR = sumR;
}
#endif


/**
 * Level of each band in the output, read from the resonator states.
 * A ringing state-variable filter has its two states in quadrature with (nearly) equal
 * amplitude, so s1^2 + s2^2 is its squared amplitude; dividing by (1 + g^2) undoes the
 * frequency warping of the trapezoidal integrators.
 * @param f instance of the filterbank
 * @param levels output: squared amplitude of each band's contribution to the output
 */
ITCM_CODE void filterbank_levels(const filterbank_t *f, volatile float *levels)
{
    for (int i = 0; i < BANDS; i++)
    {
        const reson_t *res = &reson[i];
        const float amp2 = (res->s1 * res->s1 + res->s2 * res->s2) / (1.0f + res->g * res->g);
        const float w = lfo.output[i] * f->band_effgains[i] * ONEOVERBANDS;   // same weighting as filterbank_process()
        levels[i] = w * w * amp2;
    }
}