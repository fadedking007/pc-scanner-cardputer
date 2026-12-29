// All the sounds are made up on the spot from a few pretend instruments. There are no recordings in here.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SYNTH_RATE 24000
typedef enum {
    SoundStart, SoundClick, SoundBack, SoundShift, SoundLeft, SoundRight, SoundTurn, SoundThere, SoundAlarm, SoundDone,
    SoundLow, SoundHot, SoundTick, SoundTock, SoundEngine, SoundLimit, SoundPlug, SoundUnplug, SoundPair, SoundCount
} Sound;

#define SOUND_PACKS 8
extern const char* const sound_pack_names[SOUND_PACKS];
extern const char* const sound_pack_says[SOUND_PACKS];

void synth_play(uint8_t pack, Sound what);
bool synth_render(int16_t* to, int count, float loud); // false once it's quiet
