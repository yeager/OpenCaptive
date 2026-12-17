#include "captive_keyboard.h"
#include <assert.h>

int main(void) {
    assert(SDL_Init(SDL_INIT_EVENTS));
    bool state[SDL_SCANCODE_COUNT] = {false};
    const SDL_Keycode keys[] = {
        SDLK_KP_8, SDLK_KP_2, SDLK_KP_4, SDLK_KP_6, SDLK_KP_7, SDLK_KP_9,
        SDLK_UP, SDLK_DOWN, SDLK_LEFT, SDLK_RIGHT,
        SDLK_W, SDLK_S, SDLK_Q, SDLK_E, SDLK_A, SDLK_D
    };
    assert(!captive_native_held_movement(NULL, 0));
    assert(!captive_native_held_movement(state, SDL_SCANCODE_COUNT));
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        SDL_Scancode scan = SDL_GetScancodeFromKey(keys[i], NULL);
        assert(scan > SDL_SCANCODE_UNKNOWN && scan < SDL_SCANCODE_COUNT);
        assert(captive_native_movement_key(keys[i]));
        state[scan] = true;
        assert(captive_native_held_movement(state, SDL_SCANCODE_COUNT) == keys[i]);
        assert(!captive_native_held_movement(state, (int)scan));
        state[scan] = false;
    }
    assert(!captive_native_movement_key(SDLK_KP_5));
    assert(!captive_native_movement_key(SDLK_F5));
    const SDL_Keycode pan_keys[] = {
        SDLK_UP, SDLK_W, SDLK_KP_8, SDLK_DOWN, SDLK_S, SDLK_KP_2,
        SDLK_LEFT, SDLK_A, SDLK_KP_4, SDLK_RIGHT, SDLK_D, SDLK_KP_6
    };
    const CaptiveNavigationAction directions[] = {
        CAPTIVE_NAV_ACTION_UP, CAPTIVE_NAV_ACTION_DOWN,
        CAPTIVE_NAV_ACTION_LEFT, CAPTIVE_NAV_ACTION_RIGHT
    };
    for (size_t i = 0; i < sizeof(pan_keys) / sizeof(pan_keys[0]); ++i) {
        SDL_Scancode scan = SDL_GetScancodeFromKey(pan_keys[i], NULL);
        assert(scan > SDL_SCANCODE_UNKNOWN && scan < SDL_SCANCODE_COUNT);
        assert(captive_native_pan_key(pan_keys[i]) == directions[i / 3]);
        state[scan] = true;
        assert(captive_native_held_pan(state, SDL_SCANCODE_COUNT) == directions[i / 3]);
        assert(captive_native_held_pan(state, (int)scan) == CAPTIVE_NAV_ACTION_NONE);
        state[scan] = false;
    }
    assert(captive_native_held_pan(NULL, 0) == CAPTIVE_NAV_ACTION_NONE);
    assert(captive_native_pan_key(SDLK_KP_7) == CAPTIVE_NAV_ACTION_NONE);
    assert(captive_native_pan_key(SDLK_Q) == CAPTIVE_NAV_ACTION_NONE);
    SDL_Quit();
    return 0;
}
