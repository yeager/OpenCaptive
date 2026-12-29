#include "captive_cappo_spawn_data.h"
#include "captive_spawn_dispatch.h"
#include "captive_dungeon_schedule.h"
#include "captive_combat_math.h"

#include <string.h>

bool captive_cappo_death_rewards(CaptiveDeathRewards *r, uint8_t state,
    uint8_t group_flags, uint8_t value, uint16_t depth) {
    if (!r) return false;
    if (state == 0x1fu && (group_flags & 0x10u)) r->return_result = 4u;
    uint16_t dx = (uint16_t)(value + 3u + (depth > 100u ? 100u : depth));
    ++r->kills;
    for (unsigned i = 0u; i < 4u; ++i) {
        CaptiveDeathPartySlot *slot = &r->party[i];
        if (slot->inactive == 0u) slot->xp += (uint32_t)slot->wisdom * dx * 12u;
    }
    return true;
}

bool captive_cappo_death_continuation(const uint8_t table[64],
    uint16_t length, uint8_t flags, uint8_t value, uint16_t depth,
    uint16_t effect_random, uint16_t selector_random, CaptiveDeathContinuation *out) {
    if (!table || !out || length < 16u || (length & 7u))
        return false;
    CaptiveDeathContinuation result = {0};
    result.remove_group = length == 16u;
    result.clear_group_flag = !result.remove_group && selector_random <= 0x10b8u;
    if (length <= 24u) {
        if (length == 16u && (flags & 0x80u)) {
            size_t at = 4u * (flags & 15u);
            result.redraw[result.redraw_count++] = (CaptiveDeathRedraw){
                (uint16_t)(table[at + 1u] | ((unsigned)table[at + 2u] << 8u)),
                table[at + 3u]};
        }
        /* 8ED2 adds in a word before the unsigned cap. 8EDF keeps
         * the low product word before shifting it right. */
        uint16_t level = (uint16_t)(depth + 8u);
        if (level > 27u) level = 27u;
        uint16_t dx = (uint16_t)(value + 3u + (depth > 100u ? 100u : depth));
        uint16_t factor = (uint16_t)((uint16_t)(level * dx) >> 1u);
        uint16_t high = (uint16_t)(((uint32_t)effect_random * factor) >> 16u);
        if (high) result.redraw[result.redraw_count++] = (CaptiveDeathRedraw){
            (uint16_t)((high << 8u) | 0x19u), (uint8_t)(high >> 8u)};
    }
    *out = result;
    return true;
}

bool captive_cappo_group_remove(uint8_t *groups, size_t *size, size_t header,
    unsigned instance, CaptiveGroupRemoval *removal) {
    if (!groups || !size || !removal || *size < 20u || *size > 0xffcu) return false;
    size_t at = 0u, length = 0u;
    bool found = false;
    while (at + 4u <= *size) {
        unsigned pos = groups[at] | ((unsigned)groups[at + 1u] << 8u);
        unsigned n = groups[at + 2u] | ((unsigned)groups[at + 3u] << 8u);
        if (n & 0x8000u) {
            if (pos != 0x8882u || n != 0x8881u || at + 4u != *size) return false;
            break;
        }
        if (n < 16u || (n & 7u) || n > *size - at) return false;
        if (at == header) { found = true; length = n; }
        at += n;
    }
    if (at + 4u != *size || !found || instance >= length / 8u - 1u) return false;
    bool whole = length == 16u;
    size_t start = whole ? header : header + 8u + (size_t)instance * 8u;
    size_t amount = whole ? 16u : 8u;
    if (!whole) {
        unsigned next = (unsigned)length - 8u;
        groups[header + 2u] = (uint8_t)next;
        groups[header + 3u] = (uint8_t)(next >> 8u);
    }
    memmove(groups + start, groups + start + amount, *size - start - amount);
    *size -= amount;
    *removal = (CaptiveGroupRemoval){start, amount, whole};
    return true;
}

bool captive_cappo_death_placement(const uint8_t *module, size_t size,
    uint8_t state, uint8_t selector, uint8_t scratch_source,
    CaptiveCappoSpawnPlacement *placement, uint8_t *source_high) {
    size_t at = 0x0e3fu * 16u + 0xa227u + 2u * state;
    if (!module || !placement || !source_high || at + 2u > size) return false;
    uint8_t descriptor = module[at];
    *placement = (CaptiveCappoSpawnPlacement){scratch_source,
        (uint8_t)((descriptor << 4u) | 15u), (uint8_t)(selector & 15u), 0x1401u};
    *source_high = (uint8_t)(1u | ((descriptor & 0x10u) ? 0x20u : 0u) |
        ((descriptor & 0x20u) ? 4u : 0u) | (descriptor & 0x40u));
    return true;
}

bool captive_cappo_death_removed_cell(const uint8_t *module, size_t size,
    uint8_t state, uint16_t depth, uint8_t *cell) {
    size_t descriptor = 0x0e3fu * 16u + 0xa227u + 2u * (state & 63u);
    if (!module || !cell || descriptor + 1u >= size) return false;
    uint8_t raw = *cell & 0x7fu;
    if ((module[descriptor + 1u] & 0x40u) && depth > 1u && (raw & 0x7eu) == 0x20u)
        raw |= 1u;
    *cell = raw;
    return true;
}

CaptiveGroupHitResult captive_cappo_group_hit(CaptiveGroupHitState *s,
    uint8_t resistance, uint16_t strength) {
    return captive_cappo_group_hit_mode(s, resistance, strength, false, false);
}

CaptiveGroupHitResult captive_cappo_group_hit_mode(CaptiveGroupHitState *s,
    uint8_t resistance, uint16_t strength, bool forced_damage, bool forced_hit) {
    if (!s) return CAPTIVE_GROUP_INVALID;
    /* CS:8DA1 advances 5E91 even when the subsequent comparison misses. */
    s->random = (uint16_t)((uint32_t)s->random * 0x5e5u + 0x29u);
    uint16_t rolled = forced_damage ? UINT16_MAX :
        (uint16_t)((uint32_t)s->random * strength >> 16u);
    if (!forced_damage && !forced_hit && rolled <= (strength >> 3u))
        return CAPTIVE_GROUP_MISS;
    if (s->state == 6u || s->state == 8u) ++s->state;
    /* 8DF2..8E07 subtracts the unsigned resistance product shifted by
     * eight, including the borrow into the high word. */
    uint32_t damage = forced_damage ? rolled :
        (uint32_t)rolled - (((uint32_t)resistance * rolled) >> 8u);
    if (!forced_damage) s->accumulated += damage;
    uint16_t low = (uint16_t)damage, high = (uint16_t)(damage >> 16u);
    uint16_t result = (uint16_t)(s->health - low);
    uint16_t result_high = (uint16_t)(0u - high - (s->health < low ? 1u : 0u));
    if (result_high & 0x8000u) return CAPTIVE_GROUP_DEATH;
    s->health = result;
    return CAPTIVE_GROUP_HIT;
}

bool captive_cappo_group_feedback_pop(CaptiveGroupFeedback *q, CaptiveGroupFeedbackEntry *entry) {
    if (!q || !entry || !q->count || q->count > 8u) return false;
    *entry = q->entries[q->head & 7u];
    ++q->head;
    --q->count;
    return true;
}

static void group_feedback_push(CaptiveGroupFeedback *q, uint16_t position, uint32_t damage,
                                uint16_t ordinal) {
    if (!q || !damage || q->count >= 8u) return;
    unsigned slot = (q->head + q->count) & 7u;
    q->entries[slot] = (CaptiveGroupFeedbackEntry){position,
        (uint16_t)(damage >> 16u ? UINT16_MAX : damage), ordinal};
    ++q->count;
}

bool captive_cappo_party_selection(const uint8_t *module, size_t size,
    uint16_t direction, const uint8_t slot_order[4], uint8_t selector,
    uint8_t inactive_mask, uint8_t slots[4], uint8_t *match_mask) {
    const size_t data = 0x0E3Fu * 16u;
    const size_t orders = data + 0x5E28u;
    const size_t pointers = data + 0x9C90u;
    if (!module || !slot_order || !slots || !match_mask || size < pointers + 32u)
        return false;
    uint8_t resolved[4] = {0}, seen = 0u, matches = 0u;
    for (unsigned i = 0u; i < 4u; ++i) {
        unsigned slot = slot_order[i] & 3u;
        if (seen & (1u << slot)) return false;
        seen |= (uint8_t)(1u << slot);
        resolved[slot] = module[orders + 4u * (direction & 3u) + i];
    }
    size_t pointer = pointers + 2u * (selector & 15u);
    unsigned offset = module[pointer] | ((unsigned)module[pointer + 1u] << 8u);
    if (offset > size - data - 1u) return false;
    unsigned count = module[data + offset];
    /* CS:93E9 decrements the byte before testing its sign. Values
     * 81h..FFh therefore perform one comparison, and 80h performs 129. */
    if (count > 128u) count = 0u;
    if (count + 1u > size - data - offset - 1u) return false;
    for (unsigned i = 0u; i < 4u; ++i) {
        if (inactive_mask & (1u << i)) continue;
        for (unsigned j = 0u; j <= count; ++j) {
            if (module[data + offset + 1u + j] == resolved[i]) {
                matches |= (uint8_t)(1u << i);
                break;
            }
        }
    }
    memcpy(slots, resolved, sizeof(resolved));
    *match_mask = matches;
    return true;
}

CaptivePlacementExpiry captive_cappo_placement_expire(uint8_t record[8]) {
    if (!record) return CAPTIVE_PLACEMENT_DEFERRED;
    /* CS:5048 skips slots with the sign bit in the first byte. CS:4C96
     * decrements byte 6, and 4E1D clears the position for entries above 66h.
     * The caller at 5054 then clears bit 7 of byte 3 for those entries.
     * Other paths call external effects and remain the caller's responsibility. */
    if (record[0] & 0x80u) return CAPTIVE_PLACEMENT_SKIPPED;
    /* CS:4DF3 clears the pending flag and toggles bit 7 for these three
     * redraw-only continuations. The caller handles the redraw. A timer
     * reaching zero follows the separate expiration path below. */
    if ((record[5] & 0x10u) && record[6] != 1u &&
        (record[2] == 0x60u || record[2] == 0x61u || record[2] == 0x6Cu)) {
        --record[6];
        record[5] = (uint8_t)((record[5] & 0xEFu) ^ 0x80u);
        if (record[2] > 0x66u) record[3] &= 0x7Fu;
        return CAPTIVE_PLACEMENT_UPDATED;
    }
    /* These non-expiring paths return at CS:4CD0 without external calls.
     * The caller still clears bit 7 of byte 3 for these source values. */
    if (!(record[5] & 0x10u) && record[6] != 1u &&
        (record[2] == 0x6Fu || record[2] == 0x71u ||
         (record[2] == 0x6Au && record[4] != 0u))) {
        --record[6];
        record[3] &= 0x7Fu;
        return CAPTIVE_PLACEMENT_UPDATED;
    }
    if (record[6] != 1u || record[2] <= 0x66u)
        return CAPTIVE_PLACEMENT_DEFERRED;
    record[6] = 0u;
    record[0] = record[1] = 0xC0u;
    record[3] &= 0x7Fu;
    return CAPTIVE_PLACEMENT_EXPIRED;
}

