#include "captive_keyboard.h"
#include "opencaptive.h"
#include <assert.h>
#include <math.h>

int main(void) {
    assert(SDL_Init(SDL_INIT_EVENTS));
    SDL_Event result = {0};
    assert(!captive_native_victory_acknowledged(NULL));
    assert(!captive_native_victory_acknowledged(&result));
    result.type = SDL_EVENT_KEY_DOWN;
    result.key.key = SDLK_RETURN;
    assert(captive_native_victory_acknowledged(&result));
    result.key.repeat = true;
    assert(!captive_native_victory_acknowledged(&result));
    result.key.repeat = false;
    result.key.key = SDLK_ESCAPE;
    assert(captive_native_victory_acknowledged(&result));
    result.key.key = SDLK_KP_ENTER;
    assert(captive_native_victory_acknowledged(&result));
    result.key.key = SDLK_SPACE;
    assert(!captive_native_victory_acknowledged(&result));
    result.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    result.button.button = SDL_BUTTON_RIGHT;
    assert(!captive_native_victory_acknowledged(&result));
    result.button.button = SDL_BUTTON_LEFT;
    assert(captive_native_victory_acknowledged(&result));
    for (unsigned flags = 0u; flags < 32u; ++flags)
        assert(captive_native_mouse_look_allowed((flags & 1u) != 0u,
            (flags & 2u) != 0u, (flags & 4u) != 0u, (flags & 8u) != 0u,
            (flags & 16u) != 0u) == (flags == 9u));
    /* A queued press cannot cross a view handoff or a focus boundary. */
    for (unsigned flags = 0u; flags < 16u; ++flags)
        assert(captive_native_control_press_allowed((flags & 1u) != 0u,
            (flags & 2u) != 0u, (flags & 4u) != 0u, (flags & 8u) != 0u) == (flags == 0u));
    assert(captive_native_disk_chooser_key(SDLK_F5, SDL_KMOD_LSHIFT) == SDLK_F5);
    assert(captive_native_disk_chooser_key(SDLK_F9, SDL_KMOD_RSHIFT) == SDLK_F9);
    assert(captive_native_disk_chooser_key(SDLK_F5, SDL_KMOD_NONE) == SDLK_UNKNOWN);
    assert(captive_native_disk_chooser_key(SDLK_F9, SDL_KMOD_CTRL) == SDLK_UNKNOWN);
    assert(captive_native_disk_chooser_key(SDLK_F6, SDL_KMOD_SHIFT) == SDLK_UNKNOWN);
    for (int i = 0; i < 4; ++i) {
        assert(captive_native_iris_corner_key(SDLK_1 + i, SDL_KMOD_LALT) == i);
        assert(captive_native_iris_corner_key(SDLK_1 + i, SDL_KMOD_RALT) == i);
        assert(captive_native_iris_corner_key(SDLK_1 + i, SDL_KMOD_NONE) == -1);
    }
    assert(captive_native_iris_corner_key(SDLK_5, SDL_KMOD_ALT) == -1);
    assert(captive_native_iris_corner_key(SDLK_1, SDL_KMOD_ALT | SDL_KMOD_CTRL) == -1);
    assert(captive_native_move_repeat_deadline(100u, 2u) == 100u);
    assert(captive_native_move_repeat_deadline(100u, 0u) == 175u);
    /* A simultaneous keyboard step must not accelerate a held mouse turn. */
    assert(captive_native_control_repeat_deadline(100u, SDLK_KP_7, 0u) == 175u);
    assert(captive_native_control_repeat_deadline(100u, SDLK_KP_7, 3u) == 175u);
    assert(captive_native_control_repeat_deadline(100u, SDLK_KP_8, 3u) == 100u);
    assert(captive_native_control_repeat_deadline(100u, SDLK_KP_8, 0u) == 175u);
    float turn = 0.0f;
    assert(captive_native_mouse_turn_steps(&turn, 2.0f) == 0);
    assert(captive_native_mouse_turn_steps(&turn, 3.0f) == 0);
    assert(captive_native_mouse_turn_steps(&turn, 2.0f) == 1 && turn == 1.0f);
    assert(captive_native_mouse_turn_steps(&turn, -8.0f) == -1 && turn == -1.0f);
    assert(captive_native_mouse_turn_steps(&turn, 1000.0f) == 7 && turn == 5.0f);
    assert(captive_native_mouse_turn_steps(&turn, INFINITY) == 0 && turn == 0.0f);
    assert(captive_native_mouse_turn_steps(NULL, 1.0f) == 0);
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
    assert(!captive_native_turn_key(SDLK_LEFT));
    assert(!captive_native_turn_key(SDLK_RIGHT));
    assert(!captive_native_turn_key(SDLK_W));
    assert(captive_native_dungeon_control_key(CAPTIVE_NAV_ACTION_UP) == SDLK_KP_8);
    assert(captive_native_dungeon_control_key(CAPTIVE_NAV_ACTION_DOWN) == SDLK_KP_2);
    assert(captive_native_dungeon_control_key(CAPTIVE_NAV_ACTION_LEFT) == SDLK_KP_4);
    assert(captive_native_dungeon_control_key(CAPTIVE_NAV_ACTION_RIGHT) == SDLK_KP_6);
    assert(captive_native_turn_key(captive_native_dungeon_control_key(CAPTIVE_NAV_ACTION_ORBIT)));
    assert(captive_native_turn_key(captive_native_dungeon_control_key(CAPTIVE_NAV_ACTION_LAND)));
    assert(!captive_native_turn_key(captive_native_dungeon_control_key(CAPTIVE_NAV_ACTION_UP)));
    assert(!captive_native_held_turn(NULL, 0));
    const SDL_Keycode turns[] = {SDLK_A, SDLK_D, SDLK_KP_7, SDLK_KP_9};
    SDL_Scancode forward_scan = SDL_GetScancodeFromKey(SDLK_W, NULL);
    assert(forward_scan > SDL_SCANCODE_UNKNOWN && forward_scan < SDL_SCANCODE_COUNT);
    state[forward_scan] = true;
    for (size_t i = 0; i < sizeof(turns) / sizeof(turns[0]); ++i) {
        SDL_Scancode scan = SDL_GetScancodeFromKey(turns[i], NULL);
        assert(scan > SDL_SCANCODE_UNKNOWN && scan < SDL_SCANCODE_COUNT);
        state[scan] = true;
        assert(captive_native_turn_key(turns[i]));
        assert(captive_native_held_turn(state, SDL_SCANCODE_COUNT) == turns[i]);
        assert(captive_native_held_movement(state, SDL_SCANCODE_COUNT) == SDLK_W);
        SDL_Keycode due[2];
        captive_native_due_keys(state, SDL_SCANCODE_COUNT, 100, 100, 100, 2, due);
        assert(due[0] == turns[i] && due[1] == 0);
        captive_native_due_keys(state, SDL_SCANCODE_COUNT, 100, 100, 100, 0, due);
        assert(due[0] == turns[i] && due[1] == SDLK_W);
        captive_native_due_keys(state, SDL_SCANCODE_COUNT, 99, 100, 99, 0, due);
        assert(due[0] == 0 && due[1] == SDLK_W);
        captive_native_due_keys(state, SDL_SCANCODE_COUNT, 99, 99, 100, 0, due);
        assert(due[0] == turns[i] && due[1] == 0);
        state[scan] = false;
    }
    state[forward_scan] = false;
    assert(captive_native_dungeon_key(SDLK_LEFT) == SDLK_KP_4);
    assert(captive_native_dungeon_key(SDLK_RIGHT) == SDLK_KP_6);
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        SDL_Keycode normalized = captive_native_dungeon_key(keys[i]);
        uint8_t original_action, normalized_action;
        assert(captive_native_dungeon_key(normalized) == normalized);
        assert(captive_replay_encode_key(keys[i], &original_action));
        assert(captive_replay_encode_key(normalized, &normalized_action));
        assert(original_action == normalized_action);
    }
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
    /* The arrow keys strafe in a native dungeon, while A/D turn. */
    const SDL_Keycode replay_keys[] = {
        SDLK_UP, SDLK_KP_8, SDLK_DOWN, SDLK_KP_2,
        SDLK_LEFT, SDLK_KP_4, SDLK_Q, SDLK_RIGHT, SDLK_KP_6, SDLK_E,
        SDLK_A, SDLK_KP_7, SDLK_D, SDLK_KP_9,
        SDLK_PERIOD, SDLK_KP_3, SDLK_COMMA, SDLK_KP_1
    };
    const uint8_t expected[] = {1, 1, 2, 2, 3, 3, 3, 4, 4, 4, 5, 21, 6, 22,
                                16, 19, 17, 20};
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); ++i) {
        uint8_t action = 0, roundtrip = 0;
        assert(captive_replay_encode_key(replay_keys[i], &action));
        assert(action == expected[i]);
        assert(captive_replay_encode_key(captive_replay_decode_key(action), &roundtrip));
        assert(roundtrip == action);
    }
    assert(captive_replay_decode_key(16) == SDLK_PERIOD);
    assert(captive_replay_decode_key(17) == SDLK_COMMA);
    assert(captive_replay_decode_key(19) == SDLK_KP_3);
    assert(captive_replay_decode_key(20) == SDLK_KP_1);
    assert(captive_replay_decode_key(21) == SDLK_KP_7);
    assert(captive_replay_decode_key(22) == SDLK_KP_9);
    assert(captive_replay_decode_key(255) == SDLK_UNKNOWN);
    assert(!captive_replay_encode_key(SDLK_F5, &(uint8_t){0}));
    for (int y = CAPTIVE_VIEWPORT_Y; y < CAPTIVE_VIEWPORT_Y + CAPTIVE_VIEWPORT_HEIGHT; ++y) {
        for (int x = CAPTIVE_VIEWPORT_X; x < CAPTIVE_VIEWPORT_X + CAPTIVE_VIEWPORT_WIDTH; ++x) {
            uint8_t action, param;
            int decoded_x, decoded_y;
            assert(captive_replay_encode_viewport(x, y, &action, &param));
            assert(captive_replay_decode_viewport(action, param, &decoded_x, &decoded_y));
            assert(decoded_x == x && decoded_y == y);
            assert(captive_replay_decode_key(action) == SDLK_UNKNOWN);
        }
    }
    assert(!captive_replay_encode_viewport(CAPTIVE_VIEWPORT_X - 1, CAPTIVE_VIEWPORT_Y,
                                       &(uint8_t){0}, &(uint8_t){0}));
    assert(!captive_replay_decode_viewport(0xBFu, 0xFFu, &(int){0}, &(int){0}));
    assert(!captive_replay_decode_viewport(1u, 0u, &(int){0}, &(int){0}));
    assert(captive_native_interaction_key(SDLK_F));
    assert(captive_native_interaction_key(SDLK_RETURN));
    assert(captive_native_interaction_key(SDLK_KP_ENTER));
    assert(!captive_native_interaction_key(SDLK_W));
    assert(!captive_native_interaction_key(SDLK_F5));
    assert(!captive_native_interaction_key(SDLK_SPACE));
    SDL_Quit();
    return 0;
}
