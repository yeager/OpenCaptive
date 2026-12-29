#include "captive_keyboard.h"

bool captive_native_control_press_allowed(bool repeat, bool waiting_for_release,
                                          bool focus_lost, bool minimized) {
    return !repeat && !waiting_for_release && !focus_lost && !minimized;
}

bool captive_native_mouse_look_allowed(bool in_game, bool paused, bool modal,
                                       bool focused, bool minimized) {
    return in_game && !paused && !modal && focused && !minimized;
}
#include "opencaptive.h"
#include <math.h>

bool captive_native_victory_acknowledged(const SDL_Event *event) {
    if (!event) return false;
    if (event->type == SDL_EVENT_KEY_DOWN && !event->key.repeat)
        return event->key.key == SDLK_ESCAPE || event->key.key == SDLK_RETURN ||
               event->key.key == SDLK_KP_ENTER;
    return event->type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
           event->button.button == SDL_BUTTON_LEFT;
}

SDL_Keycode captive_native_disk_chooser_key(SDL_Keycode key, SDL_Keymod modifiers) {
    if (!(modifiers & SDL_KMOD_SHIFT)) return SDLK_UNKNOWN;
    return key == SDLK_F5 || key == SDLK_F9 ? key : SDLK_UNKNOWN;
}

int captive_native_mouse_turn_steps(float *remainder, float delta) {
    if (!remainder) return 0;
    if (!isfinite(*remainder) || !isfinite(delta)) {
        *remainder = 0.0f;
        return 0;
    }
    /* Limit a single host event so a pointer warp cannot spin the view. */
    if (delta > 48.0f) delta = 48.0f;
    if (delta < -48.0f) delta = -48.0f;
    float total = *remainder + delta;
    if (total > 48.0f) total = 48.0f;
    if (total < -48.0f) total = -48.0f;
    int steps = (int)(total / 6.0f);
    *remainder = total - (float)steps * 6.0f;
    return steps;
}

bool captive_replay_encode_viewport(int x, int y, uint8_t *action, uint8_t *param) {
    if (!action || !param || x < CAPTIVE_VIEWPORT_X ||
        x >= CAPTIVE_VIEWPORT_X + CAPTIVE_VIEWPORT_WIDTH || y < CAPTIVE_VIEWPORT_Y ||
        y >= CAPTIVE_VIEWPORT_Y + CAPTIVE_VIEWPORT_HEIGHT) return false;
    unsigned offset = (unsigned)(y - CAPTIVE_VIEWPORT_Y) * CAPTIVE_VIEWPORT_WIDTH +
                      (unsigned)(x - CAPTIVE_VIEWPORT_X);
    *action = (uint8_t)(0x80u | (offset >> 8u));
    *param = (uint8_t)offset;
    return true;
}

bool captive_replay_decode_viewport(uint8_t action, uint8_t param, int *x, int *y) {
    if (!x || !y || (action & 0xC0u) != 0x80u) return false;
    unsigned offset = ((unsigned)(action & 0x3Fu) << 8u) | param;
    if (offset >= CAPTIVE_VIEWPORT_WIDTH * CAPTIVE_VIEWPORT_HEIGHT) return false;
    *x = CAPTIVE_VIEWPORT_X + (int)(offset % CAPTIVE_VIEWPORT_WIDTH);
    *y = CAPTIVE_VIEWPORT_Y + (int)(offset / CAPTIVE_VIEWPORT_WIDTH);
    return true;
}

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

bool captive_native_turn_key(SDL_Keycode key) {
    return key == SDLK_A || key == SDLK_D || key == SDLK_KP_7 || key == SDLK_KP_9;
}

bool captive_native_interaction_key(SDL_Keycode key) {
    return key == SDLK_F || key == SDLK_RETURN || key == SDLK_KP_ENTER;
}

int captive_native_iris_corner_key(SDL_Keycode key, SDL_Keymod modifiers) {
    if (!(modifiers & SDL_KMOD_ALT) ||
        (modifiers & (SDL_KMOD_CTRL | SDL_KMOD_GUI | SDL_KMOD_SHIFT)) ||
        key < SDLK_1 || key > SDLK_4) return -1;
    return (int)(key - SDLK_1);
}

SDL_Keycode captive_native_dungeon_control_key(CaptiveNavigationAction action) {
    switch (action) {
        case CAPTIVE_NAV_ACTION_UP: return SDLK_KP_8;
        case CAPTIVE_NAV_ACTION_DOWN: return SDLK_KP_2;
        case CAPTIVE_NAV_ACTION_LEFT: return SDLK_KP_4;
        case CAPTIVE_NAV_ACTION_RIGHT: return SDLK_KP_6;
        case CAPTIVE_NAV_ACTION_ORBIT: return SDLK_KP_7;
        case CAPTIVE_NAV_ACTION_LAND: return SDLK_KP_9;
        case CAPTIVE_NAV_ACTION_ZOOM_OUT: return SDLK_KP_1;
        case CAPTIVE_NAV_ACTION_ZOOM_IN: return SDLK_KP_3;
        default: return 0;
    }
}