static CaptivePlacementExpiry placement_deferred(CaptivePlacementDeferredReason *reason,
                                                  CaptivePlacementDeferredReason cause) {
    if (reason) *reason = cause;
    return CAPTIVE_PLACEMENT_DEFERRED;
}

/* These 71B1 branches reach 7237 without the passage, coordinate or
 * special-cell effects. 7237/74A5 only draw these cells. The native
 * renderer reads the live map, so no DOS drawing queue is required. */
static bool placement_expiry_draw_only(uint8_t cell) {
    unsigned code = cell & 0x7fu;
    return (code >= 0x14u && code <= 0x17u) ||
        (code >= 0x1cu && code <= 0x1du) ||
        (code >= 0x2au && code <= 0x2fu) || code == 0x33u ||
        (code >= 0x38u && code <= 0x5fu) ||
        (code >= 0x62u && code <= 0x7fu);
}

/* 7237/74A5 clear bit zero for these families. The 1Eh and 26h
 * source-dependent 92D8 changes feed CAPPO's drawing queue and animation
 * state, which the native renderer replaces with live map rendering. */
static bool placement_expiry_clear_cell_bit(uint8_t cell) {
    unsigned family = cell & 0x7eu;
    return family == 0x1eu || family == 0x20u || family == 0x24u ||
        family == 0x26u || family == 0x28u || family == 0x34u ||
        family == 0x36u || family == 0x60u;
}

bool captive_cappo_redraw_clear_cell(uint8_t *cell) {
    if (!cell || !placement_expiry_clear_cell_bit(*cell)) return false;
    *cell &= 0xfeu;
    return true;
}

static bool placement_cell_no_redraw(uint8_t cell, uint16_t dungeon_mode,
    uint16_t position, const CaptiveStepRecords *records) {
    cell &= 0x7fu;
    if (cell <= 0x13u || (cell >= 0x18u && cell <= 0x1au)) return true;
    if (dungeon_mode == 3u && (cell == 0x2cu || cell == 0x2eu)) return true;
    if (cell != 0x1bu || !records || !records->valid) return false;
    for (unsigned i = 0u; i < 4u; ++i)
        if (records->code_1b[i].position == position) return false;
    return true;
}

/* CS:8933 returns a negative result when the position differs from the party
 * or when no active party record matches the selector. Unknown positions
 * remain unresolved. */
static bool placement_unmatched_party(const uint8_t *module, size_t size,
    const CaptivePlacementParty *party, uint16_t position, uint8_t selector) {
    if (!party || party->position == UINT16_MAX) return false;
    if (party->position != position) return true;
    unsigned first = party->facing < 4u ? party->facing : 0u;
    unsigned limit = party->facing < 4u ? party->facing + 1u : 4u;
    for (unsigned direction = first; direction < limit; ++direction) {
        uint8_t slots[4], matches;
        if (!captive_cappo_party_selection(module, size, direction, party->order,
                selector, party->inactive_mask, slots, &matches) || matches) return false;
    }
    return true;
}

static CaptivePlacementExpiry placement_expire_on_map(uint8_t record[8],
    const uint8_t *module, size_t module_size, uint8_t *map, size_t map_size,
    uint16_t dungeon_mode, CaptiveStepRecords *records, const CaptivePlacementParty *party,
    CaptivePlacementDeferredReason *reason) {
    if (reason) *reason = CAPTIVE_PLACEMENT_REASON_NONE;
    CaptivePlacementExpiry result = captive_cappo_placement_expire(record);
    /* CS:4E1D retires an expiring slot after 71A6. For ordinary
     * low-code cells 71B1 returns without a redraw or map change. */
    if (result == CAPTIVE_PLACEMENT_DEFERRED && record && module && map &&
        map_size >= 2048u && record[6] == 1u && record[2] <= 0x66u &&
        record[0] < 64u && record[1] < 32u &&
        module_size > 0x0E3Fu * 16u + 0x9C3Eu + (record[5] & 15u)) {
        uint8_t cell = map[(size_t)record[1] * 64u + record[0]];
        uint16_t position = (uint16_t)(((unsigned)record[1] << 8u) | record[0]);
        /* A matching 1Bh record sends 71A6 to the 7237 drawing queue.
         * For 1Bh, neither 7237 nor 74A5 changes the map or step records.
         * The native renderer draws the live map directly. This shortcut
         * applies only to expiration, where 7169 is not called. */
        bool draw_only = placement_expiry_draw_only(cell) ||
            ((cell & 0x7fu) == 0x1bu && records && records->valid);
        bool clear_bit = placement_expiry_clear_cell_bit(cell);
        if (placement_cell_no_redraw(cell, dungeon_mode, position, records) || draw_only || clear_bit) {
            if (clear_bit)
                (void)captive_cappo_redraw_clear_cell(&map[(size_t)record[1] * 64u + record[0]]);
            record[6] = 0u;
            record[0] = record[1] = 0xc0u;
            return CAPTIVE_PLACEMENT_EXPIRED;
        }
    }
    if (result != CAPTIVE_PLACEMENT_DEFERRED || !record || !module || !map ||
        (record[5] & 0x10u) || record[6] == 1u)
    {
        if (reason && result == CAPTIVE_PLACEMENT_DEFERRED)
            *reason = !record || !module || !map ? CAPTIVE_PLACEMENT_REASON_RECORD :
                record[6] == 1u ? CAPTIVE_PLACEMENT_REASON_EXPIRATION_EFFECT :
                (record[5] & 0x10u) ? CAPTIVE_PLACEMENT_REASON_PENDING_REDRAW :
                CAPTIVE_PLACEMENT_REASON_POSITION_EFFECT;
        return result;
    }

    /* CS:4CD1 selects a byte from the data table. Only resolve branches
     * whose map and record effects can be applied here. */
    size_t table = 0x0E3Fu * 16u + 0x9C0Cu;
    unsigned flags = record[5];
    size_t index = 9u * (flags >> 6u) + (flags & 15u);
    if (table > module_size || index >= module_size - table ||
        record[0] >= 64u || record[1] >= 32u || map_size < 2048u)
    {
        if (reason) *reason = CAPTIVE_PLACEMENT_REASON_TABLE;
        return CAPTIVE_PLACEMENT_DEFERRED;
    }
    uint8_t selection = module[table + index];
    if (selection & 0x80u) {
        /* CS:4D03 follows the selected direction. Resolve only the plain
         * destination case of 6284, where no additional handler is called. */
        unsigned direction = flags >> 6u;
        static const int dx[4] = {0, -1, 0, 1};
        static const int dy[4] = {-1, 0, 1, 0};
        int x = (int)record[0] + dx[direction];
        int y = (int)record[1] + dy[direction];
        if (x < 0 || x >= 64 || y < 0 || y >= 32)
            return placement_deferred(reason, CAPTIVE_PLACEMENT_REASON_BOUNDARY);
        uint8_t destination = map[(size_t)y * 64u + (unsigned)x];
        /* 4D86 calls 985C for other cells. At the outer placement pass,
         * 929B is clear, so 985C returns without a map effect unless the
         * cell is 22h/23h. Those cells bypass 985C at 4D86. The guard is set
         * only inside 98E3 and cleared before that routine returns. */
        if ((record[2] == 0x70u || record[2] == 0x72u) && (destination & 0x80u) &&
            !(record[3] & 0x80u))
            return placement_deferred(reason, CAPTIVE_PLACEMENT_REASON_DESTINATION_MARKER);
        /* A marked destination reaches 4E76 after the position update.
         * For these records its sign-bit branch returns without an effect.
         * Other marked records still require the external continuation. */
        uint16_t destination_position = (uint16_t)(((unsigned)y << 8u) | (unsigned)x);
        if ((destination & 0x80u) &&
            (record[2] <= 0x66u || !(record[3] & 0x80u)) &&
            !placement_unmatched_party(module, module_size, party,
                                       destination_position, selection & 15u))
            return placement_deferred(reason, CAPTIVE_PLACEMENT_REASON_DESTINATION_MARKER);
        uint8_t status;
        uint16_t position = (uint16_t)(((unsigned)y << 8u) | (unsigned)x);
        if (!captive_spawn_step_status_mode(
                map[(size_t)record[1] * 64u + record[0]], destination, (uint8_t)direction,
                position, dungeon_mode, records, &status))
            return placement_deferred(reason, CAPTIVE_PLACEMENT_REASON_MAP_EFFECT);
        /* 4D1E calls a separate effect when the low bits are zero. */
        /* 4D18 bypasses the flag continuation for source 72h. */
        bool flagged_move = status == 0xFCu && record[2] != 0x72u;
        /* 4D3F redraws and reverses direction for these cell codes. */
        bool reverse_move = flagged_move &&
            ((destination & 0x7Fu) == 0x40u || (destination & 0x7Fu) == 0x48u ||
             (destination & 0x7Fu) == 0x50u || (destination & 0x7Fu) == 0x58u);
        if (status == 0xFFu ||
            (flagged_move && (destination & 7u) == 0u && !reverse_move))
            return placement_deferred(reason, CAPTIVE_PLACEMENT_REASON_MAP_EFFECT);
        if (flagged_move && ((destination & 7u) == 7u || reverse_move)) {
            /* 74E4 checks the 50h position bank before marking a new cell.
             * An already marked cell needs no further change here. */
            if (!records || !records->valid)
                return placement_deferred(reason, CAPTIVE_PLACEMENT_REASON_STEP_RECORD);
            if (!(destination & 0x10u)) {
                bool found = false;
                int available = -1;
                for (unsigned i = 0u; i < 4u; ++i) {
                    uint16_t at = records->code_50[i].position;
                    if (at == position) found = true;
                    if ((at & 0x8000u) && available < 0) available = (int)i;
                }
                if (!found && available >= 0) {
                    records->code_50[available] = (CaptiveStepRecord){position, 0u,
                        (uint8_t)((destination & 15u) | 0x10u)};
                    map[(size_t)y * 64u + (unsigned)x] |= 0x10u;
                }
            }
        }
        record[0] = (uint8_t)x;
        record[1] = (uint8_t)y;
        record[5] = (uint8_t)((flags & 0xE0u) | (selection & 15u));
        if (reverse_move) record[5] ^= 0x80u;
        else if (flagged_move) record[5] |= 0x10u;
        if (status == 0xFAu) {
            unsigned turn = (destination & 1u) ? 0x40u : 0xC0u;
            record[5] = (uint8_t)((record[5] & 0x3Fu) | ((record[5] + turn) & 0xC0u));
        }
    } else {
        if (map[(size_t)record[1] * 64u + record[0]] & 0x80u) {
            /* 4E76 returns for flagged records above 66h. At index FE,
             * 4EC4 clears the map marker before 4EA3 returns for 6Dh/6Eh. */
            unsigned index_low = ((unsigned)record[1] * 64u + record[0]) & 255u;
            uint16_t position = (uint16_t)(((unsigned)record[1] << 8u) | record[0]);
            bool unmatched_party = (record[2] <= 0x66u || !(record[3] & 0x80u)) &&
                placement_unmatched_party(module, module_size, party, position, selection & 15u);
            /* A matching position alone is insufficient. 8933 also
             * checks the active party against the selector. */
            if (record[2] == 0x70u && !(record[3] & 0x80u) &&
                !unmatched_party &&
                (!party || party->position == UINT16_MAX || party->position == position))
                return placement_deferred(reason, CAPTIVE_PLACEMENT_REASON_POSITION_EFFECT);
            if ((!unmatched_party && (record[2] <= 0x66u || !(record[3] & 0x80u))) ||
                (!unmatched_party && index_low == 0xFEu &&
                 record[2] != 0x6Du && record[2] != 0x6Eu))
                return placement_deferred(reason, CAPTIVE_PLACEMENT_REASON_SOURCE_MARKER);
            if (!unmatched_party && index_low == 0xFEu)
                map[(size_t)record[1] * 64u + record[0]] &= 0x7Fu;
        }
        record[5] = (uint8_t)((flags & 0xE0u) | selection);
    }
    record[6] = (uint8_t)(record[6] - 1u);
    if (record[2] > 0x66u) record[3] &= 0x7Fu;
    return CAPTIVE_PLACEMENT_UPDATED;
}

