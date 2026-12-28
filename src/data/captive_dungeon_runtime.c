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
    for (unsigned i = 0u; i < 4u; ++i) {
        r->passages[i].position = UINT16_MAX;
        r->passages[i].direction = r->passages[i].flags = UINT8_MAX;
    }
    /* GM copy descriptor 13 maps its 0x3592 buffer to CAPPO 0x7C2F. */
    uint16_t doors = captive_gm_wget(generated, 0x3590u);
    if ((size_t)doors + sizeof(r->door_links) > sizeof(generated->b)) return false;
    memcpy(r->door_links, generated->b + doors, sizeof(r->door_links));
    uint16_t links = captive_gm_wget(generated, 0x3592u);
    if ((size_t)links + sizeof(r->links) > sizeof(generated->b)) return false;
    memcpy(r->links, generated->b + links, sizeof(r->links));
    r->selector_random = selector_random;
    r->combat_random = clock.random_word;
    r->dispatch_state = dispatch_state;
    return true;
}

static uint16_t module_word(const uint8_t *module, size_t offset) {
    const uint8_t *p = module + 0x0E3Fu * 16u + offset;
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8u));
}

static uint16_t runtime_word(const uint8_t *p) {
    return (uint16_t)(p[0] | ((unsigned)p[1] << 8u));
}

bool captive_dungeon_runtime_cold_start(CaptiveDungeonRuntime *r,
    const CaptiveGmWork *generated, const uint8_t *module, size_t size) {
    if (!r || !module || size < 0x0E3Fu * 16u + 0x9310u) return false;
    CaptiveSpawnClock clock = {
        module_word(module, 0x9308u), module_word(module, 0x930au),
        module_word(module, 0x930eu), module_word(module, 0x930cu),
        module_word(module, 0x5e8cu)
    };
    CaptiveCappoPlacementSlots slots;
    if (!captive_cappo_placement_reset(&slots, module_word(module, 0x5ff5u)))
        return false;
    if (!captive_dungeon_runtime_init(r, generated, clock, &slots,
        module_word(module, 0x8d8bu), module[0x0E3Fu * 16u + 0x5d13u])) return false;
    r->special_counter = module_word(module, 0x92f4u);
    r->combat_random = module_word(module, 0x92f8u);
    r->effect_random = module_word(module, 0x5e91u);
    r->schedule.death_count = (uint32_t)module_word(module, 0x9316u) |
        ((uint32_t)module_word(module, 0x9318u) << 16u);
    r->group_feedback.head = module_word(module, 0x8dadu);
    r->group_feedback.count = module_word(module, 0x8dafu);
    if (r->group_feedback.count > 8u) return false;
    for (unsigned i = 0u; i < 8u; ++i) {
        r->group_feedback.entries[i].position = module_word(module, 0x8d8du + 4u * i);
        r->group_feedback.entries[i].damage = module_word(module, 0x8d8fu + 4u * i);
        r->group_feedback.entries[i].ordinal = r->group_feedback.entries[i].position;
        r->group_feedback.entries[i].position = UINT16_MAX;
    }
    r->return_context = module_word(module, 0x8d75u);
    r->return_result = module_word(module, 0x92f6u);
    r->route_aux = module_word(module, 0x92e2u);
    r->navigation_dirty = module[0x0E3Fu * 16u + 0x9297u];
    r->placement_gate = module[0x0E3Fu * 16u + 0x92c4u] != 0u;
    r->special_selector_mode = module_word(module, 0x9306u) != 0u;
    r->forced_component_disable = module[0x0E3Fu * 16u + 0x92aeu] != 0u;
    return true;
}

bool captive_dungeon_runtime_enter_level(CaptiveDungeonRuntime *r,
    const CaptiveGmWork *generated) {
    if (!r || !r->schedule.valid || r->schedule.scanning || r->event_pending)
        return false;
    CaptiveDungeonRuntime next;
    CaptiveCappoPlacementSlots slots;
    if (!captive_cappo_placement_reset(&slots, r->slots.cursor) ||
        !captive_dungeon_runtime_init(&next, generated, r->schedule.clock,
            &slots, r->selector_random, r->dispatch_state)) return false;
    next.special_counter = r->special_counter;
    next.special_selector_mode = r->special_selector_mode;
    next.forced_component_disable = r->forced_component_disable;
    next.combat_random = r->combat_random;
    next.effect_random = r->effect_random;
    next.schedule.death_count = r->schedule.death_count;
    next.group_feedback = r->group_feedback;
    next.return_context = r->return_context;
    next.return_result = r->return_result;
    /* CAPPO's setup retains DS:5E95 across GM execution. */
    next.return_position = r->return_position;
    next.route_aux = r->route_aux;
    next.navigation_dirty = r->navigation_dirty;
    next.tick_fraction = r->tick_fraction;
    *r = next;
    return true;
}

