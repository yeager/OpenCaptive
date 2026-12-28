#include "captive_dungeon_schedule.h"

#include <string.h>

#define RECORD_START CAPTIVE_DUNGEON_RECORD_START

static unsigned word_at(const uint8_t *p) {
    return p[0] | ((unsigned)p[1] << 8u);
}

/* Check the complete record chain and the scan boundary before any mutation. */
static bool valid_chain(const CaptiveDungeonSchedule *s) {
    if (!s || !s->valid || s->size < 4u ||
        s->size > CAPTIVE_DUNGEON_RECORD_CAPACITY || s->cursor > s->size)
        return false;
    size_t at = 0u;
    bool boundary = s->cursor == 0u;
    while (s->size - at >= 4u) {
        if (at == s->cursor) boundary = true;
        unsigned length = word_at(s->records + at + 2u);
        if (length & 0x8000u)
            return boundary && at + 4u == s->size &&
                word_at(s->records + at) == 0x8882u && length == 0x8881u;
        if (length < 16u || (length & 7u) || length > s->size - at ||
            s->records[at] >= 64u || s->records[at + 1u] >= 32u)
            return false;
        for (size_t i = at + 8u; i < at + length; i += 8u)
            if (word_at(s->records + i + 6u)) return false;
        at += length;
    }
    return false;
}

bool captive_dungeon_schedule_init(CaptiveDungeonSchedule *s,
    const CaptiveGmWork *work, CaptiveSpawnClock clock) {
    if (!s) return false;
    memset(s, 0, sizeof(*s));
    CaptiveGmSpawnGroup groups[CAPTIVE_DUNGEON_RECORD_CAPACITY / 16u];
    size_t count;
    if (!work || !captive_gm_spawn_groups_decode(work, groups,
            sizeof(groups) / sizeof(groups[0]), &count)) return false;
    unsigned remaining = captive_gm_wget(work, 0x3FE2u);
    if (remaining > 0xFF8u) return false;
    s->size = 0xFF8u - remaining + 4u;
    if (s->size > sizeof(s->records)) return false;
    memcpy(s->records, work->b + RECORD_START, s->size);
    for (size_t i = 0u; i < count; ++i) {
        size_t at = (size_t)groups[i].record_offset - RECORD_START;
        for (size_t j = 0u; j < groups[i].instance_count; ++j) {
            size_t instance = at + 8u + j * 8u;
            s->initial_selectors[at / 8u + j] = (s->records[instance + 1u] & 0x1Fu) |
                (word_at(s->records + instance + 2u) ? 0x80u : 0u);
            s->initial_health[at / 8u + j] = (uint16_t)word_at(s->records + instance + 2u);
        }
    }
    s->clock = clock;
    s->valid = true;
    if (!valid_chain(s)) { memset(s, 0, sizeof(*s)); return false; }
    return true;
}

bool captive_dungeon_schedule_instance_species(const CaptiveDungeonSchedule *s,
    uint16_t offset, uint16_t instance, uint8_t *species) {
    CaptiveGmSpawnGroup group;
    uint8_t first;
    if (!species || !captive_dungeon_schedule_group_at(s, offset, &group, &first) ||
        instance >= group.instance_count) return false;
    *species = s->initial_selectors[((size_t)offset - RECORD_START) / 8u + instance] & 0x1fu;
    return true;
}

bool captive_dungeon_schedule_instance_stats(const CaptiveDungeonSchedule *s,
    uint16_t offset, uint16_t instance, uint8_t *species, uint16_t *hp) {
    CaptiveGmSpawnGroup group;
    uint8_t first;
    if (!species || !hp || !captive_dungeon_schedule_group_at(s, offset, &group, &first) ||
        instance >= group.instance_count) return false;
    size_t at = (size_t)offset - RECORD_START;
    *species = s->initial_selectors[at / 8u + instance] & 0x1fu;
    *hp = (uint16_t)word_at(s->records + at + 10u + (size_t)instance * 8u);
    return true;
}

bool captive_dungeon_schedule_initial_health(const CaptiveDungeonSchedule *s,
    uint16_t offset, uint16_t instance, uint16_t *health) {
    CaptiveGmSpawnGroup group;
    uint8_t species;
    if (!health || !captive_dungeon_schedule_group_at(s, offset, &group, &species) ||
        instance >= group.instance_count) return false;
    *health = s->initial_health[((size_t)offset - RECORD_START) / 8u + instance];
    return true;
}

