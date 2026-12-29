#ifndef CAPTIVE_COMBAT_MATH_H
#define CAPTIVE_COMBAT_MATH_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "captive_step_records.h"

#define CAPTIVE_COMBAT_SLOT_COUNT 10u

/* 71B1 has several tile classes whose acceptance depends on live map
 * objects or action state. Leave those to the caller's map dispatcher. */
typedef enum {
    CAPTIVE_DROP_BLOCKED,
    CAPTIVE_DROP_ALLOWED,
    CAPTIVE_DROP_DYNAMIC
} CaptiveDropTile;

static inline CaptiveDropTile captive_combat_drop_tile(uint8_t raw) {
    unsigned code = raw & 0x7fu;
    if (code <= 0x13u || (code >= 0x18u && code <= 0x1au))
        return CAPTIVE_DROP_BLOCKED;
    if (code == 0x1bu || (code & 0x7eu) == 0x22u ||
        code == 0x2cu || code == 0x2eu || (code >= 0x30u && code <= 0x32u))
        return CAPTIVE_DROP_DYNAMIC;
    return CAPTIVE_DROP_ALLOWED;
}

/* CAPPO 71EF rejects these two cells in navigation phase 3. */
static inline CaptiveDropTile captive_combat_drop_tile_in_phase(uint8_t raw, uint16_t phase) {
    unsigned code = raw & 0x7fu;
    if (code == 0x2cu || code == 0x2eu)
        return phase != 3u ? CAPTIVE_DROP_ALLOWED : CAPTIVE_DROP_BLOCKED;
    return captive_combat_drop_tile(raw);
}

/* CAPPO 2331 searches all four 1B records. Any matching position
 * permits insertion, regardless of the record's animation state. */
static inline CaptiveDropTile captive_combat_drop_tile_at(uint8_t raw, uint16_t phase,
    uint16_t position, const CaptiveStepRecords *records) {
    if ((raw & 0x7fu) != 0x1bu) return captive_combat_drop_tile_in_phase(raw, phase);
    if (!records || !records->valid) return CAPTIVE_DROP_DYNAMIC;
    for (unsigned i = 0u; i < 4u; ++i)
        if (records->code_1b[i].position == position) return CAPTIVE_DROP_ALLOWED;
    return CAPTIVE_DROP_BLOCKED;
}

/* CAPPO 4972/49B4 selects the previous quadrant for 30–32 drops.
 * The selected position is used by 2AA2 for the insertion. */
static inline bool captive_combat_drop_destination(uint16_t position,
    const uint8_t quadrant[16], const uint16_t directions[8], uint16_t *destination) {
    if (!quadrant || !directions || !destination) return false;
    unsigned x = position & 255u, y = position >> 8u;
    if (x >= 64u || y >= 32u) return false;
    unsigned choice = quadrant[(y >> 3u) * 4u + (x >> 4u)];
    if (choice < 2u || choice > 5u) return false;
    unsigned index = choice - 2u;
    uint16_t nx = (uint16_t)(x - directions[index]);
    uint16_t ny = (uint16_t)(y - directions[index + 4u]);
    if (nx >= 64u || ny >= 32u ||
        quadrant[(ny >> 3u) * 4u + (nx >> 4u)] != choice - 1u) return false;
    *destination = (uint16_t)((ny << 8u) | nx);
    return true;
}

/* 71FA can select offsets immediately before or after the usual four
 * directions. The 36-byte GM table includes those neighbouring words. */
static inline bool captive_combat_redraw_destination(uint16_t position,
    const uint8_t table[36], uint16_t *destination) {
    if (!table || !destination) return false;
    unsigned x = position & 255u, y = position >> 8u;
    if (x >= 64u || y >= 32u) return false;
    unsigned choice = table[(y >> 3u) * 4u + (x >> 4u)];
    if (!choice || choice > 7u) return false;
    unsigned at = 12u + 2u * choice;
    uint16_t dx = (uint16_t)(table[at] | ((unsigned)table[at + 1u] << 8u));
    uint16_t dy = (uint16_t)(table[at + 8u] | ((unsigned)table[at + 9u] << 8u));
    uint16_t nx = (uint16_t)(x - dx), ny = (uint16_t)(y - dy);
    if (nx >= 64u || ny >= 32u || table[(ny >> 3u) * 4u + (nx >> 4u)] != choice - 1u)
        return false;
    *destination = (uint16_t)((ny << 8u) | nx);
    return true;
}

