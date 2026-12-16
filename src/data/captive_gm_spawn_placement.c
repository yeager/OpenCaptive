#include "captive_gm_spawn_placement.h"

#include <string.h>

bool captive_gm_spawn_dispatch_group(
    const uint8_t *module, size_t module_size, CaptiveGmWork *work,
    CaptiveGmSpawnGroup *group, uint8_t player_x, uint8_t player_y,
    uint8_t source_high, uint16_t *random_word, uint16_t *selector_random,
    uint8_t *dispatch_state,
    CaptiveCappoPlacementSlots *slots, CaptiveCappoSpawnInstanceResult *instances,
    size_t capacity, CaptiveCappoPlacementWrites *writes,
    CaptiveSpawnDispatchResult *dispatch) {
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
    CaptiveSpawnDispatchInput input = {
        group->packed_position, *random_word, player_x, player_y,
        group->header_bytes[1], first.candidate_index,
        module[table + first.candidate_index], *dispatch_state
    };
    CaptiveSpawnDispatchResult result = captive_spawn_dispatch_gate(&input);
    uint16_t rng = *random_word;
    uint8_t flags = group->header_bytes[1];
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
            !captive_cappo_spawn_resolve_group(module, module_size,
                group->header_bytes[1], prepared, group->instance_count,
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
    *selector_random = selector_rng;
    *random_word = rng;
    *slots = next_slots;
    *writes = next_writes;
    *dispatch_state = result.dispatch_state;
    *dispatch = result;
    return true;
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
