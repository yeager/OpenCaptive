#ifndef SOUND_H
#define SOUND_H

#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stdint.h>

#define MAX_SOUND_SAMPLES 64
#define SOUND_SAMPLE_RATE 22050
#define MAX_CHANNELS 8
#define SOUND_MIX_SAMPLES 1024

typedef struct {
    int8_t  *data;
    uint32_t length;
    uint32_t sample_rate;
} SoundSample;

typedef struct {
    const SoundSample *sample;
    double   position;
    float    volume;
    float    pitch;
    bool     playing;
    bool     looping;
} SoundChannel;

typedef struct {
    SDL_AudioStream *stream;
    SDL_AudioDeviceID device;
    SoundSample samples[MAX_SOUND_SAMPLES];
    int num_samples;
    SoundChannel channels[MAX_CHANNELS];
    float master_volume;
    float reverb_amount;
    bool initialized;
    bool enabled;
    bool reverb_enabled;
    uint32_t sample_rate;
    int16_t *aux_buf[4];
    bool    *aux_pending[4];
    int      aux_count;
} SoundSystem;

bool sound_init(SoundSystem *snd, uint32_t sample_rate);
void sound_shutdown(SoundSystem *snd);
int  sound_load_raw(SoundSystem *snd, const int8_t *data, uint32_t length, uint32_t rate);
int  sound_load_8svx(SoundSystem *snd, const uint8_t *data, uint32_t size);
void sound_play(SoundSystem *snd, int sample_id, float volume, float pitch);
void sound_play_loop(SoundSystem *snd, int sample_id, float volume, float pitch);
void sound_stop_all(SoundSystem *snd);
void sound_set_enabled(SoundSystem *snd, bool enabled);
void sound_set_volume(SoundSystem *snd, float volume);
void sound_set_reverb(SoundSystem *snd, bool enabled, float amount);
void sound_register_aux(SoundSystem *snd, int16_t *buf, bool *pending);
/* Render one channel into an existing mono buffer, retaining its fractional
 * source position across calls. No audio device is required. */
void sound_mix_channel(SoundChannel *channel, uint32_t output_rate,
                       float master_volume, int16_t *buffer, size_t count);
/* Keep a short queue independent of the renderer's frame rate. */
bool sound_needs_mix(const SoundSystem *snd);
void sound_mix(SoundSystem *snd);

#endif
