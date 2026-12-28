#include "captive_gm_spawn_placement.h"

#include <string.h>

/* CAPPO's 2ABA redirects an out-of-map lookup to DS:1321. The
 * authenticated module has a zero byte there. Reject other images. */
static bool sentinel_cell(const uint8_t *module, size_t size, uint8_t *cell) {
    size_t at = 0x0E3Fu * 16u + 0x1321u;
    if (!module || !cell || at >= size || module[at] != 0u) return false;
    *cell = module[at];
    return true;
}

bool captive_gm_spawn_update_group(
    const uint8_t *module, size_t module_size, CaptiveGmWork *work,
    CaptiveGmSpawnGroup *group, uint8_t *map, size_t map_size,
    uint8_t player_x, uint8_t player_y, const CaptiveStepRecords *records,
    const CaptiveSpawnDispatchResult *dispatch, uint16_t random_word,
    CaptiveSpawnUpdate *update, uint16_t dungeon_mode) {
    static const int dx[4] = {0, -1, 0, 1};
    static const int dy[4] = {-1, 0, 1, 0};
    CaptiveGmSpawnInstance first;
    if (!module || !work || !group || !map || map_size < 2048u || !records ||
        !dispatch || dispatch->boundary != CAPTIVE_SPAWN_UPDATE || !update ||
        dispatch->direction >= 4u ||
        !captive_gm_spawn_instance_decode(work, group, 0u, &first)) return false;
    size_t offset = group->record_offset;
    if (captive_gm_wget(work, (uint16_t)offset) != group->packed_position ||
        captive_gm_wget(work, (uint16_t)(offset + 2u)) != group->encoded_size ||
        memcmp(work->b + offset + 4u, group->header_bytes, 4u) != 0) return false;
    int x = group->packed_position & 255u, y = group->packed_position >> 8u;
    int tx = x + dx[dispatch->direction], ty = y + dy[dispatch->direction];
    if (x >= 64 || y >= 32) return false;
    bool outside = tx < 0 || tx >= 64 || ty < 0 || ty >= 32;
    uint8_t target_cell;
    if (outside) {
        if (!sentinel_cell(module, module_size, &target_cell)) return false;
    } else target_cell = map[ty * 64 + tx];
    size_t table = 0x0E3Fu * 16u + 0xA227u + (size_t)first.candidate_index * 2u;
    if (table > module_size || module_size - table < 2u) return false;
    uint16_t target = (uint16_t)(((uint16_t)(uint8_t)ty << 8u) | (uint8_t)tx);
    uint8_t status;
    if (!captive_spawn_step_status_mode(map[y * 64 + x], target_cell,
            dispatch->direction, target, dungeon_mode, records, &status)) return false;
    CaptiveSpawnPositionInput input = {
        .cell = target_cell, .step_status = status,
        .group_header = group->header_bytes[0], .group_flags = group->header_bytes[1],
        .candidate = first.candidate_index, .player_x = player_x, .player_y = player_y,
        .target_x = (uint8_t)tx, .target_y = (uint8_t)ty,
        .candidate_flags = (uint16_t)(module[table] | (module[table + 1u] << 8u)),
        .dungeon_mode = dungeon_mode
    };
    CaptiveSpawnPositionResult check = captive_spawn_position_result(&input);
    CaptiveSpawnUpdate next = captive_spawn_update(group->packed_position, target,
        group->header_bytes[2], group->header_bytes[3], dispatch->direction, random_word, check);
    if (next.action == CAPTIVE_SPAWN_MOVED) {
        if (outside) return false;
        map[y * 64 + x] &= 0x7Fu;
        map[ty * 64 + tx] |= 0x80u;
        captive_gm_wset(work, (uint16_t)offset, next.position);
        group->packed_position = next.position;
    }
    work->b[offset + 5u] = group->header_bytes[1] = next.flags;
    work->b[offset + 6u] = group->header_bytes[2] = next.timer;
    *update = next;
    return true;
}

