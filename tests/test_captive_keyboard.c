#include "captive_keyboard.h"
#include <assert.h>

int main(void) {
    assert(SDL_Init(SDL_INIT_EVENTS));
    bool state[SDL_SCANCODE_COUNT] = {false};
    const SDL_Keycode keys[] = {
        SDLK_KP_8, SDLK_KP_2, SDLK_KP_4, SDLK_KP_6,
        SDLK_UP, SDLK_DOWN, SDLK_LEFT, SDLK_RIGHT,
        SDLK_W, SDLK_S, SDLK_Q, SDLK_E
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
    assert(!captive_native_movement_key(SDLK_KP_7));
    assert(!captive_native_movement_key(SDLK_F5));
    SDL_Quit();
    return 0;
}
