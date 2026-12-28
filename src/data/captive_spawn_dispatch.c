#include "captive_spawn_dispatch.h"

static uint8_t byte_distance(uint8_t a, uint8_t b) {
    uint8_t difference = (uint8_t)(a - b);
    return difference & 0x80u ? (uint8_t)(0u - difference) : difference;
}

static uint16_t rotate_right(uint16_t value, unsigned count) {
    return (uint16_t)((value >> count) | ((uint32_t)value << (16u - count)));
}

uint8_t captive_spawn_dispatch_scan_begin(uint8_t previous_state) {
    return (previous_state & 0x80u) ? 1u : 0u;
}

void captive_spawn_schedule_begin(CaptiveSpawnClock *clock) {
    if (!clock) return;
    clock->random_word = (uint16_t)((uint32_t)clock->random_word * 0x5E5u + 0x29u);
    clock->rotated_word = rotate_right(clock->random_word, 2u);
    if (clock->mode_word & 3u) clock->latched_word = clock->rotated_word;
    clock->active_word = clock->latched_word;
}

CaptiveSpawnScheduleResult captive_spawn_schedule_next(uint8_t *records,
    size_t size, size_t *cursor, size_t *due_offset) {
    if (!records || !cursor || !due_offset || *cursor > size)
        return CAPTIVE_SCHEDULE_INVALID;
    size_t at = *cursor;
    while (at <= size && size - at >= 4u) {
        uint16_t length = (uint16_t)(records[at + 2u] |
                                    ((uint16_t)records[at + 3u] << 8u));
        if (length & 0x8000u) {
            *cursor = at;
            return CAPTIVE_SCHEDULE_DONE;
        }
        if (length < 16u || (length & 7u) || length > size - at)
            return CAPTIVE_SCHEDULE_INVALID;
        bool due = records[at + 6u] > records[at + 7u];
        records[at + 6u] = due ? 0u : (uint8_t)(records[at + 6u] + 1u);
        size_t current = at;
        at += length;
        *cursor = at;
        if (due) {
            *due_offset = current;
            return CAPTIVE_SCHEDULE_DUE;
        }
    }
    return CAPTIVE_SCHEDULE_INVALID;
}

CaptiveSpawnRandomStep captive_spawn_random_step(uint16_t random_word,
    uint8_t group_flags, uint8_t direction) {
    uint16_t next = (uint16_t)((uint32_t)random_word * 0x5E5u + 0x29u);
    uint16_t rotated = rotate_right(next, 3u);
    if ((group_flags & 0x40u) || rotated <= 0xCCB0u) {
        if (group_flags & 0x10u) group_flags |= 8u;
    }
    rotated = rotate_right(rotated, 3u);
    uint16_t direction_word = (uint16_t)(direction + rotated);
    direction_word = (uint16_t)((direction_word & 0xFF00u) | (direction_word & 3u));
    return (CaptiveSpawnRandomStep){next, rotated, direction_word, group_flags,
                                   (rotated & 1u) != 0u};
}

CaptiveSpawnPositionResult captive_spawn_position_result(
    const CaptiveSpawnPositionInput *input) {
    CaptiveSpawnPositionResult result = {false, 0u, false};
    if (!input) return result;
    uint8_t flags = input->group_flags;
    uint8_t status = input->step_status;
    uint16_t kind = input->candidate_flags;
    result.group_flags = flags;
    if (input->cell & 0x80u) {
        if (input->player_x == input->target_x &&
            input->player_y == input->target_y &&
            input->candidate != 6u && input->candidate != 8u)
        {
            result.group_flags |= 0x10u;
            result.event_requested = true;
        }
        return result;
    }
    if ((input->group_header & 0x80u) && input->cell == 0x1Bu)
        return result;
    if (kind & 0x0200u) {
        result.accepted = status == (input->dungeon_mode == 3u ? 0xFEu : 1u);
        return result;
    }
    if (kind & 0x2000u) {
        if (status == 0xFBu || status == 0xFEu) {
            result.accepted = true;
            return result;
        }
    } else if (status == 0xFAu) {
        result.group_flags = (uint8_t)((flags & 0xFCu) |
            ((flags + ((input->cell & 1u) ? 1u : 3u)) & 3u));
        result.accepted = true;
        return result;
    }
    if (kind & 0x1000u) {
        result.group_flags |= 0x10u;
        result.event_requested = true;
        return result;
    }
    if (kind & 0x0100u) {
        uint8_t clear = input->dungeon_mode == 3u ? 1u : 0xFEu;
        if (status == clear) status = 0u;
    }
    if (status) return result;
    if (!(kind & 0x2000u) && (input->cell & 0xFEu) == 0x22u)
        result.group_flags |= 0x20u;
    result.accepted = true;
    return result;
}

