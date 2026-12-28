/**
 * @file audio.c
 * @author Johannes R.
 * @brief 
 * @version 
 * @date 08.09.25
 * @note
 */



#include<stdint.h>
#include "math.h"
#include "audio.h"


#include "consts.h"
#include "filterbank.h"
#include "help_func.h"
#include "multiLFO.h"
#include "noise.h"
#include "reverb.h"
#include "spectra.h"
#include "stereo_delay.h"
#include "memsections.h"


#define DELAY_FX 1
#define REVERB_FX 1

// /**
//  * @brief Audio Buffer - x samples X 2 channels = 2 * x samples
//  * @note Channels are interleaved - LRLRLRLRLRLRLRLRLRLRLR - audioBuffer[frame << 1] audioBuffer[(frame << 1) + 1]
//  */
// int16_t codecBuffer[BUFFER_SIZE]; // x samples X 2 channels (interleaved)

// x samples X 2 channels (interleaved). Aligned to a 32-byte cache line so each half can be cleaned exactly.
int16_t codecBuffer[BUFFER_SIZE] __attribute__((aligned(32)));


/** DSP Global Variables **/
noise_t noise;
line_t exciterAmp, freq;
spectrum_t spectrum;
DTCM_DATA filterbank_t filterbank;  // read every sample: DTCM (cleared in filterbank_init)
DTCM_DATA lfo_t lfo;                // read and written every sample: DTCM (cleared in multiLFO_init)

#if BANDS_TEST_32
DTCM_DATA lfo_t lfo2;               // TEMPORARY 32-band test: LFO of the shadow bands
static volatile float shadowSink;   // TEMPORARY: keeps the compiler from removing the shadow bands
#endif

/** Extern global variables **/
extern uint32_t delay_time;
extern float delay_feedback;
extern float delay_wet;
extern float reverb_amount;
extern float reverb_feedback;
extern float reverb_time;

float delayLOut = 0 ;		// left output of ping pong delay
float delayROut = 0;		// right output of ping pong delay

float reverbIn, reverbLout, reverbRout;

float lfo_speed = 0.2f;
float lfo_amp = 0.6f;
float lfo_phaseShift = 0.1f;

/** Pitch glide / control rate **/
#define CTRL_BLOCK      32          // samples between filter coefficient updates (must divide the block size)

/* Pitch limits: the frequencies of MIDI notes 0 and 127 (as log frequency), applied after the bend */
#define LOG_PITCH_MIN   2.10119f    // ln(8.1758 Hz)
#define LOG_PITCH_MAX   9.43699f    // ln(12543.85 Hz)

volatile uint8_t freqJump = 1;      // set by the GUI on a new note: jump to freq.dst instead of gliding
static float logFreq;               // current (smoothed) pitch, as log(frequency)
static float glideCoef;             // one-pole smoothing coefficient, per control block

static volatile float pitchGlideCoef;   // the pitch glide's own coefficient: GLIDE_TIME, or longer for legato
volatile float pitchBendTarget = 0.0f;  // written by MIDI: bend as log frequency ratio
static float pitchBend = 0.0f;          // smoothed bend

volatile float materialTarget = 0.0f;   // written by the GUI: -1 (glass) .. +1 (wood)
volatile float tiltTarget = 0.0f;       // written by the GUI: +1 (dark) .. -0.5 (bright)
volatile float strikePosTarget = 0.5f;  // written by the GUI: 0.03 (near the edge) .. 0.5 (middle)
volatile float strikeDepthTarget = 0.0f;// written by the GUI: 0 = off, 1 = on
volatile float spreadTarget = 0.0f;     // written by the GUI: 0 (mono) .. 1 (full width)
volatile float panRateTarget = 0.0f;    // written by the GUI: pan motion rate in Hz, 0 = still
volatile float bandLevel[BANDS];        // written by the audio side once per block, read by the GUI (bars)

DTCM_DATA volatile int16_t scopeBuf[SCOPE_BUF_SIZE];  // oscilloscope capture (see audio.h); DTCM: not zeroed, harmless
volatile uint32_t scopeWrite = 0;

/** CPU load measurement (DWT cycle counter) **/
volatile float audioLoadAvg  = 0.f;     // smoothed audio load, 0..1 (1 = 100 % of the available time)
volatile float audioLoadPeak = 0.f;     // worst block since the GUI last read it
static float cyclesPerSample;           // CPU cycles available per audio frame

static void CycleCounter_Init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;   // enable the trace/debug block
    DWT->LAR = 0xC5ACCE55;                              // unlock DWT (required on Cortex-M7)
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;                // start the cycle counter
    cyclesPerSample = (float)SystemCoreClock / FS;
}

/**
 * @brief Control-rate update: glide pitch towards freq.dst, then recompute the filter coefficients
 */