/* 7237 marks the map cell after a successful insertion for these codes. */
static inline bool captive_combat_drop_marks_tile(uint8_t raw) {
    unsigned code = raw & 0x7fu;
    return code == 0x34u || code == 0x36u || code == 0x60u ||
           (code > 0x1du && code <= 0x28u);
}

/* CAPPO 8D69 requests status 2 when the second cached current byte
 * is zero or the droid-wide energy word pair is zero. */
static inline bool captive_combat_should_disable(uint16_t status,
                                                  uint8_t second_current,
                                                  uint32_t energy) {
    return status != 2u && (!second_current || !energy);
}

/* CAPPO 5DFC writes the energy factor into the middle seven bits of
 * the slot's byte-swapped final word. The runtime energy is a 32-bit
 * fixed-point value. A zero scale follows CAPPO's division bypass. */
static inline void captive_combat_encode_energy(uint8_t raw[4], uint8_t scale,
                                                 uint32_t energy) {
    uint32_t factor = energy >> 9u;
    if (scale) factor /= scale;
    uint16_t packed = (uint16_t)(((uint16_t)raw[2] << 8u) | raw[3]);
    packed = (uint16_t)((packed & 0xe03fu) | ((factor & 0x7fu) << 6u));
    raw[2] = (uint8_t)(packed >> 8u);
    raw[3] = (uint8_t)packed;
}

static inline uint8_t captive_combat_energy_scale(const uint8_t raw[4],
                                                   const uint8_t scales[64]) {
    if (raw[1] < 11u || raw[1] > 20u) return 0u;
    unsigned index = raw[1] - 11u;
    unsigned variant = index ? raw[2] >> 5u : 0u;
    return (uint8_t)(scales[index * 4u + 3u] + variant);
}

/* CAPPO 5DC4 reconstructs the droid's fixed-point energy from the slot. */
static inline bool captive_combat_decode_energy(const uint8_t raw[4], uint8_t scale,
                                               uint32_t *current, uint32_t *maximum) {
    if (!raw || !current || !maximum || raw[1] < 11u || raw[1] > 20u) return false;
    unsigned packed = ((unsigned)raw[2] << 8u) | raw[3];
    *current = ((packed >> 6u) & 127u) * (uint32_t)scale * 512u;
    *maximum = (uint32_t)scale << 16u;
    return true;
}

/* CAPPO 6239/5E43/5D46. Only the cached word and current byte are
 * reconstructed here. Other droid-wide effects of 5DC4 remain separate.
 * The 16 four-byte scale records come from the authenticated load module. */
static inline bool captive_combat_slot_cache(const uint8_t raw[4],
    const uint8_t scales[64], uint16_t *cached, uint8_t *current) {
    if (!raw || !scales || !cached || !current) return false;
    unsigned kind = raw[1], index, variant;
    if (!kind || kind > 24u) return false;
    if (kind <= 10u) {
        index = kind - 1u;
        variant = raw[2] >> 5u;
    } else if (kind <= 20u) {
        index = kind - 11u;
        variant = ((unsigned)raw[2] << 3u | raw[2] >> 5u) & 7u;
    } else {
        index = raw[2] & 15u;
        variant = raw[2] >> 5u;
    }
    if (!index) variant = 0u; /* 6239 clears CH when CL is zero. */
    uint8_t scale = (uint8_t)(scales[index * 4u + 2u] + 2u * variant);
    uint8_t condition = kind >= 11u && kind <= 20u
        ? (uint8_t)(raw[3] << 2u) : raw[3];
    *current = condition;
    *cached = (uint16_t)((unsigned)condition * scale);
    return true;
}