bool captive_dungeon_schedule_find_unique_instance(const CaptiveDungeonSchedule *s,
    uint8_t x, uint8_t y, uint8_t species, uint16_t *offset, uint16_t *instance) {
    if (!offset || !instance || !valid_chain(s)) return false;
    bool found = false;
    uint16_t found_offset = 0u, found_instance = 0u;
    for (size_t at = 0u; at + 4u < s->size;) {
        unsigned length = word_at(s->records + at + 2u);
        if (length & 0x8000u) break;
        if (s->records[at] == x && s->records[at + 1u] == y) {
            for (unsigned i = 0u; i < length / 8u - 1u; ++i) {
                if ((s->initial_selectors[at / 8u + i] & 0x1fu) != species) continue;
                if (found) return false;
                found = true;
                found_offset = (uint16_t)(RECORD_START + at);
                found_instance = (uint16_t)i;
            }
        }
        at += length;
    }
    if (!found) return false;
    *offset = found_offset;
    *instance = found_instance;
    return true;
}

bool captive_dungeon_schedule_group_at(const CaptiveDungeonSchedule *s,
    uint16_t offset, CaptiveGmSpawnGroup *group, uint8_t *species) {
    if (!group || !species || !valid_chain(s) || offset < RECORD_START) return false;
    size_t wanted = (size_t)offset - RECORD_START;
    for (size_t at = 0u; at + 4u < s->size;) {
        unsigned length = word_at(s->records + at + 2u);
        if (at == wanted) {
            group->record_offset = offset;
            group->packed_position = (uint16_t)word_at(s->records + at);
            group->encoded_size = (uint16_t)length;
            group->instance_count = (uint16_t)(length / 8u - 1u);
            memcpy(group->header_bytes, s->records + at + 4u, 4u);
            *species = s->initial_selectors[at / 8u] & 0x1fu;
            return true;
        }
        if (length & 0x8000u) break;
        at += length;
    }
    return false;
}

bool captive_dungeon_schedule_retire_instance(CaptiveDungeonSchedule *s,
    uint16_t offset, uint16_t instance, uint16_t position) {
    CaptiveGmSpawnGroup group;
    uint8_t species;
    if (!s || s->scanning ||
        !captive_dungeon_schedule_group_at(s, offset, &group, &species) ||
        instance >= group.instance_count || group.packed_position != position) return false;
    size_t at = (size_t)offset - RECORD_START;
    size_t hp = at + 10u + (size_t)instance * 8u;
    if (!(s->initial_selectors[at / 8u + instance] & 0x80u) ||
        !word_at(s->records + hp)) return false;
    s->records[hp] = s->records[hp + 1u] = 0u;
    return true;
}

bool captive_dungeon_schedule_update_health(CaptiveDungeonSchedule *s,
    uint16_t offset, uint16_t instance, uint16_t position, uint16_t health) {
    CaptiveGmSpawnGroup group;
    uint8_t species;
    if (!health || !captive_dungeon_schedule_group_at(s, offset, &group, &species) ||
        instance >= group.instance_count || group.packed_position != position) return false;
    size_t at = (size_t)offset - RECORD_START;
    size_t hp = at + 10u + (size_t)instance * 8u;
    if (!(s->initial_selectors[at / 8u + instance] & 0x80u) ||
        health > word_at(s->records + hp)) return false;
    s->records[hp] = (uint8_t)health;
    s->records[hp + 1u] = (uint8_t)(health >> 8u);
    return true;
}

static bool instance_retired(const CaptiveDungeonSchedule *s, size_t at, size_t instance) {
    return (s->initial_selectors[at / 8u + instance] & 0x80u) &&
        word_at(s->records + at + 10u + instance * 8u) == 0u;
}

bool captive_dungeon_schedule_retired_instances(const CaptiveDungeonSchedule *s,
    uint16_t offset, uint8_t *retired, size_t capacity) {
    CaptiveGmSpawnGroup group;
    uint8_t species;
    if (!retired || !captive_dungeon_schedule_group_at(s, offset, &group, &species) ||
        group.instance_count > capacity) return false;
    size_t at = (size_t)offset - RECORD_START;
    for (size_t i = 0u; i < group.instance_count; ++i)
        retired[i] = instance_retired(s, at, i) ? 1u : 0u;
    return true;
}

static bool group_retired(const CaptiveDungeonSchedule *s, size_t at) {
    size_t count = word_at(s->records + at + 2u) / 8u - 1u;
    for (size_t i = 0u; i < count; ++i)
        if (!instance_retired(s, at, i)) return false;
    return true;
}

bool captive_dungeon_schedule_position_occupied(const CaptiveDungeonSchedule *s,
    uint16_t position) {
    /* An invalid chain cannot prove that a marker is safe to remove. */
    if (!valid_chain(s)) return true;
    for (size_t at = 0u; at + 4u < s->size;) {
        unsigned length = word_at(s->records + at + 2u);
        if (length & 0x8000u) break;
        if (word_at(s->records + at) == position && !group_retired(s, at))
            return true;
        at += length;
    }
    return false;
}