ITCM_CODE static void controlUpdate(void)
{
    const float target = logf(freq.dst);

    if (freqJump)
    {
        logFreq = target;
        freqJump = 0;
    }
    else
    {
        logFreq += (target - logFreq) * pitchGlideCoef;    // portamento: its own time
    }

    // pitch bend: a separate offset with the short glide, so bends stay quick even during a slow legato glide
    pitchBend += (pitchBendTarget - pitchBend) * glideCoef;

    float logPitch = logFreq + pitchBend;
    logPitch = (logPitch < LOG_PITCH_MIN) ? LOG_PITCH_MIN : (logPitch > LOG_PITCH_MAX) ? LOG_PITCH_MAX : logPitch;

    freq.val = expf(logPitch);
    filterbank.freq = freq.val;
    // material: smoothed with the same time constant as the glide, so the same coefficient
    filterbank.material += (materialTarget - filterbank.material) * glideCoef;
    filterbank.tilt     += (tiltTarget     - filterbank.tilt)     * glideCoef;
    filterbank.strikePos   += (strikePosTarget   - filterbank.strikePos)   * glideCoef;
    filterbank.strikeDepth += (strikeDepthTarget - filterbank.strikeDepth) * glideCoef;  // off <-> on: 30 ms crossfade
    filterbank.spread   += (spreadTarget   - filterbank.spread)   * glideCoef;
    // pan motion: no smoothing needed, the phases stay continuous when the rate changes
    filterbank.panRate = panRateTarget;
    filterbank_movePan(&filterbank, (float)CTRL_BLOCK / FS);
    filterbank_update(&filterbank);

#if BANDS_TEST_32
    filterbank_update(&filterbank);     // TEMPORARY: the coefficient work of the second 16 bands (same result)
    filterbank_shadowSync();
#endif
}


void AUDIO_SetPitchGlideTime(float seconds)
{
    pitchGlideCoef = 1.0f - expf(-(float)CTRL_BLOCK / (seconds * FS));
}


/**
 * @brief Init audio
 *
 */
void AUDIO_Init()
{
    // initialize board audio device
    BSP_AUDIO_OUT_Init(OUTPUT_DEVICE_HEADPHONE, INITIAL_VOLUME, BSP_AUDIO_FREQUENCY_44K);
    BSP_AUDIO_OUT_SetAudioFrameSlot(CODEC_AUDIOFRAME_SLOT_02); // slots 0 and 2 activated for headphones out
    // BSP_AUDIO_OUT_Play((uint16_t *)codecBuffer, BUFFER_SIZE * 2);

    // initialize audio objects
    noise.amp = 0.5f;
    spectrum_init(&spectrum, Bell1Partials, SawPartials, ExpAmp, SawAmp);
    spectrum_xfade(&spectrum, 0.0f);

    filterbank_init(&filterbank, &spectrum);
    multiLFO_init(&lfo, 0.6f, 0.2f);

#if BANDS_TEST_32
    multiLFO_init(&lfo2, 0.6f, 0.2f);
#endif

    freq.val = freq.dst = 110.f;
    freqJump = 1;
    glideCoef = 1.0f - expf(-(float)CTRL_BLOCK / (GLIDE_TIME * FS));
    pitchGlideCoef = glideCoef;

    CycleCounter_Init();

#if DELAY_FX == 1
    Delay_init();
#endif

#if REVERB_FX == 1
    reverb_Init();
#endif

    // start the DMA last: from here on the audio callbacks run, so everything they use must be initialised
    BSP_AUDIO_OUT_Play((uint16_t *)codecBuffer, BUFFER_SIZE * 2);
}