/* Normalize the condition byte used by 5D46 for the inventory display.
 * Energy components share the upper bits with other packed flags. */
static inline bool captive_combat_condition_percent(const uint8_t raw[4], unsigned *percent) {
    if (!raw || !percent || !raw[1] || raw[1] > 24u) return false;
    bool packed = raw[1] >= 11u && raw[1] <= 20u;
    unsigned maximum = packed ? 63u : 255u;
    unsigned current = raw[3] & maximum;
    *percent = (current * 100u + maximum / 2u) / maximum;
    return true;
}

/* CAPPO 5E43 supplies the word consumed twice by 7F95 on a movement
 * step. The class table and component scales come from the load module. */
static inline uint16_t captive_combat_movement_profile(const uint8_t raw[4],
    const uint8_t scales[64], const uint8_t classes[6]) {
    if (!raw || !scales || !classes || !raw[1] || raw[1] > 24u) return 0u;
    unsigned kind = raw[1];
    unsigned cls = kind <= 10u ? 0u : kind <= 20u ? 1u : kind - 19u;
    unsigned index = kind <= 10u ? kind - 1u :
        kind <= 20u ? kind - 11u : raw[2] & 15u;
    unsigned variant = index ? raw[2] >> 5u : 0u;
    return (uint16_t)(classes[cls] * (uint8_t)(scales[index * 4u + 3u] + variant));
}

/* 7F42 visits slots 4/5 and 8/9 of the ten-slot bank at droid+96h.
 * A missing second current repeats the
 * first profile after its one-point condition update. */
static inline uint32_t captive_combat_movement_cost(const uint8_t raw[10][4],
    const uint8_t scales[64], const uint8_t classes[6]) {
    uint32_t cost = 0u;
    for (unsigned bank = 4u; bank < 10u; bank += 4u) {
        uint16_t cached;
        uint8_t current;
        if (!captive_combat_slot_cache(raw[bank], scales, &cached, &current) || !current)
            continue;
        uint16_t first = captive_combat_movement_profile(raw[bank], scales, classes);
        bool second = captive_combat_slot_cache(raw[bank + 1u], scales, &cached, &current) && current;
        cost += 2u * first;
        cost += 2u * (second ? captive_combat_movement_profile(raw[bank + 1u], scales, classes) : first);
    }
    return cost;
}

/* 7FB2/7FEC awards experience for each bank with a current. */
static inline uint32_t captive_combat_movement_xp(uint32_t xp, uint8_t wisdom) {
    if (xp >= 0xf8ffffffu) return xp;
    return xp + ((((unsigned)wisdom + 2u) >> 2u) | 1u);
}

/* 5E95/5CEB computes the weight of an installed component. The six
 * eight-byte class records supply the first word of each class. */
static inline uint16_t captive_combat_component_weight(const uint8_t raw[4],
                                                       const uint16_t weights[6]) {
    if (!raw || !weights || !raw[1] || raw[1] > 24u) return 0u;
    unsigned kind = raw[1];
    unsigned cls = kind <= 10u ? 0u : kind <= 20u ? 1u : kind - 19u;
    unsigned index = kind <= 10u ? kind - 1u :
        kind <= 20u ? kind - 11u : raw[2] & 15u;
    unsigned variant = index ? raw[2] >> 5u : 0u;
    return (uint16_t)(2u * weights[cls] * (21u + 8u * index + variant));
}

/* 5CEB handles catalogue items above the component classes with a
 * single table word. Type 25 also incorporates the packed detail word. */