bool captive_gm_spawn_complete_position(
    const uint8_t *module, size_t module_size, CaptiveGmWork *work,
    CaptiveGmSpawnGroup *group, const uint8_t *map, size_t map_size,
    uint8_t player_x, uint8_t player_y, const CaptiveStepRecords *records,
    const CaptiveSpawnDispatchResult *dispatch, CaptiveSpawnPositionResult *result, uint16_t dungeon_mode) {
    static const int dx[4] = {0, -1, 0, 1};
    static const int dy[4] = {-1, 0, 1, 0};
    CaptiveGmSpawnInstance first;
    if (!module || !work || !group || !map || map_size < 2048u || !records ||
        !dispatch || dispatch->boundary != CAPTIVE_SPAWN_CHECK_POSITION || !result ||
        !captive_gm_spawn_instance_decode(work, group, 0u, &first)) return false;
    size_t offset = group->record_offset;
    if (captive_gm_wget(work, (uint16_t)offset) != group->packed_position ||
        captive_gm_wget(work, (uint16_t)(offset + 2u)) != group->encoded_size ||
        memcmp(work->b + offset + 4u, group->header_bytes, 4u) != 0) return false;
    int x = group->packed_position & 255u, y = group->packed_position >> 8u;
    unsigned direction = dispatch->check_direction_word & 3u;
    int tx = x + dx[direction], ty = y + dy[direction];
    if (x >= 64 || y >= 32) return false;
    uint8_t target_cell;
    if (tx < 0 || tx >= 64 || ty < 0 || ty >= 32) {
        if (!sentinel_cell(module, module_size, &target_cell)) return false;
    } else target_cell = map[ty * 64 + tx];
    size_t table = 0x0E3Fu * 16u + 0xA227u + (size_t)first.candidate_index * 2u;
    if (table > module_size || module_size - table < 2u) return false;
    CaptiveSpawnPositionInput input = {
        .cell = target_cell, .group_header = group->header_bytes[0],
        .group_flags = group->header_bytes[1], .candidate = first.candidate_index,
        .player_x = player_x, .player_y = player_y,
        .target_x = (uint8_t)tx, .target_y = (uint8_t)ty,
        .candidate_flags = (uint16_t)(module[table] | (module[table + 1u] << 8u)),
        .dungeon_mode = dungeon_mode
    };
    CaptiveSpawnPositionResult next;
    uint16_t target = (uint16_t)(((uint16_t)(uint8_t)ty << 8u) | (uint8_t)tx);
    if (!captive_spawn_check_position(map[y * 64 + x], target,
            dispatch->check_direction_word, records, &input, &next)) return false;
    work->b[offset + 5u] = group->header_bytes[1] = next.group_flags;
    *result = next;
    return true;
}