CaptivePlacementExpiry captive_cappo_placement_expire_on_map(uint8_t record[8],
    const uint8_t *module, size_t module_size, uint8_t *map, size_t map_size,
    uint16_t dungeon_mode, CaptiveStepRecords *records) {
    return placement_expire_on_map(record, module, module_size, map, map_size,
                                   dungeon_mode, records, NULL, NULL);
}

const char *captive_cappo_placement_reason_name(CaptivePlacementDeferredReason reason) {
    switch (reason) {
    case CAPTIVE_PLACEMENT_REASON_NONE: return "none";
    case CAPTIVE_PLACEMENT_REASON_RECORD: return "record";
    case CAPTIVE_PLACEMENT_REASON_TABLE: return "table or map bounds";
    case CAPTIVE_PLACEMENT_REASON_BOUNDARY: return "movement boundary";
    case CAPTIVE_PLACEMENT_REASON_DESTINATION_MARKER: return "destination marker";
    case CAPTIVE_PLACEMENT_REASON_SOURCE_MARKER: return "source marker";
    case CAPTIVE_PLACEMENT_REASON_MAP_EFFECT: return "map effect";
    case CAPTIVE_PLACEMENT_REASON_STEP_RECORD: return "step record";
    case CAPTIVE_PLACEMENT_REASON_EXPIRATION_EFFECT: return "expiration effect";
    case CAPTIVE_PLACEMENT_REASON_PENDING_REDRAW: return "pending redraw";
    case CAPTIVE_PLACEMENT_REASON_POSITION_EFFECT: return "position effect";
    }
    return "unknown";
}

/* 501A appends a two-tick placement using the CAPPO data at A15E. */
static void placement_append_redraw(CaptiveCappoPlacementSlots *slots,
    const uint8_t *record, const uint8_t *module, size_t scratch) {
    for (unsigned i = 0u; i < 32u; ++i) {
        slots->cursor = (uint16_t)((slots->cursor + 8u) & 0xFFu);
        uint8_t *next = slots->slots + slots->cursor;
        if (!(next[1] & 0x80u)) continue;
        next[0] = record[0];
        next[1] = record[1];
        next[2] = module[scratch + 1u];
        next[3] = module[scratch + 2u];
        next[4] = module[scratch + 3u];
        next[5] = record[5];
        next[6] = 2u;
        next[7] = 0u;
        break;
    }
}

/* 4DF3/501A append a two-tick placement using the CAPPO data at A15E.
 * The rendering call at 4E54 has no map or slot effects. */
static bool placement_pending_redraw(CaptiveCappoPlacementSlots *slots,
    size_t offset, const uint8_t *module, size_t module_size,
    uint8_t *map, uint16_t dungeon_mode, const CaptiveStepRecords *records) {
    const size_t scratch = 0x0E3Fu * 16u + 0xA15Eu;
    if (!slots || !module || scratch + 4u > module_size ||
        slots->cursor >= sizeof(slots->slots) || (slots->cursor & 7u))
        return false;
    uint8_t *record = slots->slots + offset;
    if ((record[0] & 0x80u) || !(record[5] & 0x10u) || record[6] == 1u ||
        record[2] == 0x60u || record[2] == 0x61u || record[2] == 0x6Cu)
        return false;
    if (record[2] <= 0x66u) {
        if (!map || record[0] >= 64u || record[1] >= 32u) return false;
        size_t at = (size_t)record[1] * 64u + record[0];
        uint16_t position = (uint16_t)(((unsigned)record[1] << 8u) | record[0]);
        uint8_t cell = map[at];
        /* 4DF3 appends the placement, then falls through 4E1D to
         * 71A6 for low sources. Resolve the same redraw families as expiry. */
        bool clear_bit = placement_expiry_clear_cell_bit(cell);
        if (!placement_cell_no_redraw(cell, dungeon_mode, position, records) &&
            !placement_expiry_draw_only(cell) && !clear_bit &&
            !((cell & 0x7fu) == 0x1bu && records && records->valid)) return false;
        if (clear_bit) map[at] &= 0xfeu;
    }
    --record[6];
    record[5] &= 0xEFu;
    placement_append_redraw(slots, record, module, scratch);
    /* 4DF3 falls through 4E1D after the append. */
    record[0] = record[1] = 0xC0u;
    if (record[2] > 0x66u) record[3] &= 0x7Fu;
    return true;
}

/* At offset FEh, 4EC4 clears the marker. 4EA3 returns immediately
 * for 6Dh/6Eh and appends a placement for the other high records. */
static bool placement_marked_origin_fe(CaptiveCappoPlacementSlots *slots,
    size_t offset, const uint8_t *module, size_t size, uint8_t *map) {
    const size_t table = 0x0E3Fu * 16u + 0x9C0Cu;
    const size_t scratch = 0x0E3Fu * 16u + 0xA15Eu;
    uint8_t *record = slots->slots + offset;
    if (!module || size <= scratch + 3u || slots->cursor >= 256u ||
        (slots->cursor & 7u) || record[0] >= 64u || record[1] >= 32u ||
        record[2] <= 0x66u || record[2] == 0x6Fu || record[2] == 0x71u ||
        (record[2] == 0x6Au && record[4] != 0u) ||
        !(record[3] & 0x80u) ||
        (record[5] & 0x10u) || record[6] == 1u) return false;
    unsigned position = (unsigned)record[1] * 64u + record[0];
    if ((position & 255u) != 0xFEu || !(map[position] & 0x80u)) return false;
    unsigned flags = record[5];
    unsigned index = 9u * (flags >> 6u) + (flags & 15u);
    if (table + index >= size || (module[table + index] & 0x80u)) return false;
    --record[6];
    record[5] = (uint8_t)((flags & 0xE0u) | module[table + index]);
    map[position] &= 0x7Fu;
    if (record[2] == 0x6Du || record[2] == 0x6Eu) {
        record[3] &= 0x7Fu;
        return true;
    }
    record[6] = 1u;
    placement_append_redraw(slots, record, module, scratch);
    /* 4EB9 tail-calls 501A, leaving this slot for the next expiration. */
    record[3] &= 0x7Fu;
    return true;
}

/* A rejected directional step reaches 4DA1 before the position is changed.
 * Outside its 19h/1Bh cases, high records take the 4DEE continuation.
 * The 6Ch record toggles its redraw flag; other high records append and retire. */
static bool placement_blocked_step(CaptiveCappoPlacementSlots *slots,
    size_t offset, const uint8_t *module, size_t size, const uint8_t *map,
    uint16_t mode, CaptiveStepRecords *records) {
    const size_t table = 0x0E3Fu * 16u + 0x9C0Cu;
    const size_t scratch = 0x0E3Fu * 16u + 0xA15Eu;
    uint8_t *record = slots->slots + offset;
    if (!module || size <= scratch + 3u || slots->cursor >= 256u ||
        (slots->cursor & 7u) || record[0] >= 64u || record[1] >= 32u ||
        record[2] > 0x72u || record[2] == 0x6Fu ||
        record[2] == 0x71u || (record[2] == 0x6Au && record[4] != 0u) ||
        (record[5] & 0x10u) || record[6] == 1u)
        return false;
    unsigned flags = record[5], direction = flags >> 6u;
    unsigned index = 9u * direction + (flags & 15u);
    if (table + index >= size || !(module[table + index] & 0x80u)) return false;
    static const int dx[4] = {0, -1, 0, 1}, dy[4] = {-1, 0, 1, 0};
    int x = record[0] + dx[direction], y = record[1] + dy[direction];
    bool outside = x < 0 || x >= 64 || y < 0 || y >= 32;
    /* 2ABA returns the zero status for an out-of-map step and points DI
     * at the dummy byte. 4DA1 takes the ordinary blocked continuation
     * when that byte is zero. Leave modified dummy cells unresolved. */
    const size_t dummy = 0x0E3Fu * 16u + 0x1321u;
    if (outside && (dummy >= size || module[dummy] != 0u)) return false;
    uint8_t target = outside ? 0u : map[y * 64 + x];
    uint8_t status;
    if (!captive_spawn_step_status_mode(map[record[1] * 64u + record[0]], target,
            (uint8_t)direction, (uint16_t)(((unsigned)(uint8_t)y << 8u) | (uint8_t)x),
            mode, records, &status) ||
        status != 0xFFu) return false;
    if (record[2] <= 0x66u) {
        uint16_t position = (uint16_t)(((unsigned)record[1] << 8u) | record[0]);
        bool selected = (flags & 0x20u) && ((flags & 15u) == 4u ||
            (size > 0x0E3Fu * 16u + 0x9C3Au + direction &&
             (flags & 15u) == module[0x0E3Fu * 16u + 0x9C3Au + direction]));
        if (!(target == 0x19u && selected) && record[2] != 0x60u && record[2] != 0x61u &&
            !placement_cell_no_redraw(map[record[1] * 64u + record[0]], mode,
                                      position, records)) return false;
    }
    if (target == 0x19u || target == 0x1Bu) {
        /* 4DA1 checks bit 5 and the selector before its special cell path. */
        bool selected = (flags & 0x20u) && ((flags & 15u) == 4u ||
            (size > 0x0E3Fu * 16u + 0x9C3Au + direction &&
             (flags & 15u) == module[0x0E3Fu * 16u + 0x9C3Au + direction]));
        if (selected) {
            if (target == 0x1Bu) {
                if (!records || !records->valid) return false;
                /* 2321 leaves SI on the first free 1Bh bank entry in reverse
                 * order. 4DE2 clears that entry's position before restoring
                 * the placement pointer for the redraw continuation. */
                uint16_t position = (uint16_t)(((flags & 15u) == 4u ? y :
                                                (int)direction) << 8u | x);
                bool found = false;
                int free_entry = -1;
                for (unsigned i = 0u; i < 4u; ++i) {
                    uint16_t at = records->code_1b[i].position;
                    if (at == position) found = true;
                    if ((at & 0x8000u) && free_entry < 0) free_entry = (int)i;
                }
                if (!found && free_entry >= 0) records->code_1b[free_entry].position = 0u;
            } else {
            /* The 19h branch resumes at 4D69. The direction-table comparison
             * leaves the direction in BL unless selector 4 bypasses it.
             * Records 70h/72h also visit the redraw continuation, which
             * leaves an unmarked 19h destination unchanged. */
                record[0] = (uint8_t)x;
                record[1] = (flags & 15u) == 4u ? (uint8_t)y : (uint8_t)direction;
                record[5] = (uint8_t)((flags & 0xE0u) | (module[table + index] & 15u));
                --record[6];
                if (record[2] > 0x66u) record[3] &= 0x7Fu;
                return true;
            }
        }
    }
    --record[6];
    record[5] &= 0xEFu;
    if (record[2] == 0x6Cu || record[2] == 0x60u || record[2] == 0x61u) {
        record[5] ^= 0x80u;
        if (record[2] > 0x66u) record[3] &= 0x7Fu;
        return true;
    }
    placement_append_redraw(slots, record, module, scratch);
    record[0] = record[1] = 0xC0u;
    if (record[2] > 0x66u) record[3] &= 0x7Fu;
    return true;
}