SDL_Keycode captive_native_held_turn(const bool *state, int count) {
    static const SDL_Keycode keys[] = {SDLK_KP_7, SDLK_KP_9, SDLK_A, SDLK_D};
    if (!state || count <= 0) return 0;
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        SDL_Scancode scan = SDL_GetScancodeFromKey(keys[i], NULL);
        if (scan > SDL_SCANCODE_UNKNOWN && (int)scan < count && state[scan])
            return keys[i];
    }
    return 0;
}

SDL_Keycode captive_native_held_movement(const bool *state, int count) {
    static const SDL_Keycode keys[] = {
        SDLK_KP_8, SDLK_KP_2, SDLK_KP_4, SDLK_KP_6,
        SDLK_UP, SDLK_DOWN, SDLK_LEFT, SDLK_RIGHT,
        SDLK_W, SDLK_S, SDLK_Q, SDLK_E, SDLK_KP_7, SDLK_KP_9, SDLK_A, SDLK_D
    };
    if (!state || count <= 0) return 0;
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        SDL_Scancode scan = SDL_GetScancodeFromKey(keys[i], NULL);
        if (scan > SDL_SCANCODE_UNKNOWN && (int)scan < count && state[scan])
            return keys[i];
    }
    return 0;
}

uint64_t captive_native_move_repeat_deadline(uint64_t now, uint32_t cooldown) {
    return cooldown ? now : now + 75u;
}

uint64_t captive_native_control_repeat_deadline(uint64_t now, SDL_Keycode key,
                                               uint32_t cooldown) {
    return captive_native_turn_key(key) ? now + 75u :
           captive_native_move_repeat_deadline(now, cooldown);
}

void captive_native_due_keys(const bool *state, int count, uint64_t now,
    uint64_t turn_deadline, uint64_t move_deadline, uint32_t move_cooldown,
    SDL_Keycode keys[2]) {
    if (!keys) return;
    SDL_Keycode move = captive_native_held_movement(state, count);
    keys[0] = now >= turn_deadline ? captive_native_held_turn(state, count) : 0;
    keys[1] = now >= move_deadline && !move_cooldown &&
              !captive_native_turn_key(move) ? move : 0;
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

/* Replay actions use a stable byte code rather than SDL keycode values,
 * which are not guaranteed to be identical across platforms. */
SDL_Keycode captive_native_dungeon_key(SDL_Keycode key) {
    if (key == SDLK_LEFT) return SDLK_KP_4;
    if (key == SDLK_RIGHT) return SDLK_KP_6;
    return key;
}

bool captive_replay_encode_key(SDL_Keycode key, uint8_t *action) {
    if (!action) return false;
    key = captive_native_dungeon_key(key);
    switch (key) {
        case SDLK_W: case SDLK_UP: case SDLK_KP_8: *action = 1; return true;
        case SDLK_S: case SDLK_DOWN: case SDLK_KP_2: *action = 2; return true;
        case SDLK_Q: case SDLK_KP_4: *action = 3; return true;
        case SDLK_E: case SDLK_KP_6: *action = 4; return true;
        case SDLK_A: *action = 5; return true;
        case SDLK_D: *action = 6; return true;
        case SDLK_M: *action = 7; return true;
        case SDLK_I: *action = 8; return true;
        case SDLK_T: *action = 9; return true;
        case SDLK_1: *action = 10; return true;
        case SDLK_2: *action = 11; return true;
        case SDLK_3: *action = 12; return true;
        case SDLK_4: *action = 13; return true;
        case SDLK_SPACE: *action = 14; return true;
        case SDLK_F:
        case SDLK_RETURN:
        case SDLK_KP_ENTER: *action = 15; return true;
        case SDLK_PERIOD: *action = 16; return true;
        case SDLK_COMMA: *action = 17; return true;
        case SDLK_H: *action = 18; return true;
        case SDLK_KP_3: *action = 19; return true;
        case SDLK_KP_1: *action = 20; return true;
        case SDLK_KP_7: *action = 21; return true;
        case SDLK_KP_9: *action = 22; return true;
        default: return false;
    }
}

SDL_Keycode captive_replay_decode_key(uint8_t action) {
    static const SDL_Keycode keys[] = {
        SDLK_UNKNOWN, SDLK_W, SDLK_S, SDLK_Q, SDLK_E, SDLK_A, SDLK_D,
        SDLK_M, SDLK_I, SDLK_T, SDLK_1, SDLK_2, SDLK_3, SDLK_4,
        SDLK_SPACE, SDLK_F, SDLK_PERIOD, SDLK_COMMA, SDLK_H, SDLK_KP_3, SDLK_KP_1,
        SDLK_KP_7, SDLK_KP_9
    };
    return action < sizeof(keys) / sizeof(keys[0]) ? keys[action] : SDLK_UNKNOWN;
}