static inline bool captive_combat_catalogue_weight(const uint8_t raw[4],
    const uint16_t *weights, size_t count, uint16_t *result) {
    if (!raw || !weights || !result || !raw[1] || raw[1] > 113u) return false;
    if (raw[1] <= 24u) {
        if (count < 6u) return false;
        *result = captive_combat_component_weight(raw, weights);
        return true;
    }
    unsigned index = raw[1] - 19u;
    if (index >= count) return false;
    uint16_t value = weights[index];
    if (raw[1] == 25u)
        value = (uint16_t)(value + (((unsigned)raw[3] << 8u | raw[2]) >> 6u));
    *result = value;
    return true;
}

/* 7F20 compares the signed, wrapped difference of two words. */
static inline unsigned captive_combat_overload_delay(uint16_t weight, uint16_t capacity) {
    uint16_t difference = (uint16_t)(weight - capacity);
    if (!difference || (difference & 0x8000u)) return 0u;
    return difference <= 500u ? 2u : difference <= 1000u ? 3u : 4u;
}

/* 7EED combines the 7F42 movement result and 7F20 overload delay. */
static inline unsigned captive_combat_move_delay(unsigned delay, unsigned movement_result,
    unsigned active_droids, uint16_t weight, uint16_t capacity) {
    if (movement_result > delay && active_droids != 1u) delay = 20u;
    unsigned overload = captive_combat_overload_delay(weight, capacity);
    return overload > delay ? overload : delay;
}

/* CAPPO 5D46/5E43 builds the additional per-slot values consumed by
 * 8CD3. These describe the component type and its scale, independently
 * of the mutable condition in raw[3]. */
static inline bool captive_combat_slot_profile(const uint8_t raw[4],
    const uint8_t scales[64], uint8_t *condition, uint8_t *factor,
    uint8_t *protection) {
    if (!raw || !scales || !condition || !factor || !protection ||
        !raw[1] || raw[1] > 24u) return false;
    unsigned index = raw[1] <= 10u ? raw[1] - 1u :
        raw[1] <= 20u ? raw[1] - 11u : raw[2] & 15u;
    unsigned variant = index ? raw[2] >> 5u : 0u;
    unsigned level = index * 8u + variant;
    *condition = (uint8_t)((level > 14u ? level - 14u : 0u) + 1u);
    *factor = (uint8_t)(scales[index * 4u] + variant * 2u);
    *protection = (uint8_t)(scales[index * 4u + 1u] + variant * 2u);
    return true;
}

/* CAPPO 5D88 prepares a packed slot for transfer. The caller supplies
 * the current droid energy, which 5DFC uses for energy records. */
static inline bool captive_combat_prepare_transfer(uint8_t raw[4],
    const uint8_t scales[64], uint32_t energy) {
    uint16_t cached;
    uint8_t current;
    if (!captive_combat_slot_cache(raw, scales, &cached, &current)) return false;
    unsigned kind = raw[1], index, variant;
    if (kind <= 10u) {
        index = kind - 1u;
        variant = raw[2] >> 5u;
    } else if (kind <= 20u) {
        index = kind - 11u;
        variant = ((unsigned)raw[2] << 3u | raw[2] >> 5u) & 7u;
    } else {
        index = raw[2] & 15u;
        variant = raw[2] >> 5u;
    }
    if (!index) variant = 0u;
    uint8_t low = (uint8_t)(scales[index * 4u + 2u] + 2u * variant);
    uint16_t value = cached;
    if (low) value = (uint16_t)(value / low);
    if (kind >= 11u && kind <= 20u) {
        captive_combat_encode_energy(raw, captive_combat_energy_scale(raw, scales), energy);
        raw[3] = (uint8_t)((raw[3] & 0xc0u) | ((value >> 2u) & 0x3fu));
    } else {
        raw[3] = (uint8_t)value;
    }
    return true;
}

/* CAPPO 8B13 follows the selection table until it finds a nonzero cached
 * slot word or a zero step. Return 0xff for an invalid or cyclic traversal.
 * The table is supplied by the authenticated local executable. */