/* A matched party at a marked position can take the 4E76 continuation.
 * It schedules the A15Eh placement and leaves the original slot at one tick.
 * The standalone record API cannot append a slot, so the pass handles it. */
static bool placement_matched_party_effect(CaptiveCappoPlacementSlots *slots, size_t offset,
    const uint8_t *module, size_t size, const CaptivePlacementParty *party,
    const CaptivePlacementPassages *passages) {
    const size_t table = 0x0E3Fu * 16u + 0x9C0Cu;
    const size_t scratch = 0x0E3Fu * 16u + 0xA15Eu;
    if (!slots || !module || !party || scratch + 4u > size || offset + 8u > sizeof(slots->slots) ||
        slots->cursor >= 256u || (slots->cursor & 7u)) return false;
    uint8_t *record = slots->slots + offset;
    unsigned flags = record[5], index = 9u * (flags >> 6u) + (flags & 15u);
    if (table + index >= size || (module[table + index] & 0x80u)) return false;
    unsigned first = party->facing < 4u ? party->facing : 0u;
    unsigned limit = party->facing < 4u ? party->facing + 1u : 4u;
    bool matched = false;
    for (unsigned facing = first; facing < limit; ++facing) {
        uint8_t order[4], matches;
        if (!captive_cappo_party_selection(module, size, facing, party->order,
                module[table + index] & 15u, party->inactive_mask, order, &matches)) return false;
        matched |= matches != 0u;
    }
    if (!matched) return false;
    /* 8933 processes matching active droids before 4EA3 schedules the
     * redraw. Slot-only callers can omit the live damage handler. */
    /* 4C96 decrements the timer before 8933 reads the word at +6. */
    uint16_t damage_word = (uint16_t)((uint8_t)(record[6] - 1u) |
                                      ((unsigned)record[7] << 8u));
    if (passages && passages->party_hit &&
        !passages->party_hit(passages->party_hit_context, module[table + index] & 15u,
                             damage_word, record[2], record[3], passages->death_rewards)) return false;
    record[5] = (uint8_t)((flags & 0xE0u) | module[table + index]);
    /* 4EA3 returns directly for 6Dh/6Eh after the initial countdown. */
    if (record[2] == 0x6du || record[2] == 0x6eu) {
        --record[6];
        record[3] &= 0x7Fu;
        return true;
    }
    record[6] = 1u;
    placement_append_redraw(slots, record, module, scratch);
    record[3] &= 0x7Fu;
    return true;
}

static bool placement_open_passage(CaptiveCappoPlacementSlots *slots, size_t offset,
    uint16_t position, bool retire, const uint8_t *module, size_t size, uint8_t map[2048],
    const CaptivePlacementParty *party, CaptivePlacementPassages *passages);

/* Resolve 8D92 hits. The caller stages the complete pass. */
static bool placement_group_apply(const uint8_t *module, size_t size,
    CaptivePlacementPassages *p, size_t header, unsigned length, uint8_t selector) {
    const size_t data = 0x0e3fu * 16u;
    if (!p->dispatch_state) return false;
    if (!p->opening_depth) {
        p->removed_member = false;
        p->passage_opened = false;
    }
    size_t pointer = data + 0x9c90u + 2u * (selector & 15u);
    if (!module || size < pointer + 2u) return false;
    unsigned list = module[pointer] | ((unsigned)module[pointer + 1u] << 8u);
    if (list >= size - data) return false;
    unsigned count = module[data + list];
    if (count > 128u) count = 0u;
    if (count + 1u > size - data - list - 1u) return false;
    bool selected[511] = {false};
    unsigned matches = 0u, instances = length / 8u - 1u;
    if (instances > 511u) return false;
    for (unsigned i = 0u; i < instances; ++i) {
        uint8_t candidate = p->groups[header + 9u + 8u * i] & 15u;
        for (unsigned j = 0u; j <= count; ++j)
            if (module[data + list + 1u + j] == candidate) {
                selected[i] = true;
                ++matches;
                break;
            }
    }
    uint8_t flags = p->groups[header + 5u] | 0x14u;
    p->last_group_ordinal = (uint16_t)(matches - 1u);
    if (matches) {
        p->last_group_selector = selector;
        if (!p->selector_random || !p->effect_random || !p->feedback || matches >= 256u ||
            (!p->special_5354 && !p->special_selector_mode &&
             (module[data + 0x9306u] || module[data + 0x9307u]))) return false;
        uint16_t selector_rng = *p->selector_random, effect_rng = *p->effect_random;
        uint32_t accumulated = 0u;
        unsigned depth = p->depth > 15u ? 15u : p->depth;
        unsigned strength = (p->special_5354 ? 25u * 16u :
            (depth * 16u + 14u) * (0x81u | p->random_high)) / matches;
        strength |= 1u;
        /* 8A72 advances 8D8B once per group. Its MUL leaves DX live
         * across 93D9; the sign of the incremented DL gates 8D92. */
        uint32_t product = (uint32_t)selector_rng * 0x5e5u;
        uint16_t dx = (uint16_t)(product >> 16u);
        selector_rng = (uint16_t)(product + 0x29u);
        if (p->special_5354 || (p->special_selector_mode && *p->special_selector_mode)) {
            if (selector_rng <= 0x3830u) flags &= (uint8_t)~8u;
        } else if (selector_rng <= 0x58f0u && (flags & 0x10u)) flags |= 8u;
        p->groups[header + 5u] = flags;
        for (unsigned i = 0u; i < instances; ++i) {
            if (!selected[i]) continue;
            dx = (uint16_t)((dx & 0xff00u) | ((dx + 1u) & 255u));
            if (dx & 0x80u) continue;
            uint8_t *instance = p->groups + header + 8u + 8u * i;
            CaptiveGroupHitState hit = {
                .state = instance[0],
                .health = (uint16_t)(instance[2] | ((unsigned)instance[3] << 8u)),
                .random = effect_rng, .accumulated = accumulated
            };
            /* 8DC9 bypasses the accuracy threshold when 9315 is 1.
             * 8933 copies the selector into that byte before group lookup. */
            CaptiveGroupHitResult result = captive_cappo_group_hit_mode(
                &hit, instance[4], (uint16_t)strength, p->forced_damage,
                selector == 1u);
            if (result == CAPTIVE_GROUP_DEATH) {
                /* Removing an enclosing or earlier instance would invalidate
                 * saved 8AA1/8F03 pointers. Keep that case deferred. */
                if (p->opening_depth && (header < p->protected_header ||
                    (header == p->protected_header && i <= p->protected_instance))) return false;
                /* A redraw on an ordinary floor has no map continuation. */
                CaptiveDeathContinuation continuation;
                static const uint8_t unused_table[64] = {0};
                if (!p->schedule || !p->death_rewards || !p->placement_slots || !p->remove_instance ||
                    p->groups != p->schedule->records ||
                    size <= data + 0xa163u ||
                    !captive_cappo_death_continuation(unused_table, (uint16_t)length,
                        p->groups[header + 4u], instance[5], p->depth,
                        hit.random, selector_rng, &continuation))
                    return false;
                uint16_t position = (uint16_t)(p->groups[header] |
                    ((unsigned)p->groups[header + 1u] << 8u));
                if (!captive_cappo_death_rewards(p->death_rewards, hit.state,
                        i == 0u ? flags : instance[-3], instance[5], p->depth)) return false;
                /* 8F9B writes the death placement before 8F03 redraws the
                 * cell. A passage redraw can append its own placements. */
                CaptiveCappoSpawnPlacement placement;
                uint8_t high;
                if (!captive_cappo_death_placement(module, size, hit.state, instance[1],
                        module[data + 0xa163u], &placement, &high)) return false;
                (void)captive_cappo_placement_write(p->placement_slots, position, high, &placement);
                bool opened_passage = false;
                bool initial_flag_redraw = length == 16u && (p->groups[header + 4u] & 0x80u);
                for (unsigned redraw = 0u; redraw < continuation.redraw_count; ++redraw) {
                    uint16_t redraw_position = position;
                    unsigned x = position & 255u, y = position >> 8u;
                    /* 8F03 calls 71A6 at the group position. Apply the
                     * same draw-only and bit-clear families as expiration. */
                    if (!p->redraw_map || x >= 64u || y >= 32u) return false;
                    uint8_t *cell = p->redraw_map + y * 64u + x;
                    unsigned code = *cell & 0x7fu;
                    if ((code & 0x7eu) == 0x22u) {
                        opened_passage = true;
                        if (!p->redraw_party || p->opening_depth >= 4u) return false;
                        /* 8D92 updates the instance state and random streams
                         * before 8F03 enters another 8933 lookup. */
                        instance[0] = hit.state;
                        *p->selector_random = selector_rng;
                        *p->effect_random = hit.random;
                        p->last_accumulated = hit.accumulated;
                        CaptivePlacementPassages opening = *p;
                        ++opening.opening_depth;
                        opening.protected_header = header;
                        opening.protected_instance = i;
                        opening.removed_member = false;
                        if (!placement_open_passage(p->placement_slots, 0u, position, false,
                                module, size, p->redraw_map, p->redraw_party, &opening))
                            return false;
                        p->passage_opened = true;
                        p->opened_position = position;
                        p->groups_size = opening.groups_size;
                        p->last_accumulated = opening.last_accumulated;
                        p->last_group_selector = opening.last_group_selector;
                        p->last_group_ordinal = opening.last_group_ordinal;
                        p->removed_member = opening.removed_member;
                        p->removed_header = opening.removed_header;
                        p->removed_state = opening.removed_state;
                        selector_rng = *p->selector_random;
                        hit.random = *p->effect_random;
                        hit.accumulated = p->last_accumulated;
                    } else if (code >= 0x30u && code <= 0x32u) {
                        if (!p->redraw_tables) return false;
                        unsigned choice = p->redraw_tables[(y >> 3u) * 4u + (x >> 4u)];
                        if (choice > 7u) return false;
                        if (captive_combat_redraw_destination(position, p->redraw_tables,
                                &redraw_position)) {
                            cell = p->redraw_map + (redraw_position >> 8u) * 64u + (redraw_position & 255u);
                            /* 7237 marks the redirected cell. 8F27 restores
                             * 5E95 to the group before the drawing queue drains. */
                            if (captive_combat_drop_marks_tile(*cell)) *cell |= 1u;
                        }
                    } else if (code > 0x13u && !(code >= 0x18u && code <= 0x1au) &&
                        !(code == 0x1bu && p->redraw_records && p->redraw_records->valid) &&
                        !placement_expiry_draw_only(*cell) &&
                        !placement_expiry_clear_cell_bit(*cell)) return false;
                    else if (placement_expiry_clear_cell_bit(*cell)) {
                        if ((p->opening_depth || opened_passage ||
                             (p->passage_opened && p->opened_position == position)) &&
                            (code & 0x7eu) == 0x20u) *cell |= 1u;
                        else *cell &= 0xfeu;
                    }
                    if (redraw == 0u && initial_flag_redraw) {
                        CaptiveDeathContinuation remaining;
                        if (!captive_cappo_death_continuation(unused_table, (uint16_t)length,
                                0u, instance[5], p->depth, hit.random, selector_rng,
                                &remaining)) return false;
                        continuation.redraw_count = 1u + remaining.redraw_count;
                    }
                }
                if (continuation.remove_group && !continuation.redraw_count) return false;
                uint8_t marker_state = opened_passage ? instance[0] : hit.state;
                if (opened_passage && p->removed_member && p->removed_header == header)
                    marker_state = p->removed_state;
                CaptiveGroupRemoval removal;
                uint16_t offset = (uint16_t)(CAPTIVE_DUNGEON_RECORD_START + header);
                if (!p->remove_instance(p->schedule, offset,
                        (uint16_t)i, position, &removal)) return false;
                p->groups_size = p->schedule->size;
                p->schedule->death_count = p->death_rewards->kills;
                if (removal.removed_header) {
                    /* 8F4A clears occupancy. 8F69 can mark a 20h cell.
                     * The drawing queue is drained separately. */
                    uint8_t *cell = p->redraw_map + (position >> 8u) * 64u + (position & 255u);
                    *cell &= 0x7fu;
                    if (!captive_cappo_death_removed_cell(module, size, marker_state,
                                                         p->depth, cell)) return false;
                    *p->selector_random = selector_rng;
                    *p->effect_random = hit.random;
                    group_feedback_push(p->feedback, position, hit.accumulated,
                                        p->last_group_ordinal);
                    p->last_accumulated = hit.accumulated;
                    *p->dispatch_state |= 0x80u;
                    return true;
                }
                p->removed_member = true;
                p->removed_header = header;
                p->removed_state = hit.state;
                memmove(selected + i, selected + i + 1u, (instances - i - 1u) * sizeof(selected[0]));
                --instances;
                length -= 8u;
                /* Nested 8933 can replace 5E68 before the enclosing
                 * 8AA1 loop resumes. Recheck the remaining instances. */
                if (p->last_group_selector != selector) {
                    size_t ptr = data + 0x9c90u + 2u * p->last_group_selector;
                    if (ptr + 2u > size) return false;
                    unsigned list2 = module[ptr] | ((unsigned)module[ptr + 1u] << 8u);
                    if (list2 >= size - data) return false;
                    unsigned n2 = module[data + list2];
                    if (n2 > 128u) n2 = 0u;
                    if (n2 + 1u > size - data - list2 - 1u) return false;
                    for (unsigned j = i; j < instances; ++j) {
                        selected[j] = false;
                        uint8_t candidate = p->groups[header + 9u + 8u * j] & 15u;
                        for (unsigned k = 0; k <= n2; ++k)
                            if (module[data + list2 + 1u + k] == candidate) {
                                selected[j] = true;
                                break;
                            }
                    }
                    selector = p->last_group_selector;
                }
                effect_rng = hit.random;
                accumulated = hit.accumulated;
                dx = UINT16_MAX;
                --i;
                continue;
            }
            if (result == CAPTIVE_GROUP_HIT) {
                if (!hit.health) {
                    if (!p->schedule || p->groups != p->schedule->records ||
                        !(p->schedule->initial_selectors[header / 8u + i] & 0x80u))
                        return false;
                    p->schedule->initial_selectors[header / 8u + i] |= 0x40u;
                }
                instance[0] = hit.state;
                instance[2] = (uint8_t)hit.health;
                instance[3] = (uint8_t)(hit.health >> 8u);
            }
            effect_rng = hit.random;
            accumulated = hit.accumulated;
            dx = result == CAPTIVE_GROUP_HIT ? 0u : (uint16_t)(strength >> 3u);
        }
        *p->selector_random = selector_rng;
        *p->effect_random = effect_rng;
        p->last_accumulated = accumulated;
        group_feedback_push(p->feedback, (uint16_t)(p->groups[header] |
            ((unsigned)p->groups[header + 1u] << 8u)), accumulated, p->last_group_ordinal);
    }
    if (!matches) p->groups[header + 5u] = flags;
    *p->dispatch_state |= 0x80u;
    return true;
}

