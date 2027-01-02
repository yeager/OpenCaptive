#include "captive_original.h"

#include "captive_pc.h"
#include "i18n.h"
#include "save_paths.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SAMPLE_RATE = 44100 };

typedef struct {
    const DataVFS *vfs;
    const char *save_directory;
} Files;

static char last_error[160];

const char *captive_original_error(void) { return last_error; }

/* The game's own names use backslashes; only the data directory and the saved
 * game are within its reach. */
static bool plain_name(const char *name, char out[64]) {
    size_t n = strlen(name);
    if (!n || n >= 64 || strstr(name, "..") || strchr(name, ':') || name[0] == '\\') return false;
    for (size_t i = 0; i <= n; i++) out[i] = name[i] == '\\' ? '/' : name[i];
    return true;
}

static bool is_saved_game(const char *name) {
    size_t n = strlen(name);
    return n > 4 && !strchr(name, '/') && !strcmp(name + n - 4, ".SAV");
}

static uint8_t *read_file(void *user, const char *name, size_t *size) {
    Files *files = user;
    char plain[64], path[SAVE_DIRECTORY_MAX + 80];
    if (!plain_name(name, plain)) return NULL;
    if (is_saved_game(plain) &&
        save_path_for_read(files->save_directory, plain, path, sizeof(path))) {
        size_t length = 0;
        void *loaded = SDL_LoadFile(path, &length);
        if (loaded) {
            uint8_t *copy = malloc(length ? length : 1);
            if (copy) memcpy(copy, loaded, length);
            SDL_free(loaded);
            *size = length;
            return copy;
        }
    }
    uint8_t *data = vfs_read_file(files->vfs, plain, size);
    if (data) return data;
    /* Archives and copies from Unix often keep the directory in small letters. */
    for (char *c = plain; *c; c++)
        if (*c >= 'A' && *c <= 'Z') *c = (char)(*c - 'A' + 'a');
    return vfs_read_file(files->vfs, plain, size);
}

/* Write beside the old file and swap, so that a full disk cannot lose it. */
static bool write_file(void *user, const char *name, const uint8_t *data, size_t size) {
    Files *files = user;
    char plain[64], path[SAVE_DIRECTORY_MAX + 80], fresh[SAVE_DIRECTORY_MAX + 88];
    if (!plain_name(name, plain) || !is_saved_game(plain) ||
        !save_path_for_write(files->save_directory, plain, path, sizeof(path))) return false;
    snprintf(fresh, sizeof(fresh), "%s.new", path);
    FILE *f = fopen(fresh, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, size, f) == size;
    ok = fclose(f) == 0 && ok;
    if (ok) {
        ok = SDL_RenamePath(fresh, path);
    }
    if (!ok) remove(fresh);
    return ok;
}

bool captive_original_available(const DataVFS *vfs) {
    static const char *const needed[] = { "CAPPO.EXE", "GM.EXE", "CAPICS\\GAMESCRN.PL5" };
    Files files = { .vfs = vfs, .save_directory = "" };
    for (size_t i = 0; i < sizeof(needed) / sizeof(needed[0]); i++) {
        size_t size = 0;
        uint8_t *data = read_file(&files, needed[i], &size);
        free(data);
        if (!data || !size) return false;
    }
    return true;
}