ITCM_CODE void audioBlock(int16_t *output, const int32_t samples)
{
    multiLFO_setParams(&lfo, lfo_speed, lfo_amp, lfo_phaseShift);

    const uint32_t scope0 = scopeWrite;     // oscilloscope: where this block's samples go

#if BANDS_TEST_32
    multiLFO_setParams(&lfo2, lfo_speed, lfo_amp, lfo_phaseShift);
#endif

    /*  *************************    Main Audio Loop     *****************************
     *  Filtered noise --> Quadratic Amplitude Enveloppe --> Filterbank --> Delay --> Reverb --> Softclip --> Output
     *  ******************************************************************************/
    for (int i = 0; i < samples; i++)
    {
        // Control rate: pitch glide + filter coefficients
        if ((i & (CTRL_BLOCK - 1)) == 0)
            controlUpdate();

        // Exciter
        float samp = filteredNoise(&noise);
        exciterAmp.val += exciterAmp.inc;
        if(exciterAmp.inc < 0.0f && exciterAmp.val < exciterAmp.dst)
            exciterAmp.val = exciterAmp.dst;
        if(exciterAmp.inc > 0.0f && exciterAmp.val > exciterAmp.dst)
            exciterAmp.val = exciterAmp.dst;

        // Process one sample of the multi LFO
        multiLFO_SineProcess(&lfo);

#if BANDS_TEST_32
        multiLFO_SineProcess(&lfo2);    // TEMPORARY: LFO of the shadow bands
#endif

        // generate noise burst
        samp = samp * exciterAmp.val * exciterAmp.val;

        // going through filterbank: stereo, each band at its own position
        float sampL, sampR;
        filterbank_process_stereo(&filterbank, samp, &sampL, &sampR);

#if BANDS_TEST_32
        {
            float shadowL, shadowR;     // TEMPORARY: the second 16 bands, output discarded
            filterbank_process_shadow(&filterbank, samp, &shadowL, &shadowR);
            shadowSink = shadowL + shadowR;
        }
#endif


#if DELAY_FX == 1
        // Apply delay effect
        DelayInt16_process(sampL, sampR, delay_time, &delayLOut, &delayROut);

#else

        delayLOut = 0.5f * sampL;
        delayROut = 0.5f * sampR;

#endif

#if REVERB_FX == 1

        // Send to Reverb
        reverbIn = reverb_amount * (delayLOut+ delayROut);
        reverb_process(reverbIn, &reverbLout, &reverbRout);

        float sampleL = delayLOut + reverbLout;
        float sampleR = delayROut + reverbRout;

#else

        float sampleL = delayLOut;
        float sampleR = delayROut;

#endif

        // Softclip the audio output
        sampleL = SoftClip(sampleL);
        sampleR = SoftClip(sampleR);


        // oscilloscope: mono output, (L + R) / 2 as int16
        scopeBuf[(scope0 + (uint32_t)i) & (SCOPE_BUF_SIZE - 1)] = (int16_t)(16383.0f * (sampleL + sampleR));

        // float to int16 conversion
        const int16_t sampleLOut = (int16_t)(32767.0f * sampleL);
        const int16_t sampleROut = (int16_t)(32767.0f * sampleR);

        // output to circular buffer
        output[i << 1] = sampleLOut;
        output[(i << 1) + 1]  = sampleROut;

        // increment smoothed values (lines)
        // freq.val += freq.inc;
    }

    scopeWrite = scope0 + (uint32_t)samples;   // publish the whole block at once

    // Block level: band levels for the GUI bars (16 values, read from the resonator states)
    filterbank_levels(&filterbank, bandLevel);

#if BANDS_TEST_32
    filterbank_levels(&filterbank, bandLevel);  // TEMPORARY: level readout of the second 16 bands
#endif
}


// void BSP_AUDIO_OUT_HalfTransfer_CallBack(void)
// {
//     audioBlock(codecBuffer, BUFFER_SIZE_DIV_4);
// }
//
// void BSP_AUDIO_OUT_TransferComplete_CallBack(void)
// {
//     audioBlock(codecBuffer + BUFFER_SIZE_DIV_2, BUFFER_SIZE_DIV_4);
// }

/**
 * @brief Run one audio block and measure how much of the available time it used
 */
ITCM_CODE __attribute__((noinline)) static void audioBlockMeasured(int16_t *output, const int32_t samples)
{
    const uint32_t t0 = DWT->CYCCNT;
    audioBlock(output, samples);

    // Write the freshly computed samples from the D-cache to RAM, where the SAI DMA reads them.
    // (No effect while codecBuffer is in DTCM, required if it ever lands in cached SRAM1.)
    SCB_CleanDCache_by_Addr((uint32_t *)output, samples * 2 * (int32_t)sizeof(int16_t));

    const uint32_t cycles = DWT->CYCCNT - t0;          // unsigned subtraction handles wrap-around

    const float load = (float)cycles / (cyclesPerSample * (float)samples);
    audioLoadAvg += 0.05f * (load - audioLoadAvg);     // smoothed over ~20 blocks
    if (load > audioLoadPeak)
        audioLoadPeak = load;
}
void BSP_AUDIO_OUT_HalfTransfer_CallBack(void)
{
    audioBlockMeasured(codecBuffer, BUFFER_SIZE_DIV_4);
}

void BSP_AUDIO_OUT_TransferComplete_CallBack(void)
{
    audioBlockMeasured(codecBuffer + BUFFER_SIZE_DIV_2, BUFFER_SIZE_DIV_4);
}

void BSP_AUDIO_OUT_Error_CallBack(void)
{
    /* Stop the program with an infinite loop */
    while (1)
    {
    }
}

void AUDIO_OUT_SAIx_DMAx_IRQHandler(void)
{
    HAL_DMA_IRQHandler(haudio_out_sai.hdmatx);
}

void AUDIO_IN_SAIx_DMAx_IRQHandler(void)
{
    HAL_DMA_IRQHandler(haudio_in_sai.hdmarx);
}