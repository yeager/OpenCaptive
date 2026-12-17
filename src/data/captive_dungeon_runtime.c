#include "captive_dungeon_runtime.h"

#include <string.h>

bool captive_dungeon_runtime_init(CaptiveDungeonRuntime *r,
    const CaptiveGmWork *generated, CaptiveSpawnClock clock,
    const CaptiveCappoPlacementSlots *slots, uint16_t selector_random,
    uint8_t dispatch_state) {
    if (!r) return false;
    memset(r, 0, sizeof(*r));
    if (!slots || slots->cursor >= sizeof(slots->slots) || (slots->cursor & 7u) ||
        !captive_dungeon_schedule_init(&r->schedule, generated, clock)) return false;
    r->slots = *slots;
    r->selector_random = selector_random;
    r->dispatch_state = dispatch_state;
    return true;
}

bool captive_dungeon_runtime_begin(CaptiveDungeonRuntime *r) {
    return r && !r->event_pending && captive_dungeon_schedule_begin(&r->schedule);
}

bool captive_dungeon_runtime_acknowledge(CaptiveDungeonRuntime *r) {
    if (!r || !r->event_pending) return false;
    r->event_pending = false;
    return true;
}

CaptiveDungeonRuntimeResult captive_dungeon_runtime_next(
    CaptiveDungeonRuntime *r, const uint8_t *module, size_t module_size,
    CaptiveGmWork *work, uint8_t *map, size_t map_size,
    uint8_t player_x, uint8_t player_y, uint8_t source_high,
    const CaptiveStepRecords *records, CaptiveCappoSpawnInstanceResult *instances,
    size_t capacity, CaptiveDungeonRuntimeStep *step) {
    if (!r || r->event_pending || !module || !work || !map || map_size < 2048u || !records ||
        !instances || !step || player_x >= 64u || player_y >= 32u)
        return CAPTIVE_RUNTIME_INVALID;
    CaptiveDungeonRuntimeStep next = {0};
    CaptiveSpawnScheduleResult result = captive_dungeon_schedule_next(
        &r->schedule, &next.group);
    if (result == CAPTIVE_SCHEDULE_DONE) return CAPTIVE_RUNTIME_DONE;
    if (result != CAPTIVE_SCHEDULE_DUE ||
        !captive_dungeon_schedule_restore_work(&r->schedule, work) ||
        !captive_gm_spawn_dispatch_group(module, module_size, work, &next.group,
            player_x, player_y, source_high, &r->schedule.clock.random_word,
            &r->selector_random, &r->dispatch_state, &r->slots, instances,
            capacity, &next.writes, &next.dispatch))
        return CAPTIVE_RUNTIME_INVALID;
    bool event = next.dispatch.boundary == CAPTIVE_SPAWN_SPECIAL;
    if (next.dispatch.boundary == CAPTIVE_SPAWN_PLACE) {
        for (size_t i = 0u; i < next.group.instance_count; ++i)
            if (instances[i].special_path) event = true;
    }
    if (next.dispatch.boundary == CAPTIVE_SPAWN_CHECK_POSITION ||
        next.dispatch.boundary == CAPTIVE_SPAWN_UPDATE) {
        if (!captive_gm_spawn_continue_motion(module, module_size, work, &next.group,
                map, map_size, player_x, player_y, records, &next.dispatch,
                r->schedule.clock.random_word, &next.position, &next.motion))
            return CAPTIVE_RUNTIME_INVALID;
        next.has_motion = true;
        event = next.motion.action == CAPTIVE_SPAWN_EVENT;
    }
    if (!captive_dungeon_schedule_capture_work(&r->schedule, work))
        return CAPTIVE_RUNTIME_INVALID;
    *step = next;
    r->event_pending = event;
    return event ? CAPTIVE_RUNTIME_EVENT : CAPTIVE_RUNTIME_GROUP;
}

enum { RUNTIME_HEADER = 262, RUNTIME_VERSION = 1 };

size_t captive_dungeon_runtime_encode(const CaptiveDungeonRuntime *r,
    uint8_t *output, size_t capacity) {
    if (!r || r->event_pending || !output || capacity < RUNTIME_HEADER ||
        r->slots.cursor >= sizeof(r->slots.slots) || (r->slots.cursor & 7u))
        return 0u;
    size_t schedule_size = captive_dungeon_schedule_encode(&r->schedule,
        output + RUNTIME_HEADER, capacity - RUNTIME_HEADER);
    if (!schedule_size) return 0u;
    output[0] = RUNTIME_VERSION;
    output[1] = r->dispatch_state;
    output[2] = (uint8_t)r->selector_random;
    output[3] = (uint8_t)(r->selector_random >> 8u);
    output[4] = (uint8_t)r->slots.cursor;
    output[5] = (uint8_t)(r->slots.cursor >> 8u);
    memcpy(output + 6u, r->slots.slots, sizeof(r->slots.slots));
    return RUNTIME_HEADER + schedule_size;
}

bool captive_dungeon_runtime_decode(CaptiveDungeonRuntime *r,
    const uint8_t *input, size_t size, const CaptiveGmWork *generated) {
    if (!r || !input || size < RUNTIME_HEADER || input[0] != RUNTIME_VERSION)
        return false;
    unsigned cursor = input[4] | ((unsigned)input[5] << 8u);
    if (cursor >= 256u || (cursor & 7u)) return false;
    CaptiveDungeonRuntime candidate = {0};
    if (!captive_dungeon_schedule_decode(&candidate.schedule,
            input + RUNTIME_HEADER, size - RUNTIME_HEADER, generated)) return false;
    candidate.dispatch_state = input[1];
    candidate.selector_random = (uint16_t)(input[2] | ((unsigned)input[3] << 8u));
    candidate.slots.cursor = (uint16_t)cursor;
    memcpy(candidate.slots.slots, input + 6u, sizeof(candidate.slots.slots));
    *r = candidate;
    return true;
}