void captive_dungeon_runtime_reset_continuation(CaptiveDungeonRuntime *r) {
    if (!r || !r->placement_gate) return;
    /* CAPPO 556A clears the dungeon's pending state and selection.
     * The navigation caller uses a separate data segment. */
    r->navigation_dirty = 0u;
    r->special_counter = 0u;
    if (!r->route_aux) r->route_aux = UINT16_MAX;
}

bool captive_dungeon_runtime_begin(CaptiveDungeonRuntime *r) {
    if (!r || r->event_pending || !captive_dungeon_schedule_begin(&r->schedule))
        return false;
    r->dispatch_state = captive_spawn_dispatch_scan_begin(r->dispatch_state);
    return true;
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
    size_t capacity, CaptiveDungeonRuntimeStep *step, uint16_t dungeon_mode) {
    if (!r || r->event_pending || !module || !work || !map || map_size < 2048u || !records ||
        !instances || !step || player_x >= 64u || player_y >= 32u)
        return CAPTIVE_RUNTIME_INVALID;
    CaptiveDungeonRuntimeStep next = {0};
    CaptiveSpawnScheduleResult result = captive_dungeon_schedule_next(
        &r->schedule, &next.group);
    if (result == CAPTIVE_SCHEDULE_DONE) return CAPTIVE_RUNTIME_DONE;
    if (result == CAPTIVE_SCHEDULE_DUE) next.previous_position = next.group.packed_position;
    uint8_t retired[511u];
    if (result != CAPTIVE_SCHEDULE_DUE ||
        !captive_dungeon_schedule_retired_instances(&r->schedule, next.group.record_offset,
                                                     retired, sizeof(retired)) ||
        !captive_dungeon_schedule_restore_work(&r->schedule, work) ||
        !captive_gm_spawn_dispatch_group_live(module, module_size, work, &next.group,
            player_x, player_y, source_high, &r->schedule.clock.random_word,
            &r->selector_random, &r->dispatch_state, &r->slots, instances,
            capacity, &next.writes, &next.dispatch, dungeon_mode, retired))
        return CAPTIVE_RUNTIME_INVALID;
    /* CS:4FD1 writes the placement ring synchronously. The dispatch has
     * already committed those writes to r->slots; the next slot pass handles
     * their effects. A successful write alone needs no external handler. */
    bool event = false;
    if (next.dispatch.boundary == CAPTIVE_SPAWN_SPECIAL) {
        size_t at = (size_t)(next.group.packed_position >> 8u) * 64u +
                    (uint8_t)next.group.packed_position;
        if (at >= map_size) return CAPTIVE_RUNTIME_INVALID;
        /* 9463 clears the pending byte before entering the group. */
        next.special = captive_spawn_special_begin(next.group.packed_position,
            next.group.header_bytes[1], map[at], 0u);
        next.has_special = true;
        next.group.header_bytes[1] = next.special.group_flags;
        work->b[next.group.record_offset + 5u] = next.special.group_flags;
        /* The caller applies the proposed cell change with the effect. */
        event = next.special.action != CAPTIVE_SPECIAL_RETURN;
    }
    if (next.dispatch.boundary == CAPTIVE_SPAWN_PLACE) {
        for (size_t i = 0u; i < next.group.instance_count; ++i)
            if (instances[i].special_path) {
                /* CAPPO 9ADD returns directly after setting the return
                 * counter and dirty byte. The selector flag is already
                 * included in the resolved group record. */
                r->special_counter = 1u;
                r->navigation_dirty = 0xFFu;
            }
    }
    if (next.dispatch.boundary == CAPTIVE_SPAWN_CHECK_POSITION ||
        next.dispatch.boundary == CAPTIVE_SPAWN_UPDATE) {
        if (!captive_gm_spawn_continue_motion(module, module_size, work, &next.group,
                map, map_size, player_x, player_y, records, &next.dispatch,
                r->schedule.clock.random_word, &next.position, &next.motion, dungeon_mode))
            return CAPTIVE_RUNTIME_INVALID;
        next.has_motion = true;
        /* 962A jumps to the same 9666 group finalization as a move or turn. */
        event = false;
    }
    if (next.dispatch.boundary == CAPTIVE_SPAWN_PLACE ||
        next.dispatch.boundary == CAPTIVE_SPAWN_DIRECTION_TURNED ||
        next.has_motion) {
        uint8_t direction = next.dispatch.direction;
        if (next.has_motion && next.position.accepted)
            direction = (uint8_t)(next.dispatch.check_direction_word & 3u);
        uint8_t *record = work->b + next.group.record_offset;
        if (!captive_cappo_spawn_finish_group_live(module, module_size, record,
                next.group.encoded_size, direction, r->schedule.clock.random_word, retired))
            return CAPTIVE_RUNTIME_INVALID;
        memcpy(next.group.header_bytes, record + 4u, 4u);
    }
    if (!captive_dungeon_schedule_capture_work(&r->schedule, work))
        return CAPTIVE_RUNTIME_INVALID;
    *step = next;
    r->event_pending = event;
    return event ? CAPTIVE_RUNTIME_EVENT : CAPTIVE_RUNTIME_GROUP;
}

