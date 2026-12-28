/**
 * @file filterbank.h
 * @author Johannes R.
 * @brief 
 * @version 
 * @date 27.04.26
 * @note
 */

#ifndef MODAL_SYNTH_FILTERBANK_H
#define MODAL_SYNTH_FILTERBANK_H

#include <stdint.h>

#define BANDS           16
#define ONEOVERBANDS    (1.0f/BANDS)
#define LEFT_SPECTRUM   1
#define RIGHT_SPECTRUM  2



typedef struct
{
    float freq;
    float previousFreq;
    float decay;
    float previousDecay;
    float material;                 // damping vs. frequency: -1 = all partials ring equally long, 0 = constant Q, +1 = highs die much faster
    float strikePos;                // strike position along a string/bar: 0..0.5 (0.5 = middle); see strikeDepth
    float strikeDepth;              // 0 = off (all bands equal, the original sound) .. 1 = full strike-position weighting
    float tilt;                     // strike tilt: band gain * ratio^-tilt. 0 = original, +1 = strike-normalised (dark), -0.5 = brighter
    float spread;                   // stereo width: 0 = all bands centred (mono), 1 = full width
    float panRate;                  // pan motion rate in Hz (0 = still)
    uint32_t panPhase;              // pan wave phase, full uint32 range = one turn (advanced by filterbank_movePan)
    float band_gains[BANDS];        // spectrum amplitudes, as loaded
    float band_effgains[BANDS];     // band_gains with the tilt applied (computed by filterbank_update, used by the audio)
    float gainL[BANDS];             // band_effgains * pan * ONEOVERBANDS, left / right (computed by filterbank_update,
    float gainR[BANDS];             // used by filterbank_process_stereo)
    float band_freqratios[BANDS];
    float band_logratios[BANDS];    // logf(band_freqratios), computed when a spectrum is loaded
    float bp[BANDS];
}	filterbank_t;

/**
 * Spectrum = linear crossfade between 2 spectra
 */
typedef struct
{
    float freqRatios1[BANDS];
    float freqRatios2[BANDS];
    float amps1[BANDS];
    float amps2[BANDS];
    float freqRatios[BANDS];
    float amps[BANDS];
    float xfade;
}	spectrum_t;

void spectrum_init(spectrum_t *s, const float *freqRatios1, const float *freqRatios2, const float *amps1, const float *amps2);
void spectrum_xfade(spectrum_t *s, float xfade);
void spectrum_load(spectrum_t *s, const float *freqRatios, const float *amps, uint8_t leftOrRight);


void filterbank_init(filterbank_t *f, const spectrum_t *s);
void filterbank_spectrumLoad(filterbank_t *f, const spectrum_t *s);
void filterbank_update(filterbank_t *f);
float filterbank_process(const filterbank_t *f, float sample);
void filterbank_process_stereo(const filterbank_t *f, float sample, float *outL, float *outR);
void filterbank_levels(const filterbank_t *f, volatile float *levels);
void filterbank_movePan(filterbank_t *f, float dt);

/* ---- TEMPORARY 32-band cost test: a second, silent set of 16 bands ---- */
#define BANDS_TEST_32   0       // 1 = run the shadow bands (measurement only), 0 = normal
#if BANDS_TEST_32
void filterbank_shadowSync(void);
void filterbank_process_shadow(const filterbank_t *f, float sample, float *outL, float *outR);
#endif

#endif //MODAL_SYNTH_FILTERBANK_H