static inline uint8_t captive_combat_select_slot(
    const uint16_t cached[CAPTIVE_COMBAT_SLOT_COUNT], const uint8_t *steps,
    unsigned step_count, uint8_t index) {
    if (!cached || !steps) return UINT8_MAX;
    for (unsigned n = 0; n < CAPTIVE_COMBAT_SLOT_COUNT; ++n) {
        if (index >= CAPTIVE_COMBAT_SLOT_COUNT) return UINT8_MAX;
        if (cached[index]) return index;
        if (index >= step_count) return UINT8_MAX;
        uint8_t step = steps[index];
        if (!step) return index;
        index = (uint8_t)(index + step);
    }
    return UINT8_MAX;
}

/* CAPPO 8B93..8BC8, before the derived slot fields are recalculated.
 * The caller supplies the cached word and current byte for the selected slot.
 * Keep the upper two bits of the packed condition for types 11 through 20.
 * The signed branch after SUB is significant for large damage words. */
static inline uint8_t captive_combat_damage_slot(uint8_t packed,
                                                  uint8_t type,
                                                  uint16_t cached,
                                                  uint8_t current,
                                                  uint16_t damage) {
    if (!cached) return packed;
    uint16_t remaining = current > damage ? (uint16_t)(current - damage) : 0u;
    if (remaining & 0x8000u) remaining = 0u;
    if (type > 10u && type <= 20u)
        return (uint8_t)((packed & 0xc0u) | ((remaining >> 2u) & 0x3fu));
    return (uint8_t)remaining;
}

/* CAPPO 8CD3..8D0F prepares the registers consumed by 8D10.
 * The slot offsets are 2Bh, 52h and 53h in the selected droid record.
 * AX and DX are the live registers after 7FDC. */
static inline void captive_combat_component_prepare(uint16_t ax, uint16_t strength,
    uint16_t dx, uint8_t slot_condition, uint8_t droid_condition,
    uint8_t slot_factor, uint8_t slot_protection, uint8_t droid_factor,
    uint16_t *bp_out, uint16_t *cx_out, uint16_t *dx_out) {
    uint8_t al = slot_condition;
    uint8_t dh = 0u, bl = 0u;
    if (slot_condition <= droid_condition) {
        dh = slot_protection;
        bl = slot_factor;
        al = droid_factor;
    } else {
        al = 2u;
        if (strength <= 0x7ff8u) strength = (uint16_t)(strength << 1u);
    }
    uint16_t denominator = (uint16_t)(((unsigned)al + bl) >> 1u);
    uint16_t bp = denominator ? (uint16_t)(strength / denominator) : strength;
    *bp_out = bp;
    *cx_out = (uint8_t)(ax >> 8u);
    *dx_out = (uint16_t)(((unsigned)dh << 8u) | (uint8_t)dx);
}

/* 8D10 computes the component damage passed to 8B3B. The caller supplies
 * the live BP, CX and DX words from 8CF3. An out-of-range slot returns
 * before using the next 92F8 value. 8D4B does not store that value. */
static inline bool captive_combat_component_roll(uint16_t bp, uint16_t cx,
    uint16_t dx, uint16_t random, uint16_t *damage) {
    if (!damage) return false;
    bp = (bp & 0xfc00u) ? UINT16_MAX : (uint16_t)(bp << 6u);
    uint8_t cl = (uint8_t)cx, ch = (uint8_t)(cx >> 8u), dh = (uint8_t)(dx >> 8u);
    if (cl <= dh) {
        cl = (uint8_t)((cl << 4u) | (cl >> 4u));
        unsigned sum = (unsigned)cl + dh;
        ch = (uint8_t)(ch * 2u + (sum >> 8u));
        cl = (uint8_t)sum;
        cx = (uint16_t)((unsigned)ch << 8u | cl);
        if (cx > 0x170u) return false;
        uint32_t product = (uint32_t)dh * bp;
        uint16_t adjustment = (uint16_t)(product >> 8u);
        bp = (uint16_t)(bp - adjustment);
    }
    uint16_t next = (uint16_t)((uint32_t)random * 0x5e5u + 0x29u);
    uint16_t high = (uint16_t)((uint32_t)next * bp >> 16u);
    *damage = (uint16_t)(bp - (high >> 1u));
    return true;
}

