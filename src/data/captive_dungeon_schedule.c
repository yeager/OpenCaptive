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
    for (size_t i = 0u; i < (s->size - 4u) / 8u; ++i)
        s->origin_blocks[i] = (uint16_t)i;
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
    uint8_t *selector = &s->initial_selectors[at / 8u + instance];
    if (!(*selector & 0x80u) ||
        (!word_at(s->records + hp) && !(*selector & 0x40u))) return false;
    *selector &= (uint8_t)~0x40u;
    s->records[hp] = s->records[hp + 1u] = 0u;
    return true;
}

bool captive_dungeon_schedule_remove_instance(CaptiveDungeonSchedule *s,
    uint16_t offset, uint16_t instance, uint16_t position, CaptiveGroupRemoval *removal) {
    CaptiveGmSpawnGroup group;
    uint8_t species;
    if (!removal || !captive_dungeon_schedule_group_at(s, offset, &group, &species) ||
        group.packed_position != position || instance >= group.instance_count) return false;
    size_t header = (size_t)offset - RECORD_START;
    size_t hp = header + 10u + (size_t)instance * 8u;
    if (!word_at(s->records + hp) &&
        !(s->initial_selectors[header / 8u + instance] & 0x40u)) return false;
    CaptiveDungeonSchedule candidate = *s;
    CaptiveGroupRemoval r;
    if (!captive_cappo_group_remove(candidate.records, &candidate.size, header, instance, &r))
        return false;
    size_t blocks = r.removed_bytes / 8u;
    size_t physical = r.removed_at / 8u;
    size_t logical = r.removed_header ? header / 8u : header / 8u + instance;
    size_t old_blocks = (s->size - 4u) / 8u;
    memmove(candidate.origin_blocks + physical, candidate.origin_blocks + physical + blocks,
            (old_blocks - physical - blocks) * sizeof(candidate.origin_blocks[0]));
    memmove(candidate.initial_selectors + logical, candidate.initial_selectors + logical + blocks,
            old_blocks - logical - blocks);
    memmove(candidate.initial_health + logical, candidate.initial_health + logical + blocks,
            (old_blocks - logical - blocks) * sizeof(candidate.initial_health[0]));
    if (candidate.cursor > r.removed_at) {
        size_t end = r.removed_at + r.removed_bytes;
        candidate.cursor = candidate.cursor >= end ? candidate.cursor - r.removed_bytes : r.removed_at;
    }
    candidate.compacted = true;
    if (!valid_chain(&candidate)) return false;
    *s = candidate;
    *removal = r;
    return true;
}

bool captive_dungeon_schedule_update_health(CaptiveDungeonSchedule *s,
    uint16_t offset, uint16_t instance, uint16_t position, uint16_t health) {
    CaptiveGmSpawnGroup group;
    uint8_t species;
    if (!captive_dungeon_schedule_group_at(s, offset, &group, &species) ||
        instance >= group.instance_count || group.packed_position != position) return false;
    size_t at = (size_t)offset - RECORD_START;
    size_t hp = at + 10u + (size_t)instance * 8u;
    uint8_t *selector = &s->initial_selectors[at / 8u + instance];
    if (!(*selector & 0x80u) ||
        (!word_at(s->records + hp) && !(*selector & 0x40u)) ||
        health > word_at(s->records + hp)) return false;
    if (!health) *selector |= 0x40u;
    s->records[hp] = (uint8_t)health;
    s->records[hp + 1u] = (uint8_t)(health >> 8u);
    return true;
}

static bool instance_retired(const CaptiveDungeonSchedule *s, size_t at, size_t instance) {
    return (s->initial_selectors[at / 8u + instance] & 0xc0u) == 0x80u &&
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

enum { SNAPSHOT_HEADER = 16, SNAPSHOT_VERSION = 1, SNAPSHOT_COMPACTED = 2,
       SNAPSHOT_COUNTER = 3, SNAPSHOT_LIVE_ZERO = 4 };

static void put_word(uint8_t *p, unsigned value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8u);
}

size_t captive_dungeon_schedule_encode(const CaptiveDungeonSchedule *s,
    uint8_t *output, size_t capacity) {
    if (!valid_chain(s) || !output) return 0u;
    size_t blocks = (s->size - 4u) / 8u;
    bool live_zero = false;
    for (size_t i = 0u; i < blocks; ++i)
        if (s->initial_selectors[i] & 0x40u) live_zero = true;
    bool indexed = s->compacted || live_zero;
    bool extended = indexed || s->death_count != 0u;
    size_t extra = indexed ? blocks * 2u + 4u
                           : extended ? 4u : 0u;
    if (capacity < SNAPSHOT_HEADER + s->size + extra)
        return 0u;
    output[0] = live_zero ? SNAPSHOT_LIVE_ZERO : s->compacted ? SNAPSHOT_COMPACTED :
                extended ? SNAPSHOT_COUNTER : SNAPSHOT_VERSION;
    output[1] = s->scanning ? 1u : 0u;
    put_word(output + 2u, (unsigned)s->size);
    put_word(output + 4u, (unsigned)s->cursor);
    put_word(output + 6u, s->clock.random_word);
    put_word(output + 8u, s->clock.rotated_word);
    put_word(output + 10u, s->clock.latched_word);
    put_word(output + 12u, s->clock.active_word);
    put_word(output + 14u, s->clock.mode_word);
    memcpy(output + SNAPSHOT_HEADER, s->records, s->size);
    if (extended) {
        if (indexed) for (size_t i = 0u; i < blocks; ++i)
            put_word(output + SNAPSHOT_HEADER + s->size + 2u * i,
                s->origin_blocks[i] | ((i && (s->initial_selectors[i - 1u] & 0x40u)) ? 0x8000u : 0u));
        size_t at = SNAPSHOT_HEADER + s->size + (indexed ? blocks * 2u : 0u);
        put_word(output + at, (uint16_t)s->death_count);
        put_word(output + at + 2u, (uint16_t)(s->death_count >> 16u));
    }
    return SNAPSHOT_HEADER + s->size + extra;
}

