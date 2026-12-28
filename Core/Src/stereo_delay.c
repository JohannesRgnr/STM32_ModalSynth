/**
 * @file stereo_delay.c
 * @author Johannes R.
 * @brief 
 * @version 
 * @date 01.05.26
 * @note
 */

#include "../Inc/stereo_delay.h"
#include "filters.h"
#include "help_func.h"
#include "memsections.h"
#include "consts.h"         // FS
#include <math.h>

static float		delaylineL[DELAY_BUFF_SIZE];
static float		delaylineR[DELAY_BUFF_SIZE];

static int16_t		delaylineInt16L[DELAY_BUFF_SIZE];
static int16_t		delaylineInt16R[DELAY_BUFF_SIZE];


float delay_feedback	= INIT_FEEDB;
float delay_wet			= INIT_DELAY_WET;
uint32_t delay_time		= INIT_DELAY_TIME;


/* Tape-style glide of the delay time: the read position follows delay_time smoothly (one-pole per sample),
   read with linear interpolation between samples. */
#define DELAY_GLIDE_TIME	0.1f                    // time constant of the glide, in seconds
static float delaySmooth;                           // current (fractional) delay, in samples
static float delayGlideCoef;

ZDFLP_t lp_L;

uint32_t mask;
uint32_t writePointerL = 0;
uint32_t writePointerR = 0;


void Delay_init(void)
{
	mask = DELAY_BUFF_SIZE - 1;
	writePointerL = 0;
	writePointerR = 0;

	delaySmooth    = (float)delay_time;
	delayGlideCoef = 1.0f - expf(-1.0f / (DELAY_GLIDE_TIME * FS));

	SVF_LP_init(&lp_L); // init LPs in the feedback path at 2kHz with gentle resonance
}

static void Delay_writeBufferL(float value)
{
	*(delaylineInt16L + (++writePointerL & mask)) = floatToInt16(value);
	// *(delaylineL + (++writePointerL & mask)) = value;
}

static void Delay_writeBufferR(float value)
{
	*(delaylineInt16R + (++writePointerR & mask)) = floatToInt16(value);
	// *(delaylineR + (++writePointerR & mask)) = value;
}


static float Delay_readBufferL(uint32_t delay)
{
	uint32_t readPointer = (writePointerL - delay);
	return delaylineL[readPointer & mask];
}

static float Delay_readBufferR(uint32_t delay)
{
	uint32_t readPointer = (writePointerR - delay);
	return delaylineR[readPointer & mask];
}

ITCM_CODE static void DelayInt16_writeBufferL(float value)
{
	*(delaylineInt16L + (++writePointerL & mask)) = (int16_t)(32767.0f * value);
}

ITCM_CODE static void DelayInt16_writeBufferR(float value)
{
	*(delaylineInt16R + (++writePointerR & mask)) = (int16_t)(32767.0f * value);
}


/**
 * Read a delay line at a fractional delay (linear interpolation between the two neighbouring samples)
 * @param line delay line
 * @param writePointer position of the newest sample
 * @param delay delay in samples, >= 0, < DELAY_BUFF_SIZE - 1
 */
ITCM_CODE static inline float DelayInt16_readFrac(const int16_t *line, uint32_t writePointer, float delay)
{
	const uint32_t n    = (uint32_t)delay;
	const float    frac = delay - (float)n;
	const float    a    = (float)line[(writePointer - n) & mask];       // newer sample
	const float    b    = (float)line[(writePointer - n - 1) & mask];   // one older
	return ONEOVER16BITS * (a + frac * (b - a));
}


/**
 * Ping pong delay effect, with crossfeedback, softclip and lowpass filtering
 * @note requires 2 delay lines (L and R)
 *
 * @param inputSample
 * @param delay
 * @param delayLOut
 * @param delayROut
 */
void Delay_process(float inputSample, uint32_t delay, float *delayLOut, float *delayROut)
{
	/***************************** read from delay line *******************************/
	// Without interpolation.. delay time truncated to integer samples
	float delayedSampleL = SoftClip(SVF_LP_compute(&lp_L,Delay_readBufferL(delay)));
	float delayedSampleR = SoftClip(Delay_readBufferR(delay));

	/***************************** dry/wet mix and output *****************************/
	float outputSampleL = Crossfade(inputSample, delayedSampleL, delay_wet);
	float outputSampleR = Crossfade(inputSample, delayedSampleR, delay_wet);

	*delayLOut = outputSampleL;
	*delayROut = outputSampleR;

	/**************************** write into delay line *******************************/
	Delay_writeBufferL(inputSample + delay_feedback * delayedSampleR);
	Delay_writeBufferR(delay_feedback * delayedSampleL);
}

/**
 * Ping pong delay effect, with crossfeedback, softclip and lowpass filtering
 * @note requires 2 * int16_t delay lines (L and R)
 * @param inputSample
 * @param delay
 * @param delayLOut
 * @param delayROut
 */
ITCM_CODE void DelayInt16_process(float inputL, float inputR, uint32_t delay, float *delayLOut, float *delayROut)
{
	const float inputMono = 0.5f * (inputL + inputR);     // feeds the ping-pong lines (= the old mono input at spread 0)

	/***************************** delay time glide ***********************************/
	if (delay > DELAY_BUFF_SIZE - 2)
		delay = DELAY_BUFF_SIZE - 2;                        // keep the interpolation inside the buffer
	delaySmooth += ((float)delay - delaySmooth) * delayGlideCoef;

	/***************************** read from delay line *******************************/
	// fractional delay, linear interpolation: smooth when the time changes
	float delayedSampleL = SoftClip(SVF_LP_compute(&lp_L, DelayInt16_readFrac(delaylineInt16L, writePointerL, delaySmooth)));
	float delayedSampleR = SoftClip(DelayInt16_readFrac(delaylineInt16R, writePointerR, delaySmooth));

	/***************************** dry/wet mix and output *****************************/
	float outputSampleL = Crossfade(inputL, delayedSampleL, delay_wet);
	float outputSampleR = Crossfade(inputR, delayedSampleR, delay_wet);

	*delayLOut = outputSampleL;
	*delayROut = outputSampleR;

	/**************************** write into delay line *******************************/
	DelayInt16_writeBufferL(inputMono + delay_feedback * delayedSampleR);
	DelayInt16_writeBufferR(delay_feedback * delayedSampleL);
}



/** @param val feedback amount, 0..1 */
void DelayFeedback_set(float val)
{
	delay_feedback = val;
}

/** @param val dry/wet mix, 0 (dry) .. 1 (wet) */
void DelayWet_set(float val)
{
	delay_wet = val;
}