bool captive_dungeon_schedule_begin(CaptiveDungeonSchedule *s) {
    if (!valid_chain(s) || s->scanning) return false;
    captive_spawn_schedule_begin(&s->clock);
    s->cursor = 0u;
    s->scanning = true;
    return true;
}

CaptiveSpawnScheduleResult captive_dungeon_schedule_next(
    CaptiveDungeonSchedule *s, CaptiveGmSpawnGroup *group) {
    if (!group || !valid_chain(s) || !s->scanning) return CAPTIVE_SCHEDULE_INVALID;
    size_t due = 0u;
    CaptiveSpawnScheduleResult result;
    do {
        result = captive_spawn_schedule_next(s->records, s->size, &s->cursor, &due);
    } while (result == CAPTIVE_SCHEDULE_DUE && group_retired(s, due));
    if (result != CAPTIVE_SCHEDULE_DUE) {
        s->scanning = false;
        return result;
    }
    unsigned length = word_at(s->records + due + 2u);
    group->record_offset = (uint16_t)(RECORD_START + due);
    group->packed_position = (uint16_t)word_at(s->records + due);
    group->encoded_size = (uint16_t)length;
    group->instance_count = (uint16_t)(length / 8u - 1u);
    memcpy(group->header_bytes, s->records + due + 4u, 4u);
    return result;
}

bool captive_dungeon_schedule_restore_work(const CaptiveDungeonSchedule *s,
    CaptiveGmWork *work) {
    if (!work || !valid_chain(s)) return false;
    memcpy(work->b + RECORD_START, s->records, s->size);
    captive_gm_wset(work, 0x3FE2u, (uint16_t)(0xFFCu - s->size));
    return true;
}

bool captive_dungeon_schedule_capture_work(CaptiveDungeonSchedule *s,
    const CaptiveGmWork *work) {
    if (!work || !valid_chain(s) ||
        captive_gm_wget(work, 0x3FE2u) != 0xFFCu - s->size) return false;
    CaptiveDungeonSchedule candidate = *s;
    memcpy(candidate.records, work->b + RECORD_START, s->size);
    /* Dispatch may move groups, but must not change their encoded sizes. */
    for (size_t at = 0u; at + 4u < s->size;) {
        unsigned length = word_at(s->records + at + 2u);
        if (word_at(candidate.records + at + 2u) != length) return false;
        at += length;
    }
    if (!valid_chain(&candidate)) return false;
    *s = candidate;
    return true;
}

enum { SNAPSHOT_HEADER = 16, SNAPSHOT_VERSION = 1 };

static void put_word(uint8_t *p, unsigned value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8u);
}

size_t captive_dungeon_schedule_encode(const CaptiveDungeonSchedule *s,
    uint8_t *output, size_t capacity) {
    if (!valid_chain(s) || !output || capacity < SNAPSHOT_HEADER + s->size)
        return 0u;
    output[0] = SNAPSHOT_VERSION;
    output[1] = s->scanning ? 1u : 0u;
    put_word(output + 2u, (unsigned)s->size);
    put_word(output + 4u, (unsigned)s->cursor);
    put_word(output + 6u, s->clock.random_word);
    put_word(output + 8u, s->clock.rotated_word);
    put_word(output + 10u, s->clock.latched_word);
    put_word(output + 12u, s->clock.active_word);
    put_word(output + 14u, s->clock.mode_word);
    memcpy(output + SNAPSHOT_HEADER, s->records, s->size);
    return SNAPSHOT_HEADER + s->size;
}

bool captive_dungeon_schedule_decode(CaptiveDungeonSchedule *s,
    const uint8_t *input, size_t size, const CaptiveGmWork *generated) {
    if (!s || !input || size < SNAPSHOT_HEADER ||
        input[0] != SNAPSHOT_VERSION || input[1] > 1u) return false;
    CaptiveDungeonSchedule candidate;
    CaptiveSpawnClock clock = {
        (uint16_t)word_at(input + 6u), (uint16_t)word_at(input + 8u),
        (uint16_t)word_at(input + 10u), (uint16_t)word_at(input + 12u),
        (uint16_t)word_at(input + 14u)
    };
    if (!captive_dungeon_schedule_init(&candidate, generated, clock) ||
        word_at(input + 2u) != candidate.size ||
        size != SNAPSHOT_HEADER + candidate.size) return false;
    size_t cursor = word_at(input + 4u);
    /* Compare against the generated layout before accepting mutable bytes. */
    for (size_t at = 0u; at + 4u < candidate.size;) {
        unsigned length = word_at(candidate.records + at + 2u);
        if (word_at(input + SNAPSHOT_HEADER + at + 2u) != length) return false;
        at += length;
    }
    memcpy(candidate.records, input + SNAPSHOT_HEADER, candidate.size);
    candidate.cursor = cursor;
    candidate.scanning = input[1] != 0u;
    if (!valid_chain(&candidate)) return false;
    *s = candidate;
    return true;
}