bool captive_dungeon_schedule_decode(CaptiveDungeonSchedule *s,
    const uint8_t *input, size_t size, const CaptiveGmWork *generated) {
    if (!s || !input || size < SNAPSHOT_HEADER ||
        (input[0] != SNAPSHOT_VERSION && input[0] != SNAPSHOT_COMPACTED &&
         input[0] != SNAPSHOT_COUNTER && input[0] != SNAPSHOT_LIVE_ZERO) ||
        input[1] > 1u) return false;
    CaptiveDungeonSchedule candidate;
    CaptiveSpawnClock clock = {
        (uint16_t)word_at(input + 6u), (uint16_t)word_at(input + 8u),
        (uint16_t)word_at(input + 10u), (uint16_t)word_at(input + 12u),
        (uint16_t)word_at(input + 14u)
    };
    if (!captive_dungeon_schedule_init(&candidate, generated, clock)) return false;
    size_t cursor = word_at(input + 4u);
    if (input[0] == SNAPSHOT_COMPACTED || input[0] == SNAPSHOT_LIVE_ZERO) {
        size_t used = word_at(input + 2u);
        if (used < 4u || used > candidate.size || (used - 4u) % 8u) return false;
        size_t base_size = SNAPSHOT_HEADER + used + ((used - 4u) / 8u) * 2u;
        size_t blocks = (used - 4u) / 8u;
        if (input[0] == SNAPSHOT_LIVE_ZERO) {
            if (size != base_size + 4u) return false;
        } else if (size != base_size && size != base_size + 4u) return false;
        CaptiveDungeonSchedule original = candidate;
        bool headers[CAPTIVE_DUNGEON_RECORD_CAPACITY / 8u] = {false};
        for (size_t at = 0u; at + 4u < original.size;) {
            headers[at / 8u] = true;
            at += word_at(original.records + at + 2u);
        }
        candidate.size = used;
        candidate.cursor = cursor;
        candidate.scanning = input[1] != 0u;
        candidate.compacted = true;
        if (size >= base_size + 4u)
            candidate.death_count = (uint32_t)word_at(input + base_size) |
                ((uint32_t)word_at(input + base_size + 2u) << 16u);
        memcpy(candidate.records, input + SNAPSHOT_HEADER, used);
        if (!valid_chain(&candidate)) return false;
        memset(candidate.initial_selectors, 0, sizeof(candidate.initial_selectors));
        memset(candidate.initial_health, 0, sizeof(candidate.initial_health));
        for (size_t i = 0u; i < blocks; ++i) {
            unsigned origin = word_at(input + SNAPSHOT_HEADER + used + 2u * i);
            if (input[0] == SNAPSHOT_LIVE_ZERO && !i && (origin & 0x8000u)) return false;
            if (input[0] == SNAPSHOT_LIVE_ZERO) origin &= 0x7fffu;
            if (origin >= (original.size - 4u) / 8u ||
                (i && origin <= candidate.origin_blocks[i - 1u])) return false;
            candidate.origin_blocks[i] = (uint16_t)origin;
        }
        for (size_t at = 0u; at + 4u < used;) {
            if (input[0] == SNAPSHOT_LIVE_ZERO &&
                (word_at(input + SNAPSHOT_HEADER + used + 2u * (at / 8u)) & 0x8000u))
                return false;
            unsigned origin = candidate.origin_blocks[at / 8u];
            if (!headers[origin]) return false;
            unsigned original_length = word_at(original.records + 8u * origin + 2u);
            unsigned length = word_at(candidate.records + at + 2u);
            for (unsigned j = 0u; j < length / 8u - 1u; ++j) {
                unsigned instance = candidate.origin_blocks[at / 8u + 1u + j];
                if (instance <= origin || instance >= origin + original_length / 8u)
                    return false;
                candidate.initial_selectors[at / 8u + j] = original.initial_selectors[instance - 1u];
                candidate.initial_health[at / 8u + j] = original.initial_health[instance - 1u];
                size_t index = at / 8u + j;
                if (input[0] == SNAPSHOT_LIVE_ZERO &&
                    (word_at(input + SNAPSHOT_HEADER + used + 2u * (index + 1u)) & 0x8000u)) {
                    if (!(candidate.initial_selectors[index] & 0x80u) ||
                        word_at(candidate.records + at + 10u + 8u * j)) return false;
                    candidate.initial_selectors[index] |= 0x40u;
                }
            }
            at += length;
        }
        *s = candidate;
        return true;
    }
    if (word_at(input + 2u) != candidate.size ||
        size != SNAPSHOT_HEADER + candidate.size + (input[0] == SNAPSHOT_COUNTER ? 4u : 0u))
        return false;
    if (input[0] == SNAPSHOT_COUNTER) {
        size_t at = SNAPSHOT_HEADER + candidate.size;
        candidate.death_count = (uint32_t)word_at(input + at) |
            ((uint32_t)word_at(input + at + 2u) << 16u);
    }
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