/* 8C85..8CB2 chooses the starting component for 8B13. The scratch
 * area begins at the caller's selected A4C5 block and spans 16 bytes.
 * The table is mutable and can read beyond the four bytes just written. */
static inline uint8_t captive_combat_component_start(uint16_t *random,
    uint8_t scratch[16]) {
    if (!random || !scratch) return UINT8_MAX;
    *random = (uint16_t)((uint32_t)*random * 0x5e5u + 0x29u);
    uint16_t rotated = (uint16_t)((*random >> 3u) | (*random << 13u));
    rotated ^= 0x0800u;
    bool alternate = (rotated & 0x80u) != 0u;
    scratch[0] = 0u;
    scratch[1] = alternate ? 9u : 7u;
    scratch[2] = alternate ? 5u : 3u;
    scratch[3] = 6u;
    return scratch[(rotated >> 4u) & 15u];
}

typedef struct {
    uint8_t slot;
    uint16_t bp, cx, dx;
} CaptiveComponentTarget;

/* 8C73 selects a 16-byte A4C5 block using the fourth name byte when
 * the third byte is zero. Bytes after the terminator remain significant. */
static inline unsigned captive_combat_scratch_offset(uint8_t third, uint8_t fourth) {
    return third ? 0u : (unsigned)fourth * 16u;
}

/* Resolve 8C85..8D0F for a named droid.
 * The caller supplies the strength after the 8C54 shift. The scratch block
 * is the selected 16-byte block at A4C5. A failed selection leaves inputs unchanged. */
static inline bool captive_combat_component_target(
    const uint8_t raw[CAPTIVE_COMBAT_SLOT_COUNT][4], const uint8_t scales[64],
    const uint8_t *steps, unsigned step_count, uint8_t name_first,
    uint8_t droid_factor, uint16_t strength, uint16_t *random,
    uint8_t scratch[16], CaptiveComponentTarget *target) {
    if (!raw || !scales || !steps || !random || !scratch || !target) return false;
    uint16_t next = *random, cached[CAPTIVE_COMBAT_SLOT_COUNT] = {0};
    uint8_t staged[16], current;
    for (unsigned i = 0u; i < CAPTIVE_COMBAT_SLOT_COUNT; ++i) {
        /* Catalogue items in UI slots have no installed condition. */
        if (raw[i][1] > 113u) return false;
        if (raw[i][1] && raw[i][1] <= 24u &&
            !captive_combat_slot_cache(raw[i], scales, &cached[i], &current))
            return false;
    }
    for (unsigned i = 0u; i < 16u; ++i) staged[i] = scratch[i];
    uint8_t start = captive_combat_component_start(&next, staged);
    uint8_t slot = captive_combat_select_slot(cached, steps, step_count, start);
    if (slot == UINT8_MAX || !cached[slot]) return false;
    uint8_t condition, factor, protection;
    if (!captive_combat_slot_profile(raw[slot], scales, &condition, &factor, &protection))
        return false;
    uint16_t rotated = (uint16_t)(((next >> 3u) | (next << 13u)) ^ 0x0800u);
    CaptiveComponentTarget result = {.slot = slot};
    captive_combat_component_prepare(rotated & 0xff00u, strength, rotated & 15u,
        condition, name_first, factor, protection, droid_factor,
        &result.bp, &result.cx, &result.dx);
    for (unsigned i = 0u; i < 16u; ++i) scratch[i] = staged[i];
    *random = next;
    *target = result;
    return true;
}

/* Apply 8C3D through the packed-slot update. The second cached condition
 * can retain low bits that the energy record cannot encode. The caller uses
 * that condition for 8D69 and handles the 835A disable/drop continuation.
 * The supplied strength has already undergone the 8C54 shift. */
