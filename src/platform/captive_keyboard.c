#include "captive_keyboard.h"

bool captive_native_movement_key(SDL_Keycode key) {
    switch (key) {
        case SDLK_W: case SDLK_S: case SDLK_Q: case SDLK_E: case SDLK_A: case SDLK_D:
        case SDLK_UP: case SDLK_DOWN: case SDLK_LEFT: case SDLK_RIGHT:
        case SDLK_KP_2: case SDLK_KP_4: case SDLK_KP_6: case SDLK_KP_8:
        case SDLK_KP_7: case SDLK_KP_9:
            return true;
        default: return false;
    }
}

SDL_Keycode captive_native_held_movement(const bool *state, int count) {
    static const SDL_Keycode keys[] = {
        SDLK_KP_8, SDLK_KP_2, SDLK_KP_4, SDLK_KP_6, SDLK_KP_7, SDLK_KP_9,
        SDLK_UP, SDLK_DOWN, SDLK_LEFT, SDLK_RIGHT,
        SDLK_W, SDLK_S, SDLK_Q, SDLK_E, SDLK_A, SDLK_D
    };
    if (!state || count <= 0) return 0;
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        SDL_Scancode scan = SDL_GetScancodeFromKey(keys[i], NULL);
        if (scan > SDL_SCANCODE_UNKNOWN && (int)scan < count && state[scan])
            return keys[i];
    }
    return 0;
}

CaptiveNavigationAction captive_native_pan_key(SDL_Keycode key) {
    switch (key) {
        case SDLK_UP: case SDLK_W: case SDLK_KP_8: return CAPTIVE_NAV_ACTION_UP;
        case SDLK_DOWN: case SDLK_S: case SDLK_KP_2: return CAPTIVE_NAV_ACTION_DOWN;
        case SDLK_LEFT: case SDLK_A: case SDLK_KP_4: return CAPTIVE_NAV_ACTION_LEFT;
        case SDLK_RIGHT: case SDLK_D: case SDLK_KP_6: return CAPTIVE_NAV_ACTION_RIGHT;
        default: return CAPTIVE_NAV_ACTION_NONE;
    }
}

CaptiveNavigationAction captive_native_held_pan(const bool *state, int count) {
    static const SDL_Keycode keys[] = {
        SDLK_KP_8, SDLK_KP_2, SDLK_KP_4, SDLK_KP_6,
        SDLK_UP, SDLK_DOWN, SDLK_LEFT, SDLK_RIGHT, SDLK_W, SDLK_S, SDLK_A, SDLK_D
    };
    if (!state || count <= 0) return CAPTIVE_NAV_ACTION_NONE;
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        SDL_Scancode scan = SDL_GetScancodeFromKey(keys[i], NULL);
        if (scan > SDL_SCANCODE_UNKNOWN && (int)scan < count && state[scan])
            return captive_native_pan_key(keys[i]);
    }
    return CAPTIVE_NAV_ACTION_NONE;
}