/* 8933 -> 29F3. Validate the whole chain before applying a group effect. */
static bool placement_group_lookup(const uint8_t *module, size_t size,
    CaptivePlacementPassages *p, uint16_t position, uint8_t selector,
    size_t *header) {
    const size_t data = 0x0e3fu * 16u, pointers = data + 0x9c90u;
    if (!module || size < pointers + 32u || !p || !p->groups ||
        p->groups_size < 4u || !header) return false;
    p->last_accumulated = 0u;
    *header = SIZE_MAX;
    for (size_t at = 0u; at <= p->groups_size - 4u;) {
        const uint8_t *g = p->groups + at;
        unsigned length = g[2] | ((unsigned)g[3] << 8u);
        unsigned pos = g[0] | ((unsigned)g[1] << 8u);
        if (length & 0x8000u) {
            if (pos != 0x8882u || length != 0x8881u || at != p->groups_size - 4u)
                return false;
            if (*header == SIZE_MAX) return true;
            const uint8_t *g = p->groups + *header;
            return placement_group_apply(module, size, p, *header,
                                          g[2] | ((unsigned)g[3] << 8u), selector);
        }
        if (length < 16u || (length & 7u) ||
            length > p->groups_size - at) return false;
        if (pos == position && *header == SIZE_MAX) {
            *header = at;
        }
        at += length;
    }
    return false;
}

int captive_cappo_special_group(const uint8_t *module, size_t size,
    CaptivePlacementPassages *p, uint16_t position) {
    const size_t data = 0x0e3fu * 16u;
    if (!module || size <= data + 0x9c5fu || !p || !p->groups ||
        p->groups_size < 4u) return -1;
    uint8_t selector = module[data + 0x9c5fu] & 15u;
    size_t pointer = data + 0x9c90u + 2u * selector;
    if (size < pointer + 2u) return -1;
    unsigned list = module[pointer] | ((unsigned)module[pointer + 1u] << 8u);
    if (list >= size - data) return -1;
    unsigned count = module[data + list];
    if (count > 128u) count = 0u;
    if (count + 1u > size - data - list - 1u) return -1;
    bool matched = false;
    for (size_t at = 0u; at <= p->groups_size - 4u;) {
        const uint8_t *g = p->groups + at;
        unsigned length = g[2] | ((unsigned)g[3] << 8u);
        unsigned pos = g[0] | ((unsigned)g[1] << 8u);
        if (length & 0x8000u) break;
        if (length < 16u || (length & 7u) || length > p->groups_size - at) return -1;
        if (pos == position) {
            for (unsigned i = 0u; i < length / 8u - 1u; ++i)
                for (unsigned j = 0u; j <= count; ++j)
                    if ((g[9u + 8u * i] & 15u) == module[data + list + 1u + j])
                        matched = true;
            break;
        }
        at += length;
    }
    bool previous = p->special_5354;
    p->special_5354 = true;
    if (p->special_selector_mode) *p->special_selector_mode = true;
    size_t header;
    bool ok = placement_group_lookup(module, size, p, position, selector, &header);
    p->special_5354 = previous;
    return ok ? (matched ? 1 : 0) : -1;
}

bool captive_cappo_special_party_unmatched(const uint8_t *module, size_t size,
    const CaptivePlacementParty *party, uint16_t position) {
    size_t selector = 0x0e3fu * 16u + 0x9c5fu;
    return module && size > selector && party && party->position == position &&
        placement_unmatched_party(module, size, party, position, module[selector] & 15u);
}

uint16_t captive_cappo_passage_damage_word(uint16_t depth, uint8_t random_high) {
    if (depth > 15u) depth = 15u;
    return (uint16_t)(((0x81u | random_high) << 8u) | (depth * 16u + 14u));
}

/* 9887 supplies the same damage word to the neighbour and source 8933
 * calls. The live handler stages component changes with the outer scan. */
static bool placement_passage_party_effect(const uint8_t *module, size_t size,
    const CaptivePlacementParty *party, const CaptivePlacementPassages *passages,
    uint8_t selector, unsigned template_offset) {
    uint8_t order[4], matches;
    if (!party || party->facing >= 4u || !passages ||
        !captive_cappo_party_selection(module, size, party->facing,
            party->order, selector, party->inactive_mask, order, &matches)) return false;
    if (!matches) return true;
    size_t source = 0x0e3fu * 16u + template_offset;
    if (source + 3u >= size) return false;
    uint16_t damage = captive_cappo_passage_damage_word(passages->depth, passages->random_high);
    return passages->party_hit && passages->party_hit(passages->party_hit_context, selector,
        damage, module[source + 2u], module[source + 3u], passages->death_rewards);
}

/* 98E8 selects a neighbour by byte subtraction, testing X first. */
static bool placement_passage_neighbour_clear(const uint8_t *module, size_t size,
    const CaptivePlacementParty *party, CaptivePlacementPassages *passages,
    uint8_t x, uint8_t y, size_t *header) {
    const size_t table = 0x0e3fu * 16u + 0x9c7cu;
    if (!module || size <= table + 8u || !party || party->position == UINT16_MAX)
        return false;
    uint8_t dx = (uint8_t)((party->position & 255u) - x);
    uint8_t dy = (uint8_t)((party->position >> 8u) - y);
    int direction = dx == 255u ? 0 : dx == 1u ? 2 :
                    dy == 255u ? 1 : dy == 1u ? 3 : -1;
    if (direction < 0) { *header = SIZE_MAX; return true; }
    uint8_t nx = (uint8_t)(x + module[table + (unsigned)direction]);
    uint8_t ny = (uint8_t)(y + module[table + 4u + (unsigned)direction]);
    uint16_t neighbour = (uint16_t)(((unsigned)ny << 8u) | nx);
    uint8_t selector = module[table + 8u + (unsigned)direction] & 15u;
    if (party->position == neighbour)
        return placement_passage_party_effect(module, size, party, passages, selector, 0x9c88u);
    if (!placement_group_lookup(module, size, passages, neighbour, selector, header)) return false;
    return true;
}

/* 71B1 -> 98E8 -> 985C. The placement writer runs before
 * the expiring slot is retired at 4E4F. */