bool captive_gm_spawn_dispatch_group_live(
    const uint8_t *module, size_t module_size, CaptiveGmWork *work,
    CaptiveGmSpawnGroup *group, uint8_t player_x, uint8_t player_y,
    uint8_t source_high, uint16_t *random_word, uint16_t *selector_random,
    uint8_t *dispatch_state,
    CaptiveCappoPlacementSlots *slots, CaptiveCappoSpawnInstanceResult *instances,
    size_t capacity, CaptiveCappoPlacementWrites *writes,
    CaptiveSpawnDispatchResult *dispatch, uint16_t dungeon_mode, const uint8_t *retired) {
    const size_t table = 0x0E3Fu * 16u + 0xA2CFu;
    CaptiveGmSpawnInstance first;
    if (!module || !work || !group || !random_word || !selector_random || !dispatch_state ||
        !slots || !instances || !writes || !dispatch ||
        !captive_gm_spawn_instance_decode(work, group, 0u, &first) ||
        group->instance_count > 511u ||
        table > module_size || module_size - table <= first.candidate_index)
        return false;
    size_t offset = group->record_offset;
    if (captive_gm_wget(work, (uint16_t)offset) != group->packed_position ||
        captive_gm_wget(work, (uint16_t)(offset + 2u)) != group->encoded_size ||
        memcmp(work->b + offset + 4u, group->header_bytes, 4u) != 0)
        return false;
    uint8_t prepared[511u * 8u];
    size_t instance_bytes = (size_t)group->instance_count * 8u;
    memcpy(prepared, work->b + offset + 8u, instance_bytes);
    uint16_t selector_rng = *selector_random;
    if (!(group->header_bytes[1] & 0x20u) &&
        !captive_cappo_spawn_prepare_selectors(group->header_bytes[1], prepared,
            group->instance_count, &selector_rng)) return false;
    if (retired)
        for (size_t i = 0u; i < group->instance_count; ++i)
            if (retired[i]) prepared[i * 8u + 1u] = work->b[offset + 9u + i * 8u];
    CaptiveSpawnDispatchInput input = {
        group->packed_position, *random_word, player_x, player_y,
        group->header_bytes[1], first.candidate_index,
        module[table + first.candidate_index], *dispatch_state
    };
    CaptiveSpawnDispatchResult result = captive_spawn_dispatch_gate(&input);
    uint16_t rng = *random_word;
    uint8_t flags = group->header_bytes[1];
    uint8_t timer = group->header_bytes[2];
    uint8_t x = (uint8_t)group->packed_position;
    uint8_t y = (uint8_t)(group->packed_position >> 8u);
    uint8_t target = x != player_x ? (x > player_x ? 1u : 3u)
                                   : (y > player_y ? 0u : 2u);
    uint8_t pending = 0u;
    if (result.boundary == CAPTIVE_SPAWN_DIAGONAL ||
        result.boundary == CAPTIVE_SPAWN_RANGE) {
        uint8_t auxiliary = work->b[CAPTIVE_GM_SECOND_MAP + (size_t)y * 64u + x];
        CaptiveSpawnProximity proximity = captive_spawn_proximity_continue(
            result.boundary, flags, x, y, player_x, player_y, dungeon_mode,
            auxiliary, result.dispatch_state);
        result.boundary = proximity.boundary;
        result.dispatch_state = proximity.dispatch_state;
        flags = proximity.flags;
        pending = proximity.pending;
        target = proximity.target_direction;
    }
    if (result.boundary == CAPTIVE_SPAWN_DIRECTION_MISMATCH) {
        CaptiveSpawnDirectionChange change = captive_spawn_direction_change(
            flags, target, rng, module[table + first.candidate_index],
            group->header_bytes[2], group->header_bytes[3], pending);
        flags = change.flags;
        timer = change.timer;
        result.direction = flags & 3u;
        result.boundary = change.update ? CAPTIVE_SPAWN_UPDATE :
            change.place ? CAPTIVE_SPAWN_PLACE : CAPTIVE_SPAWN_DIRECTION_TURNED;
    }
    if (result.boundary == CAPTIVE_SPAWN_RANDOM) {
        CaptiveSpawnRandomStep step = captive_spawn_random_step(rng, flags, result.direction);
        rng = step.random_word;
        flags = step.group_flags;
        result.boundary = step.check_position ? CAPTIVE_SPAWN_CHECK_POSITION
                                              : CAPTIVE_SPAWN_UPDATE;
        result.check_direction_word = step.direction_word;
    }
    CaptiveCappoPlacementSlots next_slots = *slots;
    CaptiveCappoPlacementWrites next_writes = {0u, 0u};
    if (result.boundary == CAPTIVE_SPAWN_PLACE) {
        if (group->instance_count > capacity ||
            !captive_cappo_spawn_resolve_group_live(module, module_size,
                flags, prepared, retired, group->instance_count,
                result.direction, &rng, instances, capacity) ||
            !captive_cappo_placement_write_group(&next_slots, group->packed_position,
                source_high, instances, group->instance_count, &next_writes))
            return false;
        for (size_t i = 0; i < group->instance_count; ++i)
            prepared[i * 8u + 1u] |= instances[i].selector_flags;
    }
    memcpy(work->b + offset + 8u, prepared, instance_bytes);
    work->b[offset + 5u] = flags;
    group->header_bytes[1] = flags;
    work->b[offset + 6u] = group->header_bytes[2] = timer;
    *selector_random = selector_rng;
    *random_word = rng;
    *slots = next_slots;
    *writes = next_writes;
    *dispatch_state = result.dispatch_state;
    *dispatch = result;
    return true;
}