bool captive_spawn_step_status_mode(uint8_t source, uint8_t target,
    uint8_t direction, uint16_t target_position, uint16_t dungeon_mode,
    const CaptiveStepRecords *records, uint8_t *status) {
    if (!status || direction >= 4u) return false;
    if (direction == 1u || direction == 2u) source = target;
    uint8_t cell = source & 0x7Fu, feature = target & 0x7Eu;
    uint8_t target_code = target & 0x7Fu;
    if (cell == (uint8_t)(0x38u + (direction & 1u)) || cell == 0x3Au) {
        *status = 0xFFu;
        return true;
    }
    if (feature == 0x20u || feature == 0x60u) {
        *status = 0u;
        return true;
    }
    if (target_code >= 0x40u && target_code <= 0x4Fu) {
        *status = 0xFCu;
        return true;
    }
    if (target_code >= 0x50u && target_code <= 0x5Fu) {
        if (!records || !records->valid) return false;
        *status = captive_step_record_blocks(target_code, target_position,
            records->code_50) ? 0xFCu : 0u;
        return true;
    }
    if (dungeon_mode != 3u) {
        if (feature == 0x1Eu) *status = 1u;
        else if (target_code == 0x1Bu) {
            if (!records || !records->valid) return false;
            *status = captive_step_record_blocks(target_code, target_position,
                records->code_1b) ? 0xFFu : 0u;
        } else *status = target_code > 0x1Bu ? 0u : 0xFFu;
        return true;
    }
    if (feature == 0x2Eu || feature == 0x2Au || feature == 0x2Cu) *status = 0xFFu;
    else if (feature == 0x26u) *status = 0xFEu;
    else if (feature == 0x1Eu) *status = 1u;
    else if (target_code == 0x30u) *status = 0xFBu;
    else if (feature == 0x1Cu) *status = 0xFDu;
    else if (feature == 0x3Cu) *status = 0xFAu;
    else if (target_code == 0x1Bu) {
        if (!records || !records->valid) return false;
        *status = captive_step_record_blocks(target_code, target_position,
            records->code_1b) ? 0xFFu : 0u;
    } else *status = target_code > 0x1Bu ? 0u : 0xFFu;
    return true;
}

bool captive_spawn_step_status(uint8_t source, uint8_t target,
    uint8_t direction, uint16_t target_position,
    const CaptiveStepRecords *records, uint8_t *status) {
    return captive_spawn_step_status_mode(source, target, direction,
        target_position, 3u, records, status);
}

bool captive_spawn_passage_probe_equal(uint8_t source, uint8_t target,
    uint8_t direction, uint16_t target_position, uint16_t dungeon_mode,
    const CaptiveStepRecords *records, bool *equal) {
    uint8_t status;
    if (!equal || !captive_spawn_step_status_mode(source, target, direction,
            target_position, dungeon_mode, records, &status)) return false;
    /* 69AD compares CH against FF/FD/FC, then BH against 24h.
     * On the ordinary return BH contains the target's even cell family. */
    *equal = status == 0xffu || status == 0xfdu || status == 0xfcu ||
             (target & 0x7eu) == 0x24u;
    return true;
}

CaptiveSpawnUpdate captive_spawn_update(uint16_t position, uint16_t target,
    uint8_t timer, uint8_t timer_source, uint8_t direction, uint16_t random_word,
    CaptiveSpawnPositionResult check) {
    CaptiveSpawnUpdate result = {position, check.group_flags, timer,
                                 CAPTIVE_SPAWN_EVENT};
    if (check.accepted) {
        result.position = target;
        result.action = CAPTIVE_SPAWN_MOVED;
    } else if (!check.event_requested) {
        if (!(result.flags & 0x40u)) result.flags &= (uint8_t)~8u;
        result.timer = timer_source >> 1u;
        result.flags = (uint8_t)((result.flags & 0xFCu) |
            ((direction + ((random_word & 0x40u) ? 1u : 3u)) & 3u));
        result.action = CAPTIVE_SPAWN_TURNED;
    }
    return result;
}