static bool placement_open_passage(CaptiveCappoPlacementSlots *slots, size_t offset,
    uint16_t position, bool retire,
    const uint8_t *module, size_t size, uint8_t map[2048],
    const CaptivePlacementParty *party, CaptivePlacementPassages *passages) {
    const size_t data = 0x0e3fu * 16u;
    if (!module || size <= data + 0x9c79u || !party || party->position == UINT16_MAX ||
        !passages || !passages->records) return false;
    unsigned x = position & 255u, y = position >> 8u;
    if (!slots || !map || x >= 64u || y >= 32u ||
        (retire && offset > sizeof(slots->slots) - 8u)) return false;
    unsigned at = y * 64u + x;
    if ((map[at] & 0x7eu) != 0x22u) return false;
    if (!passages->groups || passages->groups_size > 0xffcu) return false;
    CaptiveCappoPlacementSlots staged_slots = *slots;
    uint8_t *record = staged_slots.slots + offset;
    /* A neighbour effect precedes the source effect. Keep both private
     * until the complete opening has succeeded. */
    uint8_t groups[0xffcu];
    memcpy(groups, passages->groups, passages->groups_size);
    uint8_t dispatch = passages->dispatch_state ? *passages->dispatch_state : 0u;
    uint16_t selector_rng = passages->selector_random ? *passages->selector_random : 0u;
    uint16_t effect_rng = passages->effect_random ? *passages->effect_random : 0u;
    CaptiveGroupFeedback feedback = passages->feedback ? *passages->feedback : (CaptiveGroupFeedback){0};
    CaptiveDungeonSchedule schedule;
    CaptiveDeathRewards rewards;
    CaptivePlacementPassages staged = *passages;
    uint8_t staged_map[2048];
    memcpy(staged_map, map, sizeof(staged_map));
    staged.redraw_map = staged_map;
    if (passages->schedule) {
        schedule = *passages->schedule;
        if (passages->groups != passages->schedule->records ||
            passages->groups_size != schedule.size) return false;
        staged.schedule = &schedule;
        staged.groups = schedule.records;
    } else staged.groups = groups;
    if (passages->death_rewards) {
        rewards = *passages->death_rewards;
        staged.death_rewards = &rewards;
    }
    staged.placement_slots = &staged_slots;
    staged.dispatch_state = passages->dispatch_state ? &dispatch : NULL;
    staged.selector_random = passages->selector_random ? &selector_rng : NULL;
    staged.effect_random = passages->effect_random ? &effect_rng : NULL;
    staged.feedback = passages->feedback ? &feedback : NULL;
    CaptivePlacementPassages *destination = passages;
    passages = &staged;
    /* At the source, 98E8 has no neighbour call. The 6EFF writer still
     * invokes 8933 with the 9C74 template's selector. */
    size_t neighbour_header = SIZE_MAX, source_header = SIZE_MAX;
    if (party->position == position) {
        if (!placement_passage_party_effect(module, size, party, passages,
                                            module[data + 0x9c79u] & 15u, 0x9c74u)) return false;
    } else if (!placement_passage_neighbour_clear(module, size, party, passages,
                                                   (uint8_t)x, (uint8_t)y,
                                                   &neighbour_header)) return false;
    /* 985C opens the cell before 6EFF writes its placement and invokes
     * 8933. Death redraws must see the opened cell and the writer's slot. */
    unsigned level = passages->depth > 15u ? 15u : passages->depth;
    unsigned ordinal = level * 16u + 14u + ((0x81u | passages->random_high) >> 3u) + 32u;
    CaptiveCappoSpawnPlacement placement = {
        .source = module[data + 0x9c71u],
        .ordinal = (uint8_t)(ordinal > 255u ? 255u : ordinal),
        .packed_placement = 4u, .value = 0x1401u
    };
    staged_map[at] = (uint8_t)(staged_map[at] - 2u);
    (void)captive_cappo_placement_write(&staged_slots, position, module[data + 0x9c72u], &placement);
    /* 8933 tests the party position before consulting the group chain. */
    if (party->position != position &&
        !placement_group_lookup(module, size, passages, position,
                                module[data + 0x9c79u] & 15u,
                                &source_header)) return false;
    placement.ordinal = 25u;
    for (unsigned i = 0u; i < 4u; ++i) {
        CaptivePassageRecord *p = &passages->records[i];
        if (p->position != position) continue;
        p->position = UINT16_MAX;
        p->direction = p->flags = UINT8_MAX;
        p->active = 0u;
        (void)captive_cappo_placement_write(&staged_slots, position, module[data + 0x9c72u], &placement);
    }
    if (retire) {
        record[6] = 0u;
        record[0] = record[1] = 0xc0u;
    }
    if (destination->schedule) {
        *destination->schedule = schedule;
        destination->groups_size = schedule.size;
    } else memcpy(destination->groups, groups, destination->groups_size);
    if (destination->death_rewards) *destination->death_rewards = rewards;
    if (destination->dispatch_state) *destination->dispatch_state = dispatch;
    if (destination->selector_random) *destination->selector_random = selector_rng;
    if (destination->effect_random) *destination->effect_random = effect_rng;
    if (destination->feedback) *destination->feedback = feedback;
    destination->last_accumulated = staged.last_accumulated;
    destination->last_group_selector = staged.last_group_selector;
    destination->last_group_ordinal = staged.last_group_ordinal;
    destination->removed_member = staged.removed_member;
    destination->removed_header = staged.removed_header;
    destination->removed_state = staged.removed_state;
    destination->passage_opened = staged.passage_opened;
    destination->opened_position = staged.opened_position;
    *slots = staged_slots;
    memcpy(map, staged_map, sizeof(staged_map));
    return true;
}

bool captive_cappo_redraw_passage(CaptiveCappoPlacementSlots *slots, uint16_t position,
    const uint8_t *module, size_t size, uint8_t map[2048],
    const CaptivePlacementParty *party, CaptivePlacementPassages *passages) {
    return placement_open_passage(slots, 0u, position, false, module, size, map, party, passages);
}

static bool placement_expiring_passage(CaptiveCappoPlacementSlots *slots, size_t offset,
    const uint8_t *module, size_t size, uint8_t map[2048],
    const CaptivePlacementParty *party, CaptivePlacementPassages *passages) {
    if (!slots || offset > sizeof(slots->slots) - 8u) return false;
    const uint8_t *record = slots->slots + offset;
    if (record[0] >= 64u || record[1] >= 32u || record[2] > 0x66u ||
        record[6] != 1u) return false;
    uint16_t position = (uint16_t)(record[0] | ((unsigned)record[1] << 8u));
    return placement_open_passage(slots, offset, position, true, module, size, map,
                                  party, passages);
}

/* 4DF3 appends its redraw before entering 4E1D/71A6. A passage
 * therefore writes its placements after the ordinary redraw append. Stage
 * the ring and passage bank until the neighbour/group effects are resolved. */
static bool placement_pending_passage(CaptiveCappoPlacementSlots *slots, size_t offset,
    const uint8_t *module, size_t size, uint8_t map[2048],
    const CaptivePlacementParty *party, CaptivePlacementPassages *passages) {
    const size_t scratch = 0x0e3fu * 16u + 0xa15eu;
    const uint8_t *record = slots->slots + offset;
    if (!module || size < scratch + 4u || !passages || !passages->records ||
        record[0] >= 64u || record[1] >= 32u || record[2] > 0x66u ||
        record[2] == 0x60u || record[2] == 0x61u || record[2] == 0x6cu ||
        !(record[5] & 0x10u) || record[6] == 1u ||
        (map[(size_t)record[1] * 64u + record[0]] & 0x7eu) != 0x22u)
        return false;
    CaptiveCappoPlacementSlots staged = *slots;
    CaptivePassageRecord bank[4];
    memcpy(bank, passages->records, sizeof(bank));
    CaptivePlacementPassages context = *passages;
    context.records = bank;
    uint8_t *entry = staged.slots + offset;
    --entry[6];
    entry[5] &= 0xefu;
    placement_append_redraw(&staged, entry, module, scratch);
    /* Reuse the resolved 71A6 passage path after the append. Its countdown
     * is retired on success, so the intermediate value is unobservable. */
    uint8_t remaining = entry[6];
    entry[6] = 1u;
    if (!placement_expiring_passage(&staged, offset, module, size, map, party, &context))
        return false;
    entry[6] = remaining;
    *slots = staged;
    memcpy(passages->records, bank, sizeof(bank));
    passages->groups_size = context.groups_size;
    return true;
}

