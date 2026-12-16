#include "captive_spawn_dispatch.h"

static uint8_t byte_distance(uint8_t a, uint8_t b) {
    uint8_t difference = (uint8_t)(a - b);
    return difference & 0x80u ? (uint8_t)(0u - difference) : difference;
}

CaptiveSpawnDispatchResult captive_spawn_dispatch_gate(
    const CaptiveSpawnDispatchInput *input) {
    CaptiveSpawnDispatchResult result = {CAPTIVE_SPAWN_SPECIAL, 0u, 0u};
    if (!input) return result;
    result.dispatch_state = input->dispatch_state;
    if (input->group_flags & 0x20u) return result;
    result.direction = input->group_flags & 3u;
    result.boundary = CAPTIVE_SPAWN_RANDOM;
    if (!(input->group_flags & 8u)) return result;
    if (!result.dispatch_state) result.dispatch_state = 1u;
    if (input->candidate == 6u || input->candidate == 8u) return result;

    uint8_t x = (uint8_t)input->position;
    uint8_t y = (uint8_t)(input->position >> 8u);
    uint8_t dx = byte_distance(x, input->player_x);
    uint8_t dy = byte_distance(y, input->player_y);
    if (dx && dy) {
        result.boundary = CAPTIVE_SPAWN_DIAGONAL;
        return result;
    }
    if (!dx && !dy) return result;
    uint8_t distance = dx ? dx : dy;
    uint8_t direction = dx ? (x > input->player_x ? 1u : 3u)
                           : (y > input->player_y ? 0u : 2u);
    if (distance > 6u) {
        result.boundary = CAPTIVE_SPAWN_RANGE;
        return result;
    }
    if (result.direction != direction) {
        result.boundary = CAPTIVE_SPAWN_DIRECTION_MISMATCH;
        return result;
    }
    if ((distance > 1u && input->candidate_table_byte == 0u) ||
        (distance > 1u && input->random_word <= 0x31e0u)) {
        result.boundary = CAPTIVE_SPAWN_UPDATE;
        return result;
    }
    result.boundary = CAPTIVE_SPAWN_PLACE;
    result.dispatch_state = 3u;
    return result;
}