unsigned char captive_original_scancode(int key) {
    static const unsigned char letters[26] = {
        0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32,
        0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C
    };
    if (key >= SDL_SCANCODE_A && key <= SDL_SCANCODE_Z) return letters[key - SDL_SCANCODE_A];
    if (key >= SDL_SCANCODE_1 && key <= SDL_SCANCODE_0)
        return (unsigned char)(key - SDL_SCANCODE_1 + 0x02);
    if (key >= SDL_SCANCODE_F1 && key <= SDL_SCANCODE_F9)
        return (unsigned char)(key - SDL_SCANCODE_F1 + 0x3B);
    switch (key) {
    case SDL_SCANCODE_ESCAPE: return 0x01;
    case SDL_SCANCODE_MINUS: return 0x0C;
    case SDL_SCANCODE_EQUALS: return 0x0D;
    case SDL_SCANCODE_BACKSPACE: case SDL_SCANCODE_DELETE: return 0x0E;
    case SDL_SCANCODE_TAB: return 0x0F;
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: return 0x1C;
    case SDL_SCANCODE_SPACE: return 0x39;
    case SDL_SCANCODE_COMMA: return 0x33;
    case SDL_SCANCODE_PERIOD: return 0x34;
    case SDL_SCANCODE_HOME: case SDL_SCANCODE_KP_7: return 0x47;
    case SDL_SCANCODE_UP: case SDL_SCANCODE_KP_8: return 0x48;
    case SDL_SCANCODE_PAGEUP: case SDL_SCANCODE_KP_9: return 0x49;
    case SDL_SCANCODE_LEFT: case SDL_SCANCODE_KP_4: return 0x4B;
    case SDL_SCANCODE_KP_5: return 0x4C;
    case SDL_SCANCODE_RIGHT: case SDL_SCANCODE_KP_6: return 0x4D;
    case SDL_SCANCODE_END: case SDL_SCANCODE_KP_1: return 0x4F;
    case SDL_SCANCODE_DOWN: case SDL_SCANCODE_KP_2: return 0x50;
    case SDL_SCANCODE_PAGEDOWN: case SDL_SCANCODE_KP_3: return 0x51;
    default: return 0;
    }
}

/* WASD with Q and E to turn. The letter itself goes to the game as well: it
 * only listens to letters while a name is being typed, and only to the keypad
 * while the droids move. */
static unsigned char movement_scancode(SDL_Scancode key) {
    switch (key) {
    case SDL_SCANCODE_W: return 0x48;
    case SDL_SCANCODE_S: return 0x50;
    case SDL_SCANCODE_A: return 0x4B;
    case SDL_SCANCODE_D: return 0x4D;
    case SDL_SCANCODE_Q: return 0x47;
    case SDL_SCANCODE_E: return 0x49;
    default: return 0;
    }
}

static void feed_audio(CaptivePc *pc, SDL_AudioStream *stream, int volume) {
    int16_t samples[2048];
    for (;;) {
        size_t count = captive_pc_audio(pc, samples, SDL_arraysize(samples));
        if (!count) return;
        /* After a stall, drop sound instead of playing it late. */
        if (!stream || SDL_GetAudioStreamQueued(stream) > SAMPLE_RATE / 4 * 2) continue;
        for (size_t i = 0; i < count; i++) samples[i] = (int16_t)(samples[i] * volume / 100);
        SDL_PutAudioStreamData(stream, samples, (int)(count * sizeof(samples[0])));
    }
}

static bool write_picture(const char *path, const uint32_t *pixels) {
    SDL_Surface *surface = SDL_CreateSurfaceFrom(CAPTIVE_PC_WIDTH, CAPTIVE_PC_HEIGHT,
                                                 SDL_PIXELFORMAT_ARGB8888, (void *)pixels,
                                                 CAPTIVE_PC_WIDTH * 4);
    bool ok = surface && SDL_SaveBMP(surface, path);
    SDL_DestroySurface(surface);
    return ok;
}