bool captive_cappo_placement_expire_pass_with_passages(CaptiveCappoPlacementSlots *slots,
    uint8_t gate, size_t *deferred_offset, const uint8_t *module, size_t module_size,
    uint8_t *map, size_t map_size, uint16_t dungeon_mode, CaptiveStepRecords *records,
    CaptivePlacementDeferredReason *reason, CaptivePlacementFailureSnapshot *snapshot,
    const CaptivePlacementParty *party, const CaptivePlacementPassages *passages) {
    if (reason) *reason = CAPTIVE_PLACEMENT_REASON_NONE;
    if (snapshot) memset(snapshot, 0, sizeof(*snapshot));
    if (!slots) return false;
    if (deferred_offset) *deferred_offset = sizeof(slots->slots);
    if (gate) return true;
    if (!map || map_size < 2048u) return false;
    CaptiveCappoPlacementSlots staged = *slots;
    CaptivePassageRecord staged_passages[4];
    CaptivePlacementPassages passage_context;
    uint8_t staged_groups[0xffcu], staged_dispatch = 0u;
    uint8_t *destination_groups = NULL, *destination_dispatch = NULL;
    uint16_t staged_selector = 0u, staged_effect = 0u;
    uint16_t *destination_selector = NULL, *destination_effect = NULL;
    bool staged_special = false, *destination_special = NULL;
    CaptiveGroupFeedback staged_feedback = {0}, *destination_feedback = NULL;
    CaptiveDungeonSchedule staged_schedule, *destination_schedule = NULL;
    CaptiveDeathRewards staged_rewards = {0}, *destination_rewards = NULL;
    CaptivePassageRecord *destination_passages = passages ? passages->records : NULL;
    if (passages && passages->records) {
        memcpy(staged_passages, passages->records, sizeof(staged_passages));
        passage_context = *passages;
        destination_special = passages->special_selector_mode;
        if (destination_special) staged_special = *destination_special;
        passage_context.special_selector_mode = destination_special ? &staged_special : NULL;
        passage_context.records = staged_passages;
        destination_selector = passages->selector_random;
        destination_effect = passages->effect_random;
        if (destination_selector) staged_selector = *destination_selector;
        if (destination_effect) staged_effect = *destination_effect;
        passage_context.selector_random = destination_selector ? &staged_selector : NULL;
        passage_context.effect_random = destination_effect ? &staged_effect : NULL;
        destination_feedback = passages->feedback;
        if (destination_feedback) staged_feedback = *destination_feedback;
        passage_context.feedback = destination_feedback ? &staged_feedback : NULL;
        passage_context.placement_slots = &staged;
        destination_schedule = passages->schedule;
        destination_rewards = passages->death_rewards;
        if (destination_rewards) {
            staged_rewards = *destination_rewards;
            passage_context.death_rewards = &staged_rewards;
        }
        if (passages->groups && passages->dispatch_state &&
            passages->groups_size <= sizeof(staged_groups)) {
            destination_groups = passages->groups;
            destination_dispatch = passages->dispatch_state;
            staged_dispatch = *destination_dispatch;
            if (destination_schedule) {
                if (destination_groups != destination_schedule->records ||
                    passages->groups_size != destination_schedule->size) return false;
                staged_schedule = *destination_schedule;
                passage_context.schedule = &staged_schedule;
                passage_context.groups = staged_schedule.records;
            } else {
                memcpy(staged_groups, destination_groups, passages->groups_size);
                passage_context.groups = staged_groups;
            }
            passage_context.dispatch_state = &staged_dispatch;
        } else {
            passage_context.dispatch_state = NULL;
        }
        passages = &passage_context;
    }
    CaptiveStepRecords staged_records;
    if (records) staged_records = *records;
    uint8_t staged_map[2048];
    memcpy(staged_map, map, sizeof(staged_map));
    CaptivePlacementPassages *staged_context = destination_passages ? &passage_context : NULL;
    if (staged_context) {
        staged_context->redraw_map = staged_map;
        staged_context->redraw_records = records ? &staged_records : NULL;
        if (!staged_context->redraw_party) staged_context->redraw_party = party;
    }
    for (size_t offset = 0u; offset < sizeof(staged.slots); offset += 8u) {
        if (placement_pending_passage(&staged, offset, module, module_size,
                                      staged_map, party, staged_context)) continue;
        if (placement_expiring_passage(&staged, offset, module, module_size,
                                       staged_map, party, staged_context)) continue;
        if (placement_pending_redraw(&staged, offset, module, module_size,
                                     staged_map, dungeon_mode,
                                     records ? &staged_records : NULL))
            continue;
        if (placement_marked_origin_fe(&staged, offset, module, module_size, staged_map))
            continue;
        if (placement_blocked_step(&staged, offset, module, module_size, staged_map,
                                   dungeon_mode, records ? &staged_records : NULL))
            continue;
        CaptivePlacementDeferredReason local_reason = CAPTIVE_PLACEMENT_REASON_NONE;
        if (placement_expire_on_map(staged.slots + offset,
                module, module_size, staged_map, sizeof(staged_map), dungeon_mode,
                records ? &staged_records : NULL, party, &local_reason) == CAPTIVE_PLACEMENT_DEFERRED) {
            uint8_t source = staged.slots[offset + 2u];
            bool continuation_source = (source >= 0x67u && source <= 0x6eu) || source == 0x70u;
            bool matched_continuation = local_reason == CAPTIVE_PLACEMENT_REASON_POSITION_EFFECT ||
                (local_reason == CAPTIVE_PLACEMENT_REASON_SOURCE_MARKER && continuation_source &&
                 !(staged.slots[offset + 3u] & 0x80u));
            if (matched_continuation && party &&
                party->position != UINT16_MAX &&
                party->position == (uint16_t)(((unsigned)staged.slots[offset + 1u] << 8u) |
                                              staged.slots[offset]) &&
                placement_matched_party_effect(&staged, offset, module, module_size, party,
                                               staged_context)) {
                if (destination_special) staged_special = false;
                continue;
            }
            if (reason) *reason = local_reason;
            if (deferred_offset) *deferred_offset = offset;
            if (snapshot) {
                const uint8_t *slot = staged.slots + offset;
                memcpy(snapshot->record, slot, sizeof(snapshot->record));
                snapshot->map_cell = slot[0] < 64u && slot[1] < 32u
                    ? staged_map[(size_t)slot[1] * 64u + slot[0]] : 0xffu;
                static const int dx[4] = {0, -1, 0, 1};
                static const int dy[4] = {-1, 0, 1, 0};
                unsigned direction = slot[5] >> 6u;
                int x = (int)slot[0] + dx[direction];
                int y = (int)slot[1] + dy[direction];
                snapshot->target_cell = x >= 0 && x < 64 && y >= 0 && y < 32
                    ? staged_map[(size_t)y * 64u + (unsigned)x] : 0xffu;
                snapshot->valid = true;
            }
            return false;
        }
    }
    *slots = staged;
    if (destination_passages) memcpy(destination_passages, staged_passages, sizeof(staged_passages));
    if (destination_groups) {
        if (destination_schedule) *destination_schedule = staged_schedule;
        else memcpy(destination_groups, staged_groups, passage_context.groups_size);
        *destination_dispatch = staged_dispatch;
    }
    if (destination_rewards) *destination_rewards = staged_rewards;
    if (destination_selector) *destination_selector = staged_selector;
    if (destination_effect) *destination_effect = staged_effect;
    if (destination_special) *destination_special = staged_special;
    if (destination_feedback) *destination_feedback = staged_feedback;
    memcpy(map, staged_map, sizeof(staged_map));
    if (records) *records = staged_records;
    return true;
}

bool captive_cappo_placement_expire_pass_with_party(CaptiveCappoPlacementSlots *slots,
    uint8_t gate, size_t *deferred_offset, const uint8_t *module, size_t module_size,
    uint8_t *map, size_t map_size, uint16_t dungeon_mode, CaptiveStepRecords *records,
    CaptivePlacementDeferredReason *reason, CaptivePlacementFailureSnapshot *snapshot,
    const CaptivePlacementParty *party) {
    return captive_cappo_placement_expire_pass_with_passages(slots, gate, deferred_offset,
        module, module_size, map, map_size, dungeon_mode, records, reason, snapshot, party, NULL);
}

bool captive_cappo_placement_expire_pass_at_party(CaptiveCappoPlacementSlots *slots,
    uint8_t gate, size_t *deferred_offset, const uint8_t *module, size_t module_size,
    uint8_t *map, size_t map_size, uint16_t dungeon_mode, CaptiveStepRecords *records,
    CaptivePlacementDeferredReason *reason, CaptivePlacementFailureSnapshot *snapshot,
    uint16_t position, unsigned facing) {
    const CaptivePlacementParty party = {position, facing, {0u, 1u, 2u, 3u}, 0u};
    return captive_cappo_placement_expire_pass_with_party(slots, gate, deferred_offset,
        module, module_size, map, map_size, dungeon_mode, records, reason, snapshot, &party);
}

bool captive_cappo_placement_expire_pass_inspect(CaptiveCappoPlacementSlots *slots,
    uint8_t gate, size_t *deferred_offset, const uint8_t *module, size_t module_size,
    uint8_t *map, size_t map_size, uint16_t dungeon_mode, CaptiveStepRecords *records,
    CaptivePlacementDeferredReason *reason, CaptivePlacementFailureSnapshot *snapshot) {
    return captive_cappo_placement_expire_pass_at_party(slots, gate, deferred_offset,
        module, module_size, map, map_size, dungeon_mode, records, reason, snapshot,
        UINT16_MAX, 4u);
}

bool captive_cappo_placement_expire_pass_detailed(CaptiveCappoPlacementSlots *slots,
    uint8_t gate, size_t *deferred_offset, const uint8_t *module, size_t module_size,
    uint8_t *map, size_t map_size, uint16_t dungeon_mode, CaptiveStepRecords *records,
    CaptivePlacementDeferredReason *reason) {
    return captive_cappo_placement_expire_pass_inspect(slots, gate, deferred_offset,
        module, module_size, map, map_size, dungeon_mode, records, reason, NULL);
}

bool captive_cappo_placement_expire_pass_on_map(CaptiveCappoPlacementSlots *slots,
    uint8_t gate, size_t *deferred_offset, const uint8_t *module, size_t module_size,
    uint8_t *map, size_t map_size, uint16_t dungeon_mode, CaptiveStepRecords *records) {
    return captive_cappo_placement_expire_pass_detailed(slots, gate, deferred_offset,
        module, module_size, map, map_size, dungeon_mode, records, NULL);
}

bool captive_cappo_placement_expire_pass(CaptiveCappoPlacementSlots *slots,
                                         uint8_t gate, size_t *deferred_offset) {
    if (!slots) return false;
    if (deferred_offset) *deferred_offset = sizeof(slots->slots);
    if (gate) return true;
    CaptiveCappoPlacementSlots staged = *slots;
    for (size_t offset = 0u; offset < sizeof(staged.slots); offset += 8u) {
        if (captive_cappo_placement_expire(staged.slots + offset) ==
            CAPTIVE_PLACEMENT_DEFERRED) {
            if (deferred_offset) *deferred_offset = offset;
            return false;
        }
    }
    *slots = staged;
    return true;
}

bool captive_cappo_spawn_prepare_selectors(uint8_t group_flags,
    uint8_t *instances, size_t count, uint16_t *selector_random) {
    if (!selector_random || !instances || !count || count > 511u) return false;
    if (!(group_flags & 4u)) return true;
    uint16_t value = (uint16_t)((uint32_t)*selector_random * 0x5E5u + 0x29u);
    *selector_random = value;
    for (size_t i = 0; i < count; ++i) {
        uint8_t *selector = instances + i * 8u + 1u;
        *selector = (uint8_t)((*selector & 0x9Fu) |
                             ((value & 0x8000u) ? 0x40u : 0u));
        value = (uint16_t)(value << 1u);
    }
    return true;
}

bool captive_cappo_spawn_template_decode(const uint8_t *module, size_t size,
                                         uint8_t candidate,
                                         CaptiveCappoSpawnTemplate *out) {
    const size_t base = 0x0E3Fu * 16u;
    const size_t table = base + 0xA32Fu;
    if (!module || !out || candidate >= CAPTIVE_CAPPO_SPAWN_CANDIDATES ||
        table > size || size - table < (size_t)candidate * 2u + 2u)
        return false;
    size_t entry = table + (size_t)candidate * 2u;
    uint16_t pointer = (uint16_t)(module[entry] | (module[entry + 1u] << 8u));
    size_t offset = base + pointer;
    /* The pointer table is followed by the template storage. Reject pointers
     * into code or back into the pointer table. */
    if (pointer < 0xA3AFu || offset >= size) return false;
    uint8_t count = module[offset];
    CaptiveCappoSpawnTemplate result = {0};
    if (count & 0x80u) {
        result.special_path = true;
        *out = result;
        return true;
    }
    if (count > CAPTIVE_CAPPO_SPAWN_ROWS ||
        size - offset - 1u < (size_t)count * 5u) return false;
    result.count = count;
    for (size_t i = 0; i < count; ++i)
        memcpy(result.rows[i], module + offset + 1u + i * 5u, 5u);
    *out = result;
    return true;
}

bool captive_cappo_spawn_direction_placement(const uint8_t *module, size_t size,
                                             uint8_t direction, uint8_t selector,
                                             uint8_t *placement) {
    const size_t table = 0x0E3Fu * 16u + 0xA30Fu;
    if (!module || !placement || direction >= 4u || table > size ||
        size - table < 32u) return false;
    const uint8_t *row = module + table + (size_t)direction * 8u;
    for (unsigned i = 0; i < 6u; ++i) {
        if (row[i] == (selector & 0x1Fu)) {
            *placement = row[i < 3u ? i : i - 3u];
            return true;
        }
    }
    return false;
}

