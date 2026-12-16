#ifndef CAPTIVE_KEYBOARD_H
#define CAPTIVE_KEYBOARD_H

#include <SDL3/SDL.h>
#include <stdbool.h>

bool captive_native_movement_key(SDL_Keycode key);
/* Resolve a held movement key using the current SDL keyboard layout. */
SDL_Keycode captive_native_held_movement(const bool *state, int count);

#endif
