// Tone and speech mixer. Portable; one producer (UI task), one consumer (audio task).
#pragma once
#include <stdint.h>
#define AUDIO_RATE 22050
void audio_init(const uint8_t *voice_blob);
void audio_note(float hz, float pan, int ms, float vol, int delay_ms); // pan -1 left .. +1 right
void audio_say(int id);      // queue a phrase
void audio_hush(void);       // drop queued speech
void audio_set_voice(int on);
void audio_set_volume(int v); // 0..10
void audio_render(int16_t *lr, int frames);