static inline bool captive_combat_component_apply(uint8_t raw[CAPTIVE_COMBAT_SLOT_COUNT][4],
    const uint8_t scales[64], const uint8_t *steps, unsigned step_count,
    uint8_t name_first, uint8_t droid_factor, uint16_t strength, uint32_t energy,
    uint16_t *random, uint8_t scratch[16], uint32_t *xp, uint8_t *second_condition,
    bool *rolled_hit, uint8_t *selected_slot) {
    if (!raw || !random || !scratch || !xp || !raw[1][1] || !raw[1][3]) return false;
    uint16_t second_cached;
    uint8_t second_current;
    if (!captive_combat_slot_cache(raw[1], scales, &second_cached, &second_current) ||
        !second_current) return false;
    uint8_t final_second = second_current;
    uint16_t next = *random;
    uint8_t staged[16];
    for (unsigned i = 0u; i < 16u; ++i) staged[i] = scratch[i];
    CaptiveComponentTarget target;
    if (!captive_combat_component_target((const uint8_t (*)[4])raw, scales, steps,
            step_count, name_first, droid_factor, strength, &next, staged, &target))
        return false;
    uint8_t *slot = raw[target.slot];
    unsigned kind = slot[1];
    uint16_t damage, cached;
    uint8_t current, condition, factor, protection;
    if (!captive_combat_slot_cache(slot, scales, &cached, &current) ||
        !captive_combat_slot_profile(slot, scales, &condition, &factor, &protection))
        return false;
    uint8_t packed[4] = {slot[0], slot[1], slot[2], slot[3]};
    bool hit = captive_combat_component_roll(target.bp, target.cx, target.dx, next, &damage);
    if (hit) {
        uint16_t remaining = cached > damage ? (uint16_t)(cached - damage) : 0u;
        bool energy_record = kind >= 11u && kind <= 20u;
        unsigned index = kind <= 10u ? kind - 1u :
                         energy_record ? kind - 11u : slot[2] & 15u;
        unsigned variant = index ? slot[2] >> 5u : 0u;
        uint8_t scale = (uint8_t)(scales[index * 4u + 2u] + variant * 2u);
        uint8_t condition_byte = (uint8_t)(scale ? remaining / scale : remaining);
        if (target.slot == 1u) final_second = condition_byte;
        if (energy_record) {
            captive_combat_encode_energy(packed, captive_combat_energy_scale(slot, scales), energy);
            packed[3] = (uint8_t)((packed[3] & 0xc0u) | ((condition_byte >> 2u) & 0x3fu));
        } else packed[3] = condition_byte;
    }
    if (*xp < 0xf8ffffffu) *xp += (strength >> 5u) | 1u;
    for (unsigned i = 0u; i < 4u; ++i) slot[i] = packed[i];
    *random = next;
    if (second_condition) *second_condition = final_second;
    if (rolled_hit) *rolled_hit = hit;
    if (selected_slot) *selected_slot = target.slot;
    for (unsigned i = 0u; i < 16u; ++i) scratch[i] = staged[i];
    return true;
}

/* CAPPO 93F4/93FC multiplies the two encoded bytes and shifts the
 * resulting word three times. The sign is checked before each shift.
 * The final shift can therefore return a word with its sign bit set. */
static inline uint16_t captive_combat_scaled_damage(uint16_t encoded) {
    uint32_t damage = (encoded & 0xffu) * (encoded >> 8u);
    for (unsigned i = 0u; i < 3u; ++i) {
        if (damage > 0x7fffu) return 0xfffdu;
        damage = (damage << 1u) & 0xffffu;
    }
    return (uint16_t)damage;
}

/* 8933 divides ordinary 93FC damage among matching active droids.
 * The overflow sentinel bypasses division and becomes FFFFh. */
static inline uint16_t captive_combat_party_strength(uint16_t encoded, unsigned count) {
    if (!count || count > 4u) return 0u;
    uint16_t damage = captive_combat_scaled_damage(encoded);
    if (damage == 0xfffdu) return UINT16_MAX;
    return (uint16_t)((damage / count) | 1u);
}

#endif