CaptiveOriginalResult captive_original_run(OpenCaptiveRenderer *renderer,
                                           const OpenCaptiveConfig *config,
                                           const DataVFS *vfs,
                                           const CaptiveOriginalOptions *options) {
    static uint32_t pixels[CAPTIVE_PC_WIDTH * CAPTIVE_PC_HEIGHT];
    Files files = { .vfs = vfs, .save_directory = options->save_directory };
    CaptivePcFiles calls = { &files, read_file, write_file };
    last_error[0] = '\0';
    CaptivePc *pc = captive_pc_create(&calls, options->intro, SAMPLE_RATE,
                                      options->music, options->effects);
    if (!pc) {
        snprintf(last_error, sizeof(last_error), "%s", _("Out of memory"));
        return CAPTIVE_ORIGINAL_FAILED;
    }
    renderer_set_canvas(renderer, CAPTIVE_PC_WIDTH, CAPTIVE_PC_HEIGHT, config);
    SDL_AudioSpec spec = { .format = SDL_AUDIO_S16, .channels = 1, .freq = SAMPLE_RATE };
    SDL_AudioStream *stream = options->capture_path ? NULL :
        SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
    if (stream) SDL_ResumeAudioStreamDevice(stream);
    bool cursor = SDL_CursorVisible();
    SDL_HideCursor(); /* the game draws its own hand */

    CaptiveOriginalResult result = CAPTIVE_ORIGINAL_MENU;
    bool running = true, left = false, right = false, focused = true;
    int fingers = 0;
    float x = CAPTIVE_PC_WIDTH / 2.0f, y = CAPTIVE_PC_HEIGHT / 2.0f;
    uint64_t before = SDL_GetTicksNS();
    double captured = 0;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            switch (event.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                result = CAPTIVE_ORIGINAL_QUIT;
                running = false;
                break;
            case SDL_EVENT_WINDOW_FOCUS_LOST:
            case SDL_EVENT_DID_ENTER_BACKGROUND: focused = false; break;
            case SDL_EVENT_WINDOW_FOCUS_GAINED:
            case SDL_EVENT_DID_ENTER_FOREGROUND: focused = true; break;
            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_KEY_UP: {
                bool down = event.type == SDL_EVENT_KEY_DOWN;
                if (down && event.key.key == SDLK_F10 && !event.key.repeat) {
                    running = false;
                    break;
                }
                if (down && !event.key.repeat &&
                    (event.key.key == SDLK_F11 ||
                     (event.key.key == SDLK_RETURN && (event.key.mod & SDL_KMOD_ALT)))) {
                    bool full = SDL_GetWindowFlags(renderer->window) & SDL_WINDOW_FULLSCREEN;
                    SDL_SetWindowFullscreen(renderer->window, !full);
                    break;
                }
                captive_pc_key(pc, captive_original_scancode(event.key.scancode), down);
                captive_pc_key(pc, movement_scancode(event.key.scancode), down);
                break;
            }
            case SDL_EVENT_MOUSE_MOTION:
                renderer_window_to_canvas(renderer, event.motion.x, event.motion.y, &x, &y);
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
                renderer_window_to_canvas(renderer, event.button.x, event.button.y, &x, &y);
                if (event.button.button == SDL_BUTTON_LEFT) left = event.button.down;
                else if (event.button.button == SDL_BUTTON_RIGHT) right = event.button.down;
                break;
            /* On a touch screen the first finger is the pointer and the left
             * button, and a second finger the right one. */
            case SDL_EVENT_FINGER_DOWN:
                if (++fingers == 2) { left = false; right = true; }
                break;
            case SDL_EVENT_FINGER_UP:
            case SDL_EVENT_FINGER_CANCELED:
                if (fingers > 0) fingers--;
                if (fingers < 2) right = false;
                break;
            default: break;
            }
            /* Each change reaches the game, also two within one frame. */
            captive_pc_mouse(pc, (int)x, (int)y, left, right);
        }
        uint64_t now = SDL_GetTicksNS();
        double passed = (double)(now - before) / 1e9;
        before = now;
        if (options->capture_path) passed = 0.02;
        else if (!focused) { SDL_Delay(20); passed = 0; }
        CaptivePcStatus status = captive_pc_run(pc, passed);
        feed_audio(pc, stream, options->volume);
        captive_pc_picture(pc, pixels);
        renderer_present(renderer, pixels);
        if (status == CAPTIVE_PC_FAILED) {
            snprintf(last_error, sizeof(last_error), "%s", captive_pc_error(pc));
            result = CAPTIVE_ORIGINAL_FAILED;
        }
        if (status != CAPTIVE_PC_RUNNING) running = false;
        if (options->capture_path && (captured += passed) >= options->capture_seconds) {
            if (!write_picture(options->capture_path, pixels)) {
                snprintf(last_error, sizeof(last_error), "%s", SDL_GetError());
                result = CAPTIVE_ORIGINAL_FAILED;
            } else if (running) result = CAPTIVE_ORIGINAL_QUIT;
            running = false;
        }
        /* With vertical sync this waits next to nothing. */
        uint64_t spent = SDL_GetTicksNS() - now;
        if (!options->capture_path && spent < 14000000) SDL_DelayPrecise(14000000 - spent);
    }
    SDL_DestroyAudioStream(stream);
    if (cursor) SDL_ShowCursor();
    captive_pc_destroy(pc);
    return result;
}
