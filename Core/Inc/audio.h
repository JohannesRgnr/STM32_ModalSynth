/**
* @file audio.h
 * @author Johannes R.
 * @brief
 * @version
 * @date 08.09.25
 * @note
 */

#ifndef MODAL_SYNTH_AUDIO_H
#define MODAL_SYNTH_AUDIO_H



#include <stdint.h>
#include "stm32f769i_discovery_audio.h"



extern SAI_HandleTypeDef haudio_out_sai;
extern SAI_HandleTypeDef haudio_in_sai;


#define BUFFER_SIZE         1024             // size of the audio buffer (samples)
#define BUFFER_SIZE_DIV_2   (BUFFER_SIZE/2)
#define BUFFER_SIZE_DIV_4   (BUFFER_SIZE/4)

#define INITIAL_VOLUME      80              // initial volume level


#define GLIDE_TIME          0.03f           // default pitch glide time constant (s): finger slides, bend smoothing

/** Oscilloscope capture: the mono output (L+R)/2 as int16, a ring buffer written by the audio block.
    scopeWrite counts samples; the newest complete sample is scopeBuf[(scopeWrite - 1) & (SCOPE_BUF_SIZE - 1)]. */
#define SCOPE_BUF_SIZE      4096            // power of 2
extern volatile int16_t scopeBuf[SCOPE_BUF_SIZE];
extern volatile uint32_t scopeWrite;

/** Pitch bend from MIDI, as a log frequency ratio (ln 2 / 12 per semitone) */
extern volatile float pitchBendTarget;


//
// extern DFSDM_Filter_HandleTypeDef       haudio_in_dfsdm_leftfilter;
// extern DFSDM_Filter_HandleTypeDef       haudio_in_dfsdm_rightfilter;


/**
 * @brief Init audio and start audio
 *
 */
void AUDIO_Init();


/**
 * @brief
 *
 * @param output
 * @param samples
 */
void audioBlock(int16_t *output, int32_t samples);


/**
 * @brief Set the time constant of the pitch glide towards freq.dst (GLIDE_TIME by default; longer for legato).
 *        Call from the main loop; the audio side picks it up at the next control update.
 * @param seconds time constant of the one-pole glide
 */
void AUDIO_SetPitchGlideTime(float seconds);




#endif //MODAL_SYNTH_AUDIO_H