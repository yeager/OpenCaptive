#include "sound.h"
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void put_be32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)(value >> 24);
    p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8);
    p[3] = (uint8_t)value;
}

static void test_shutdown_without_audio_device(void) {
    SoundSystem sound = {0};
    const int8_t sample[] = {1, -2, 3};
    assert(sound_load_raw(&sound, sample, sizeof(sample), 8000) == 0);
    assert(sound.num_samples == 1);

    /* Loading samples is independent of SDL device creation.  Shutdown must
     * release them even when sound_init() was never successful. */
    sound_shutdown(&sound);
    assert(sound.num_samples == 0);
    assert(sound.samples[0].data == NULL);
}

static void test_master_volume_is_clamped(void) {
    SoundSystem sound = {0};
    sound.master_volume = 0.8f;
    sound_set_volume(&sound, 0.25f);
    assert(sound.master_volume == 0.25f);
    sound_set_volume(&sound, -1.0f);
    assert(sound.master_volume == 0.0f);
    sound_set_volume(&sound, 2.0f);
    assert(sound.master_volume == 1.0f);
}

static void test_8svx_respects_form_extent(void) {
    uint8_t form[12 + 8 + 20 + 8 + 2 + 1] = {0};
    memcpy(form, "FORM", 4);
    put_be32(form + 4, 4 + 8 + 20); /* FORM ends before the BODY chunk. */
    memcpy(form + 8, "8SVX", 4);
    memcpy(form + 12, "VHDR", 4);
    put_be32(form + 16, 20);
    form[12 + 8 + 12] = 0x1f;
    form[12 + 8 + 13] = 0x40;
    SoundSystem sound = {0};
    assert(sound_load_8svx(&sound, form, sizeof(form)) == -1);
    sound_shutdown(&sound);
}

static void test_fractional_channel_continuity(void) {
    int8_t samples[257];
    int16_t whole[4096] = {0}, chunks[4096] = {0};
    for (unsigned i = 0; i < sizeof(samples); ++i)
        samples[i] = (int8_t)((int)(i % 201u) - 100);
    SoundSample sample = {samples, sizeof(samples), 8000};
    SoundChannel a = {.sample = &sample, .volume = 0.5f, .pitch = 0.85f,
                      .playing = true, .looping = true};
    SoundChannel b = a;
    sound_mix_channel(&a, 48000, 0.8f, whole, 4096);
    size_t offset = 0;
    while (offset < 4096) {
        size_t count = 37;
        if (count > 4096 - offset) count = 4096 - offset;
        sound_mix_channel(&b, 48000, 0.8f, chunks + offset, count);
        offset += count;
    }
    assert(a.playing && b.playing && a.position == b.position);
    assert(memcmp(whole, chunks, sizeof(whole)) == 0);

    /* A half-rate source must retain the half sample between calls. */
    a = (SoundChannel){.sample = &sample, .volume = 1.0f, .pitch = 1.0f,
                       .playing = true};
    memset(whole, 0, sizeof(whole));
    sound_mix_channel(&a, 16000, 1.0f, whole, 1);
    assert(a.position == 0.5 && a.playing);
    sound_mix_channel(&a, 16000, 1.0f, whole + 1, 3);
    assert(a.position == 2.0 && whole[0] == whole[1] && whole[2] == whole[3]);
    sound_mix_channel(&a, 16000, 1.0f, whole + 4, 1024);
    assert(!a.playing);

    a.playing = true;
    a.position = NAN;
    sound_mix_channel(&a, 16000, 1.0f, whole, 1);
    assert(!a.playing);
}

static void test_audio_queue_pacing(void) {
    SDL_AudioSpec spec = {.format = SDL_AUDIO_S16, .channels = 1, .freq = 22050};
    SoundSystem sound = {0};
    assert(!sound_needs_mix(NULL) && !sound_needs_mix(&sound));
    sound.stream = SDL_CreateAudioStream(&spec, &spec);
    assert(sound.stream);
    sound.initialized = sound.enabled = true;
    sound.sample_rate = 22050;
    sound.master_volume = 1.0f;
    assert(sound_needs_mix(&sound));
    sound_mix(&sound);
    assert(sound_needs_mix(&sound));
    sound_mix(&sound);
    assert(!sound_needs_mix(&sound));
    int16_t output[SOUND_MIX_SAMPLES];
    assert(SDL_GetAudioStreamData(sound.stream, output, sizeof(output)) == sizeof(output));
    assert(sound_needs_mix(&sound));
    /* Muting effects must leave the independently controlled music bus
     * running. Auxiliary samples still reach the output. */
    sound_set_enabled(&sound, false);
    assert(sound_needs_mix(&sound));
    assert(SDL_ClearAudioStream(sound.stream));
    int16_t auxiliary[SOUND_MIX_SAMPLES];
    for (unsigned i = 0u; i < SOUND_MIX_SAMPLES; ++i) auxiliary[i] = 1234;
    bool pending = true;
    sound_register_aux(&sound, auxiliary, &pending);
    sound_mix(&sound);
    assert(!pending);
    assert(SDL_GetAudioStreamData(sound.stream, output, sizeof(output)) == sizeof(output));
    assert(output[0] == 1234);
    SDL_DestroyAudioStream(sound.stream);
}

int main(void) {
    test_audio_queue_pacing();
    test_fractional_channel_continuity();
    test_shutdown_without_audio_device();
    test_master_volume_is_clamped();
    test_8svx_respects_form_extent();
    puts("All sound tests passed");
    return 0;
}
