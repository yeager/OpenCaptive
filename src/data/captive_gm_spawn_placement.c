#include "captive_gm_spawn_placement.h"

#include <string.h>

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
