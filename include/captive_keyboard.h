#ifndef CAPTIVE_KEYBOARD_H
#define CAPTIVE_KEYBOARD_H

#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stdint.h>
#include "captive_navigation.h"

bool captive_native_movement_key(SDL_Keycode key);
/* A control press queued before a handoff or focus loss must not move the
 * new view. Held controls resume only after the release gate clears. */
bool captive_native_control_press_allowed(bool repeat, bool waiting_for_release,
                                          bool focus_lost, bool minimized);
/* Relative pointer input belongs only to the focused, unobstructed dungeon. */
bool captive_native_mouse_look_allowed(bool in_game, bool paused, bool modal,
                                       bool focused, bool minimized);
bool captive_native_turn_key(SDL_Keycode key);
/* Interactions are triggered once per press, independently of host repeat. */
bool captive_native_interaction_key(SDL_Keycode key);
/* Alt+1 through Alt+4 operate the facing iris without changing droids. */
int captive_native_iris_corner_key(SDL_Keycode key, SDL_Keymod modifiers);
/* Shift+F5/F9 opens the slot chooser. Plain F5/F9 keeps quick I/O. */
SDL_Keycode captive_native_disk_chooser_key(SDL_Keycode key, SDL_Keymod modifiers);
/* Acknowledge the native campaign result once per deliberate input. */
bool captive_native_victory_acknowledged(const SDL_Event *event);
SDL_Keycode captive_native_dungeon_control_key(CaptiveNavigationAction action);
SDL_Keycode captive_native_held_turn(const bool *state, int count);
/* Resolve independently due turn and movement inputs. */
/* Successful steps wait on the simulation cooldown. Blocked steps retry
 * after a short host delay to avoid repeated interaction feedback. */
uint64_t captive_native_move_repeat_deadline(uint64_t now, uint32_t cooldown);
/* Turns repeat at the turn cadence even while a step is cooling down. */
uint64_t captive_native_control_repeat_deadline(uint64_t now, SDL_Keycode key,
                                               uint32_t cooldown);
void captive_native_due_keys(const bool *state, int count, uint64_t now,
    uint64_t turn_deadline, uint64_t move_deadline, uint32_t move_cooldown,
    SDL_Keycode keys[2]);
/* Normalize native dungeon cursor keys to their keypad movement equivalents. */
SDL_Keycode captive_native_dungeon_key(SDL_Keycode key);
/* Resolve a held movement key using the current SDL keyboard layout. */
SDL_Keycode captive_native_held_movement(const bool *state, int count);
/* Replay codes preserve native dungeon movement semantics across layouts. */
bool captive_replay_encode_key(SDL_Keycode key, uint8_t *action);
SDL_Keycode captive_replay_decode_key(uint8_t action);
/* Modal password edits occupy distinct replay actions. */
#define CAPTIVE_REPLAY_PASSWORD_TEXT 0x40u
#define CAPTIVE_REPLAY_PASSWORD_KEY  0x41u
#define CAPTIVE_REPLAY_COMPUTER      0x42u
#define CAPTIVE_REPLAY_POWER_PANEL   0x43u
#define CAPTIVE_REPLAY_PASSAGE_SELECT 0x44u
#define CAPTIVE_REPLAY_PASSAGE_STRIP  0x45u
/* Viewport clicks use the reserved 0x80..0xBF action range and one parameter byte. */
bool captive_replay_encode_viewport(int x, int y, uint8_t *action, uint8_t *param);
bool captive_replay_decode_viewport(uint8_t action, uint8_t param, int *x, int *y);
/* Map and orbit use the same four pan directions. */
CaptiveNavigationAction captive_native_pan_key(SDL_Keycode key);
CaptiveNavigationAction captive_native_held_pan(const bool *state, int count);
/* Accumulate scaled relative mouse motion into bounded quarter turns. */
int captive_native_mouse_turn_steps(float *remainder, float delta);

#endif