bool captive_cappo_spawn_resolve(const uint8_t *module, size_t size,
                                 uint8_t candidate, uint8_t selector,
                                 uint8_t chance, uint8_t direction,
                                 uint16_t *random_word,
                                 CaptiveCappoSpawnPlacement out[CAPTIVE_CAPPO_SPAWN_ROWS * 3u],
                                 size_t *count, bool *special_path) {
    const size_t base = 0x0E3Fu * 16u;
    const size_t values = base + 0xA2A7u;
    const size_t directions = base + 0xA30Fu;
    CaptiveCappoSpawnTemplate template;
    if (!module || !random_word || !out || !count || !special_path ||
        direction >= 4u || !captive_cappo_spawn_template_decode(
            module, size, candidate, &template) ||
        values > size || size - values < 256u ||
        directions > size || size - directions < 32u) return false;

    CaptiveCappoSpawnPlacement resolved[CAPTIVE_CAPPO_SPAWN_ROWS * 3u];
    size_t written = 0u;
    uint16_t rng = *random_word;
    const uint8_t *row = module + directions + (size_t)direction * 8u;
    int slot = -1;
    for (int i = 0; i < 6; ++i) {
        if (row[i] == (selector & 0x1Fu)) {
            slot = i < 3 ? i : i - 3;
            break;
        }
    }
    if (slot >= 0 && !template.special_path) {
        for (size_t i = 0; i < template.count; ++i) {
            const uint8_t *entry = template.rows[i];
            rng = (uint16_t)((uint32_t)rng * 0x5E5u + 0x29u);
            unsigned threshold = (unsigned)chance + 0x14u;
            if (threshold <= 0xFFu && (uint8_t)(rng >> 3u) > threshold)
                continue;
            unsigned adjustment = entry[4] & 3u;
            int position = slot + (adjustment == 0u ? 0 : adjustment == 1u ? 1 : -1);
            /* CAPPO adjusts the pointer within the contiguous direction
             * table, so its first slot can address the preceding byte. */
            size_t position_offset = directions + (size_t)direction * 8u;
            uint8_t placement = module[(size_t)((int64_t)position_offset + position)];
            if (entry[4] & 0x80u) placement |= 0x20u;
            uint16_t value = (uint16_t)((module[values + entry[2]] << 8u) |
                                        module[values + entry[3]]);
            unsigned copies = entry[0] == 0xFFu ? 3u : 1u;
            for (unsigned ordinal = 0; ordinal < copies; ++ordinal) {
                resolved[written++] = (CaptiveCappoSpawnPlacement){
                    .source = entry[0] == 0xFFu ? 0x6Au : entry[0],
                    .ordinal = (uint8_t)ordinal,
                    .packed_placement = (uint8_t)((direction << 6u) | placement),
                    .value = value,
                };
            }
        }
    }
    memcpy(out, resolved, written * sizeof(*out));
    *random_word = rng;
    *count = written;
    *special_path = slot >= 0 && template.special_path;
    return true;
}

bool captive_cappo_spawn_resolve_group_live(
    const uint8_t *module, size_t size, uint8_t group_flags,
    const uint8_t *instances, const uint8_t *retired, size_t instance_count, uint8_t direction,
    uint16_t *random_word, CaptiveCappoSpawnInstanceResult *out,
    size_t capacity) {
    if (!module || !random_word || direction >= 4u || instance_count > capacity ||
        instance_count > SIZE_MAX / 8u || (instance_count && (!instances || !out)))
        return false;
    uint16_t rng = *random_word;
    for (size_t i = 0; i < instance_count; ++i) {
        CaptiveCappoSpawnInstanceResult result = {0};
        if (retired && retired[i]) { out[i] = result; continue; }
        const uint8_t *instance = instances + i * 8u;
        uint8_t placement;
        if ((group_flags & 0x10u) && captive_cappo_spawn_direction_placement(
                module, size, direction, instance[1], &placement)) {
            if (!captive_cappo_spawn_resolve(module, size, instance[0], instance[1],
                    instance[5], direction, &rng, result.placements,
                    &result.count, &result.special_path)) return false;
            if (result.count || result.special_path)
                result.selector_flags = (uint8_t)(0x20u |
                    ((result.count && (group_flags & 4u)) ? 0x80u : 0u));
        } else if ((group_flags & 0x10u) &&
                   (0x0E3Fu * 16u + 0xA32Fu > size ||
                    size - (0x0E3Fu * 16u + 0xA32Fu) < 32u)) {
            return false;
        }
        out[i] = result;
    }
    *random_word = rng;
    return true;
}

bool captive_cappo_spawn_resolve_group(
    const uint8_t *module, size_t size, uint8_t group_flags,
    const uint8_t *instances, size_t instance_count, uint8_t direction,
    uint16_t *random_word, CaptiveCappoSpawnInstanceResult *out, size_t capacity) {
    return captive_cappo_spawn_resolve_group_live(module, size, group_flags, instances,
        NULL, instance_count, direction, random_word, out, capacity);
}

bool captive_cappo_placement_write(CaptiveCappoPlacementSlots *slots,
                                   uint16_t position, uint8_t source_high,
                                   const CaptiveCappoSpawnPlacement *placement) {
    if (!slots || !placement || slots->cursor >= sizeof(slots->slots) ||
        (slots->cursor & 7u)) return false;
    for (unsigned i = 0; i < 32u; ++i) {
        slots->cursor = (uint16_t)((slots->cursor + 8u) & 0xFFu);
        uint8_t *record = slots->slots + slots->cursor;
        if (!(record[1] & 0x80u)) continue;
        record[0] = (uint8_t)position;
        record[1] = (uint8_t)(position >> 8u);
        record[2] = placement->source;
        record[3] = source_high;
        record[4] = placement->ordinal;
        record[5] = placement->packed_placement;
        record[6] = (uint8_t)(placement->value >> 8u);
        record[7] = (uint8_t)placement->value;
        return true;
    }
    return false;
}

bool captive_cappo_placement_write_group(
    CaptiveCappoPlacementSlots *slots, uint16_t position, uint8_t source_high,
    const CaptiveCappoSpawnInstanceResult *instances, size_t count,
    CaptiveCappoPlacementWrites *writes) {
    if (!slots || !writes || (count && !instances) ||
        slots->cursor >= sizeof(slots->slots) || (slots->cursor & 7u)) return false;
    size_t total = 0u;
    for (size_t i = 0; i < count; ++i) {
        if (instances[i].count > CAPTIVE_CAPPO_SPAWN_ROWS * 3u ||
            total > SIZE_MAX - instances[i].count) return false;
        total += instances[i].count;
    }
    CaptiveCappoPlacementWrites result = {0};
    for (size_t i = 0; i < count; ++i) {
        for (size_t j = 0; j < instances[i].count; ++j) {
            if (captive_cappo_placement_write(slots, position, source_high,
                                             &instances[i].placements[j]))
                ++result.written;
            else
                ++result.rejected;
        }
    }
    *writes = result;
    return true;
}

bool captive_cappo_placement_reset(CaptiveCappoPlacementSlots *slots,
                                    uint16_t cursor) {
    if (!slots || cursor >= sizeof(slots->slots) || (cursor & 7u)) return false;
    memset(slots->slots, 0, sizeof(slots->slots));
    for (size_t i = 0u; i < sizeof(slots->slots); i += 8u)
        slots->slots[i] = slots->slots[i + 1u] = 0x88u;
    slots->cursor = cursor;
    return true;
}

bool captive_cappo_spawn_finish_group_live(const uint8_t *module, size_t size,
    uint8_t *group, size_t group_size, uint8_t direction, uint16_t random_word,
    const uint8_t *retired) {
    const size_t base = 0x0E3Fu * 16u;
    if (!module || !group || direction >= 4u || group_size < 16u ||
        (group_size & 7u) ||
        (size_t)(group[2] | ((unsigned)group[3] << 8u)) != group_size)
        return false;
    if (!(group[5] & 4u)) return true;
    uint8_t flags = group[5] & (uint8_t)~4u;
    size_t count = group_size / 8u - 1u;
    size_t first_live = 0u;
    while (retired && first_live < count && retired[first_live]) ++first_live;
    if (first_live == count) { group[5] = flags; return true; }
    uint8_t selectors[7];
    size_t changes = 0u;
    if (group_size == 16u) {
        selectors[0] = (uint8_t)((group[9] & 0xE0u) | 0x14u);
        changes = 1u;
    } else if (group_size != 0x50u && !(group[9u + first_live * 8u] & 0x10u)) {
        if (random_word <= 0xAFC8u && count <= 7u) {
            uint16_t mask = 0u;
            size_t table = base + 0x1456u;
            if (table > size || size - table < 32u) return false;
            for (size_t i = 0; i < count; ++i) {
                unsigned index = group[9u + i * 8u] & 15u;
                if (!retired || !retired[i])
                    mask |= (uint16_t)(module[table + index * 2u] |
                                        ((unsigned)module[table + index * 2u + 1u] << 8u));
                selectors[i] = group[9u + i * 8u];
            }
            size_t first = base + 0xA525u + ((size_t)direction * 16u + count - 2u) * 8u;
            if (first > size || size - first < count) return false;
            unsigned chosen = 256u;
            for (size_t i = 0; i < count; ++i) {
                unsigned index = module[first + i];
                if (table + index * 2u + 1u >= size) return false;
                unsigned value = module[table + index * 2u] |
                    ((unsigned)module[table + index * 2u + 1u] << 8u);
                if (!(value & mask)) { chosen = index; break; }
            }
            if (chosen < 256u) {
                size_t second = base + 0xA55Du +
                    ((size_t)direction * 16u + chosen) * 8u;
                if (second > size || size - second < 8u) return false;
                for (unsigned i = 0; i < 8u; ++i) {
                    unsigned index = module[second + i];
                    if (table + index * 2u + 1u >= size) return false;
                    unsigned value = module[table + index * 2u] |
                        ((unsigned)module[table + index * 2u + 1u] << 8u);
                    if (value & mask) {
                        for (size_t j = 0; j < count; ++j) {
                            if ((!retired || !retired[j]) && (selectors[j] & 15u) == index) {
                                selectors[j] = (uint8_t)((selectors[j] & 0xF0u) | chosen);
                                changes = count;
                                break;
                            }
                        }
                        break;
                    }
                }
            }
        }
    } else if (group_size == 0x18u) {
        size_t table = base + 0xA725u + (size_t)direction * 2u;
        if (table > size || size - table < 2u) return false;
        for (size_t i = 0; i < 2u; ++i)
            selectors[i] = (uint8_t)((group[9u + i * 8u] & 0xE0u) | module[table + i]);
        changes = 2u;
    }
    group[5] = flags;
    for (size_t i = 0; i < changes; ++i)
        if (!retired || !retired[i]) group[9u + i * 8u] = selectors[i];
    return true;
}

bool captive_cappo_spawn_finish_group(const uint8_t *module, size_t size,
    uint8_t *group, size_t group_size, uint8_t direction, uint16_t random_word) {
    return captive_cappo_spawn_finish_group_live(module, size, group, group_size,
                                                 direction, random_word, NULL);
}
