/**
 * @file exciter.c
 * @author Johannes R.
 * @brief 
 * @version 
 * @date 26.04.26
 * @note
 */

#include "../Inc/exciter.h"

#include "consts.h"



void Trigger_Note(line_t *line)
{
    Trigger_NoteLevel(line, 1.0f);
}

/**
 * Linear decay envelope with a strike level
 * @param line
 * @param level start value relative to a full strike (0..1). The exciter is scaled by the
 *        envelope squared, so the strike amplitude goes with level^2.
 */
void Trigger_NoteLevel(line_t *line, float level)
{
    line->val = 0.7f * level;
    line->dst = 0.0f;

    line->inc = (line->dst - line->val)/(0.02f * FS);
}