bool captive_spawn_check_position(uint8_t source, uint16_t target_position,
    uint16_t direction_word, const CaptiveStepRecords *records,
    const CaptiveSpawnPositionInput *input, CaptiveSpawnPositionResult *result) {
    if (!input || !result ||
        input->target_x != (uint8_t)target_position ||
        input->target_y != (uint8_t)(target_position >> 8u)) return false;
    CaptiveSpawnPositionInput state = *input;
    if (!captive_spawn_step_status_mode(source, state.cell, (uint8_t)(direction_word & 3u),
            target_position, state.dungeon_mode, records, &state.step_status)) return false;
    CaptiveSpawnPositionResult next = captive_spawn_position_result(&state);
    if (next.accepted)
        next.group_flags = (uint8_t)((next.group_flags & 0xFCu) | (direction_word & 3u));
    *result = next;
    return true;
}

CaptiveSpawnDispatchResult captive_spawn_dispatch_gate(
    const CaptiveSpawnDispatchInput *input) {
    CaptiveSpawnDispatchResult result = {CAPTIVE_SPAWN_SPECIAL, 0u, 0u, 0u};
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

CaptiveSpawnSpecial captive_spawn_special_begin(uint16_t position,
    uint8_t group_flags, uint8_t cell, uint8_t pending) {
    CaptiveSpawnSpecial result = {position, (uint8_t)(group_flags & ~0x20u),
                                  cell, CAPTIVE_SPECIAL_RETURN};
    if ((cell & 0x7Eu) == 0x22u) {
        result.cell = (uint8_t)(cell - 2u);
        result.action = CAPTIVE_SPECIAL_EFFECT_THEN_FINALIZE;
    } else if (pending) {
        result.action = CAPTIVE_SPECIAL_EFFECT_THEN_RECHECK;
    }
    return result;
}

CaptiveSpawnDirectionChange captive_spawn_direction_change(uint8_t flags,
    uint8_t target_direction, uint16_t random_word, uint8_t candidate_table_byte,
    uint8_t timer, uint8_t timer_source, uint8_t pending) {
    unsigned direction = flags & 3u;
    unsigned difference = (direction - target_direction) & 3u;
    CaptiveSpawnDirectionChange result = {flags, timer, false, false};
    if (!difference || (difference == 2u && pending)) {
        result.update = true;
        return result;
    }
    if (difference == 2u) {
        result.timer = timer_source >> 1u;
        direction += (random_word & 0x40u) ? 1u : 3u;
    } else if (random_word <= 0x7D0u && candidate_table_byte) {
        direction = target_direction;
        result.place = true;
    } else {
        direction += difference == 3u ? 1u : 3u;
    }
    result.flags = (uint8_t)((result.flags & 0xFCu) | (direction & 3u));
    return result;
}

CaptiveSpawnProximity captive_spawn_proximity_continue(
    CaptiveSpawnDispatchBoundary boundary, uint8_t flags, uint8_t x, uint8_t y,
    uint8_t player_x, uint8_t player_y, uint16_t dungeon_mode,
    uint8_t auxiliary, uint8_t dispatch_state) {
    CaptiveSpawnProximity result = {CAPTIVE_SPAWN_RANDOM, flags & 3u,
                                   dispatch_state, 0u, flags};
    if (boundary != CAPTIVE_SPAWN_DIAGONAL && boundary != CAPTIVE_SPAWN_RANGE)
        return result;
    if (boundary == CAPTIVE_SPAWN_DIAGONAL) {
        uint8_t dx = byte_distance(x, player_x), dy = byte_distance(y, player_y);
        if (dx <= 6u && dy <= 6u) {
            result.pending = 0xffu;
            uint8_t state = (dx == 1u || dy == 1u) ? 3u : 2u;
            if (result.dispatch_state < state) result.dispatch_state = state;
        }
    }
    if (dungeon_mode == 3u && !(flags & 0x40u)) {
        uint8_t direction = (auxiliary >> 3u) & 7u;
        if (direction <= 3u) {
            result.target_direction = direction;
            result.boundary = CAPTIVE_SPAWN_DIRECTION_MISMATCH;
        } else {
            result.flags &= (uint8_t)~8u;
        }
    }
    return result;
}
