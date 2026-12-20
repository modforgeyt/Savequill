#pragma once
// The app's own menu sounds. Every sound is made here from sine waves when the app starts;
// none is copied from anywhere. Turned off with the Sounds setting; silent if there's no audio.
#include "common.h"
#include <stdint.h>

enum { SND_MOVE, SND_EDGE, SND_SELECT, SND_BACK, SND_OPEN, SND_COUNT };

#define SND_RATE 48000

/* Writes sound id as 16-bit mono at SND_RATE into out. Returns the samples written (0 for a bad id). */
int  sound_make(int id, int16_t *out, int max);
void sound_init(void);
void sound_play(int id);
void sound_exit(void);