bool captive_gm_spawn_dispatch_group(
    const uint8_t *module, size_t module_size, CaptiveGmWork *work,
    CaptiveGmSpawnGroup *group, uint8_t player_x, uint8_t player_y,
    uint8_t source_high, uint16_t *random_word, uint16_t *selector_random,
    uint8_t *dispatch_state, CaptiveCappoPlacementSlots *slots,
    CaptiveCappoSpawnInstanceResult *instances, size_t capacity,
    CaptiveCappoPlacementWrites *writes, CaptiveSpawnDispatchResult *dispatch,
    uint16_t dungeon_mode) {
    return captive_gm_spawn_dispatch_group_live(module, module_size, work, group,
        player_x, player_y, source_high, random_word, selector_random, dispatch_state,
        slots, instances, capacity, writes, dispatch, dungeon_mode, NULL);
}

bool captive_gm_spawn_place_group(
    const uint8_t *module, size_t module_size, const CaptiveGmWork *work,
    const CaptiveGmSpawnGroup *group, uint8_t direction, uint16_t *random_word,
    uint8_t source_high, CaptiveCappoPlacementSlots *slots,
    CaptiveCappoSpawnInstanceResult *instances, size_t capacity,
    CaptiveCappoPlacementWrites *writes) {
    if (!module || !work || !group || !random_word || !slots || !writes ||
        !instances || !group->instance_count || group->instance_count > capacity ||
        slots->cursor >= sizeof(slots->slots) || (slots->cursor & 7u)) return false;
    CaptiveGmSpawnInstance first, last;
    if (!captive_gm_spawn_instance_decode(work, group, 0u, &first) ||
        !captive_gm_spawn_instance_decode(work, group,
            (uint16_t)(group->instance_count - 1u), &last)) return false;
    size_t offset = group->record_offset;
    if (captive_gm_wget(work, (uint16_t)offset) != group->packed_position ||
        captive_gm_wget(work, (uint16_t)(offset + 2u)) != group->encoded_size ||
        memcmp(work->b + offset + 4u, group->header_bytes, 4u) != 0) return false;
    uint16_t rng = *random_word;
    if (!captive_cappo_spawn_resolve_group(module, module_size, group->header_bytes[1],
            work->b + offset + 8u, group->instance_count, direction, &rng,
            instances, capacity)) return false;
    if (!captive_cappo_placement_write_group(slots, group->packed_position,
            source_high, instances, group->instance_count, writes)) return false;
    *random_word = rng;
    return true;
}

bool captive_gm_spawn_continue_motion(
    const uint8_t *module, size_t module_size, CaptiveGmWork *work,
    CaptiveGmSpawnGroup *group, uint8_t *map, size_t map_size,
    uint8_t player_x, uint8_t player_y, const CaptiveStepRecords *records,
    const CaptiveSpawnDispatchResult *dispatch, uint16_t random_word,
    CaptiveSpawnPositionResult *position, CaptiveSpawnUpdate *update, uint16_t dungeon_mode) {
    if (!work || !group || !dispatch || !position || !update ||
        (dispatch->boundary != CAPTIVE_SPAWN_CHECK_POSITION &&
         dispatch->boundary != CAPTIVE_SPAWN_UPDATE)) return false;
    CaptiveGmSpawnGroup original = *group;
    CaptiveSpawnDispatchResult continuation = *dispatch;
    CaptiveSpawnPositionResult check = {0};
    if (dispatch->boundary == CAPTIVE_SPAWN_CHECK_POSITION) {
        if (!captive_gm_spawn_complete_position(module, module_size, work, group,
                map, map_size, player_x, player_y, records, dispatch, &check, dungeon_mode))
            return false;
        continuation.boundary = CAPTIVE_SPAWN_UPDATE;
        if (check.accepted) continuation.direction = dispatch->check_direction_word & 3u;
    }
    if (!captive_gm_spawn_update_group(module, module_size, work, group, map,
            map_size, player_x, player_y, records, &continuation, random_word, update, dungeon_mode)) {
        if (dispatch->boundary == CAPTIVE_SPAWN_CHECK_POSITION) {
            work->b[original.record_offset + 5u] = original.header_bytes[1];
            *group = original;
        }
        return false;
    }
    *position = check;
    return true;
}
