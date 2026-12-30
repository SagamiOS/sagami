#pragma once
/* Empty stub. doomgeneric's i_sound.c includes <SDL_mixer.h> when
 * FEATURE_SOUND is defined, but uses no SDL_mixer symbols itself;
 * the sound/music modules are provided by platform/sound_sagami.c
 * feeding /dev/dsp. This header exists only to satisfy that include
 * without pulling in SDL. */