enum { RUNTIME_OLD_HEADER = 262, RUNTIME_V3_HEADER = 265,
       RUNTIME_V4_HEADER = 271, RUNTIME_V8_HEADER = 367,
       RUNTIME_V10_HEADER = 373, RUNTIME_V11_HEADER = 501,
       RUNTIME_V13_HEADER = 502, RUNTIME_V14_HEADER = 522,
       RUNTIME_V16_HEADER = 524, RUNTIME_V17_HEADER = 526,
       RUNTIME_HEADER = 578, RUNTIME_VERSION = 20 };

size_t captive_dungeon_runtime_encode(const CaptiveDungeonRuntime *r,
    uint8_t *output, size_t capacity) {
    if (!r || r->event_pending || !output || capacity < RUNTIME_HEADER ||
        (r->camera_preview && (r->return_clock.phase != 4u || r->camera_preview_direction > 3u)) ||
        r->return_clock.phase > 4u || r->tick_fraction >= 1000u || r->group_feedback.count > 8u ||
        r->landing_record_used > 3u || r->selected_panel > 9u ||
        (r->passage_command && r->passage_command != 0x1eu) ||
        (r->return_clock.phase && ((r->return_position & 255u) >= 64u ||
                                  (r->return_position >> 8u) >= 32u)) ||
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
    /* The ring cursor is below 256. Preserve the marker beneath the party
     * in the high byte without changing the snapshot size. */
    output[5] = (uint8_t)((r->party_marker_underlay ? 0x80u : 0u) |
        (r->map_carved ? 8u : 0u) |
        (r->placement_gate ? 16u : 0u) |
        ((unsigned)r->landing_record_used << 5u) |
        (r->camera_preview ? (1u | (r->camera_preview_direction << 1u)) : 0u));
    memcpy(output + 6u, r->slots.slots, sizeof(r->slots.slots));
    output[262] = (uint8_t)r->special_counter;
    output[263] = (uint8_t)(r->special_counter >> 8u);
    output[264] = r->navigation_dirty;
    /* Phase needs three bits. The remaining bits retain the tick fraction. */
    output[265] = (uint8_t)(r->return_clock.phase | ((r->tick_fraction & 31u) << 3u));
    output[266] = (uint8_t)(r->tick_fraction >> 5u);
    output[267] = (uint8_t)r->return_clock.countdown;
    output[268] = (uint8_t)(r->return_clock.countdown >> 8u);
    output[269] = (uint8_t)r->return_position;
    output[270] = (uint8_t)(r->return_position >> 8u);
    memcpy(output + RUNTIME_V4_HEADER, r->links, sizeof(r->links));
    output[367] = (uint8_t)r->return_context;
    output[368] = (uint8_t)(r->return_context >> 8u);
    output[369] = (uint8_t)r->return_result;
    output[370] = (uint8_t)(r->return_result >> 8u);
    output[371] = (uint8_t)r->route_aux;
    output[372] = (uint8_t)(r->route_aux >> 8u);
    memcpy(output + RUNTIME_V10_HEADER, r->door_links, sizeof(r->door_links));
    output[RUNTIME_V11_HEADER] = (uint8_t)(r->selected_panel |
        (r->passage_command ? 0x10u : 0u));
    for (unsigned i = 0u; i < 4u; ++i) {
        const CaptivePassageRecord *p = &r->passages[i];
        uint8_t *entry = output + RUNTIME_V13_HEADER + 5u * i;
        entry[0] = (uint8_t)p->position;
        entry[1] = (uint8_t)(p->position >> 8u);
        entry[2] = p->direction;
        entry[3] = p->flags;
        entry[4] = p->active;
    }
    output[522] = (uint8_t)r->combat_random;
    output[523] = (uint8_t)(r->combat_random >> 8u);
    output[524] = (uint8_t)r->effect_random;
    output[525] = (uint8_t)(r->effect_random >> 8u);
    output[526] = (uint8_t)r->group_feedback.head;
    output[527] = (uint8_t)(r->group_feedback.head >> 8u);
    output[528] = (uint8_t)r->group_feedback.count;
    output[529] = (r->special_selector_mode ? 1u : 0u) |
                  (r->forced_component_disable ? 2u : 0u);
    for (unsigned i = 0u; i < 8u; ++i) {
        const CaptiveGroupFeedbackEntry *e = &r->group_feedback.entries[i];
        uint8_t *p = output + 530u + 6u * i;
        p[0] = (uint8_t)e->position; p[1] = (uint8_t)(e->position >> 8u);
        p[2] = (uint8_t)e->damage; p[3] = (uint8_t)(e->damage >> 8u);
        p[4] = (uint8_t)e->ordinal; p[5] = (uint8_t)(e->ordinal >> 8u);
    }
    return RUNTIME_HEADER + schedule_size;
}

bool captive_dungeon_runtime_decode(CaptiveDungeonRuntime *r,
    const uint8_t *input, size_t size, const CaptiveGmWork *generated) {
    if (!r || !input || size < RUNTIME_OLD_HEADER ||
        (input[0] < 1u || input[0] > RUNTIME_VERSION))
        return false;
    size_t header = input[0] >= 18u ? RUNTIME_HEADER : input[0] >= 17u ? RUNTIME_V17_HEADER : input[0] >= 15u ? RUNTIME_V16_HEADER : input[0] >= 14u ? RUNTIME_V14_HEADER : input[0] >= 13u ? RUNTIME_V13_HEADER : input[0] >= 11u ? RUNTIME_V11_HEADER : input[0] >= 9u ? RUNTIME_V10_HEADER :
        input[0] >= 8u ? RUNTIME_V8_HEADER :
        input[0] >= 4u ? RUNTIME_V4_HEADER :
        input[0] == 3u ? RUNTIME_V3_HEADER : RUNTIME_OLD_HEADER;
    if (size < header || (input[0] == 1u && input[5]) ||
        (input[0] >= 2u && (input[5] & (input[0] >= 12u ? 0u : input[0] >= 10u ? 0x60u : input[0] >= 7u ? 0x70u :
                                      input[0] >= 5u ? 0x78u : 0x7Fu))) ||
        (input[0] >= 5u && !(input[5] & 1u) && (input[5] & 6u)))
        return false;
    unsigned cursor = input[4];
    if (cursor >= 256u || (cursor & 7u)) return false;
    CaptiveDungeonRuntime candidate = {0};
    if (input[0] >= 18u) {
        candidate.group_feedback.head = runtime_word(input + 526u);
        candidate.group_feedback.count = input[528u];
        if (input[0] < 19u ? input[529u] != 0u :
            input[529u] > (input[0] >= 20u ? 3u : 1u)) return false;
        candidate.special_selector_mode = input[0] >= 19u && (input[529u] & 1u);
        candidate.forced_component_disable = input[0] >= 20u && (input[529u] & 2u);
        if (candidate.group_feedback.count > 8u) return false;
        for (unsigned i = 0u; i < 8u; ++i) {
            const uint8_t *p = input + 530u + 6u * i;
            candidate.group_feedback.entries[i] = (CaptiveGroupFeedbackEntry){
                runtime_word(p), runtime_word(p + 2u), runtime_word(p + 4u)};
        }
    }
    if (input[0] >= 16u && (input[RUNTIME_V11_HEADER] & 0x10u))
        candidate.passage_command = 0x1eu;
    for (unsigned i = 0u; i < 4u; ++i) {
        CaptivePassageRecord *p = &candidate.passages[i];
        p->position = UINT16_MAX;
        p->direction = p->flags = UINT8_MAX;
        if (input[0] >= 14u) {
            const uint8_t *entry = input + RUNTIME_V13_HEADER + 5u * i;
            p->position = (uint16_t)(entry[0] | ((unsigned)entry[1] << 8u));
            p->direction = entry[2];
            p->flags = entry[3];
            p->active = entry[4];
        }
    }
    candidate.selected_panel = input[0] >= 13u ? (uint8_t)(input[RUNTIME_V11_HEADER] &
        (input[0] >= 16u ? 0xefu : 0xffu)) : 0u;
    if (candidate.selected_panel > 9u) return false;
    if (!captive_dungeon_schedule_decode(&candidate.schedule,
            input + header, size - header, generated)) return false;
    candidate.combat_random = input[0] >= 15u
        ? (uint16_t)(input[522] | ((unsigned)input[523] << 8u))
        : candidate.schedule.clock.random_word;
    candidate.effect_random = input[0] >= 17u
        ? (uint16_t)(input[524] | ((unsigned)input[525] << 8u)) : 0u;
    uint16_t links = captive_gm_wget(generated, 0x3592u);
    if ((size_t)links + sizeof(candidate.links) > sizeof(generated->b)) return false;
    memcpy(candidate.links, input[0] >= 8u ? input + RUNTIME_V4_HEADER :
           generated->b + links, sizeof(candidate.links));
    uint16_t doors = captive_gm_wget(generated, 0x3590u);
    if ((size_t)doors + sizeof(candidate.door_links) > sizeof(generated->b)) return false;
    memcpy(candidate.door_links, input[0] >= 11u ? input + RUNTIME_V10_HEADER :
           generated->b + doors, sizeof(candidate.door_links));
    candidate.dispatch_state = input[1];
    candidate.selector_random = (uint16_t)(input[2] | ((unsigned)input[3] << 8u));
    candidate.slots.cursor = (uint16_t)cursor;
    candidate.party_marker_underlay = input[0] >= 2u && (input[5] & 0x80u) != 0u;
    candidate.camera_preview = input[0] >= 5u && (input[5] & 1u) != 0u;
    candidate.map_carved = input[0] >= 7u && (input[5] & 8u) != 0u;
    candidate.placement_gate = input[0] >= 10u && (input[5] & 16u) != 0u;
    candidate.landing_record_used = input[0] >= 12u ? (uint8_t)((input[5] >> 5u) & 3u) : 0u;
    candidate.camera_preview_direction = (uint8_t)((input[5] >> 1u) & 3u);
    if (input[0] >= 9u) {
        candidate.return_context = (uint16_t)(input[367] | ((unsigned)input[368] << 8u));
        candidate.return_result = (uint16_t)(input[369] | ((unsigned)input[370] << 8u));
        candidate.route_aux = (uint16_t)(input[371] | ((unsigned)input[372] << 8u));
    }
    if (input[0] >= 3u) {
        candidate.special_counter = (uint16_t)(input[262] | ((uint16_t)input[263] << 8u));
        candidate.navigation_dirty = input[264];
    }
    if (input[0] >= 4u) {
        if (input[0] >= 6u) {
            candidate.return_clock.phase = input[265] & 7u;
            candidate.tick_fraction = (uint16_t)((input[265] >> 3u) | ((unsigned)input[266] << 5u));
            if (candidate.tick_fraction >= 1000u) return false;
        } else {
            candidate.return_clock.phase = (uint16_t)(input[265] | ((unsigned)input[266] << 8u));
        }
        candidate.return_clock.countdown = (uint16_t)(input[267] | ((unsigned)input[268] << 8u));
        candidate.return_position = (uint16_t)(input[269] | ((unsigned)input[270] << 8u));
        if (candidate.return_clock.phase > 4u ||
            (candidate.camera_preview && candidate.return_clock.phase != 4u) ||
            (candidate.return_clock.phase &&
            ((candidate.return_position & 255u) >= 64u || (candidate.return_position >> 8u) >= 32u)))
            return false;
    }
    /* Earlier snapshots only authenticated carved cells while the return
     * animation was active. Retain that permission after resuming it. */
    if (input[0] < 7u && candidate.return_clock.phase >= 2u &&
        candidate.return_clock.phase <= 4u)
        candidate.map_carved = true;
    memcpy(candidate.slots.slots, input + 6u, sizeof(candidate.slots.slots));
    *r = candidate;
    return true;
}
