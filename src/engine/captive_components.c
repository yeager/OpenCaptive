#include "captive_components.h"
#include "captive_combat_math.h"
#include "captive_carried_items.h"
#include <string.h>

static uint8_t captive_component_scales[64], captive_component_steps[10];
static uint8_t captive_movement_classes[6];
static uint16_t captive_weight_classes[6], captive_catalogue_weights[95];
static bool captive_weight_configured;
static uint8_t captive_component_shift, captive_component_shift_n;
static bool captive_components_configured;
static CaptivePassageRedraw captive_passage_redraw;
static CaptiveDropTables captive_drop_tables;
static uint8_t captive_passage_source, captive_passage_selector;
static bool captive_passage_configured;

void combat_captive_set_passage_redraw(CaptivePassageRedraw redraw) {
    captive_passage_redraw = redraw;
}

void combat_captive_set_drop_tables(CaptiveDropTables tables) { captive_drop_tables = tables; }

/* 8D69 checks the second inventory record's cached current byte and the
 * droid-wide 32-bit energy. 835A sets status 2 when either is zero. */
static void captive_check_disabled_current(Droid *droid, const uint8_t *current_override) {
    if (!droid || !droid->captive_components_valid || !droid->chip_installed ||
        droid->captive_disabled) return;
    uint16_t cached = 0u;
    uint8_t current = 0u;
    if (current_override) current = *current_override;
    else if (droid->captive_components[1][1] && droid->captive_components[1][1] <= 24u &&
        !captive_combat_slot_cache(droid->captive_components[1],
            captive_component_scales, &cached, &current)) return;
    uint32_t energy = droid->energy > 0 ? (uint32_t)(uint16_t)droid->energy << 8u : 0u;
    energy |= droid->captive_energy_fraction;
    if (!captive_combat_should_disable(0u, current, energy)) return;
    droid->captive_disable_energy = energy;
    droid->captive_disabled = true;
    droid->energy = 0;
    droid->captive_energy_fraction = 0u;
}

static void captive_check_disabled(Droid *droid) {
    captive_check_disabled_current(droid, NULL);
}

bool combat_captive_configure_components(const uint8_t *module, size_t size) {
    const size_t base = 0xe3f0u;
    captive_components_configured = false;
    captive_weight_configured = false;
    captive_passage_configured = false;
    if (!module || size < base + 0x9c48u + sizeof(captive_component_steps))
        return false;
    memcpy(captive_component_scales, module + base + 0x9ba8u,
           sizeof(captive_component_scales));
    memcpy(captive_movement_classes, module + base + 0x9b22u,
           sizeof(captive_movement_classes));
    if (size >= base + 0xa0e2u) {
        for (unsigned i = 0u; i < 6u; ++i) {
            const uint8_t *word = module + base + 0x9e60u + i * 8u;
            captive_weight_classes[i] = (uint16_t)(word[0] | ((unsigned)word[1] << 8u));
        }
        /* The catalogue extends beyond the six component classes.
         * Its first word supplies the weight for special carried items. */
        if (size < base + 0x9e60u + sizeof(captive_catalogue_weights) * 4u)
            return false;
        for (unsigned i = 0u; i < 95u; ++i) {
            const uint8_t *word = module + base + 0x9e60u + i * 8u;
            captive_catalogue_weights[i] = (uint16_t)(word[0] | ((unsigned)word[1] << 8u));
        }
        captive_weight_configured = true;
    }
    memcpy(captive_component_steps, module + base + 0x9c48u,
           sizeof(captive_component_steps));
    captive_component_shift = module[base + 0x12cau] & 31u;
    captive_component_shift_n = module[base + 0x12dau] & 31u;
    if (size > base + 0x9c72u) {
        captive_passage_source = module[base + 0x9c71u];
        captive_passage_selector = module[base + 0x9c72u];
        captive_passage_configured = true;
    }
    captive_components_configured = true;
    return true;
}

bool combat_captive_damage_component(Droid *droid, unsigned start, uint16_t damage) {
    if (!captive_components_configured || !droid || !droid->captive_components_valid ||
        start >= CAPTIVE_COMBAT_SLOT_COUNT) return false;
    uint16_t cached[CAPTIVE_COMBAT_SLOT_COUNT] = {0};
    uint8_t current[CAPTIVE_COMBAT_SLOT_COUNT] = {0};
    for (unsigned i = 0; i < CAPTIVE_COMBAT_SLOT_COUNT; ++i) {
        const uint8_t *raw = droid->captive_components[i];
        if (raw[1] > 113u) return false;
        if (raw[1] && raw[1] <= 24u && !captive_combat_slot_cache(raw, captive_component_scales,
                                                 &cached[i], &current[i]))
            return false;
    }
    uint8_t slot = captive_combat_select_slot(cached, captive_component_steps,
                                              sizeof(captive_component_steps), (uint8_t)start);
    if (slot == UINT8_MAX || !cached[slot]) return false;
    uint8_t *raw = droid->captive_components[slot];
    raw[3] = captive_combat_damage_slot(raw[3], raw[1], cached[slot],
                                        current[slot], damage);
    captive_check_disabled(droid);
    return true;
}

bool combat_captive_apply_component_hit(Droid *droid, uint16_t strength,
    uint16_t *random, const uint8_t scratch[16]) {
    bool forced = false;
    return combat_captive_apply_component_hit_pending(droid, strength, random, scratch, &forced);
}

bool combat_captive_apply_component_hit_pending(Droid *droid, uint16_t strength,
    uint16_t *random, const uint8_t scratch[16], bool *forced_disable) {
    if (!droid) return false;
    return combat_captive_apply_component_hit_source(droid, strength, random, scratch,
        forced_disable, (uint8_t)droid->name[2], (uint8_t)droid->name[3]);
}

bool combat_captive_apply_component_hit_source(Droid *droid, uint16_t strength,
    uint16_t *random, const uint8_t scratch[16], bool *forced_disable,
    uint8_t source_type, uint8_t source_variant) {
    (void)source_variant;
    if (!captive_components_configured || !droid || !random || !scratch || !forced_disable ||
        !droid->captive_components_valid || !droid->chip_installed ||
        droid->captive_disabled || droid->energy < 0 || droid->energy > UINT16_MAX ||
        (!droid->energy && !droid->captive_energy_fraction) ||
        !droid->name[0]) return false;
    uint16_t cached;
    uint8_t current;
    if (!captive_combat_slot_cache(droid->captive_components[1], captive_component_scales,
                                   &cached, &current) || !current) return false;
    uint8_t staged_scratch[16];
    memcpy(staged_scratch, scratch, sizeof(staged_scratch));
    uint32_t energy = ((uint32_t)(uint16_t)droid->energy << 8u) |
                      droid->captive_energy_fraction;
    uint8_t second_current;
    uint8_t selected_slot = UINT8_MAX;
    bool rolled;
    unsigned shift = source_type == 'n' ? captive_component_shift_n : captive_component_shift;
    strength = (uint16_t)(strength >> shift);
    bool applied = captive_combat_component_apply(droid->captive_components, captive_component_scales,
        captive_component_steps, sizeof(captive_component_steps), (uint8_t)droid->name[0],
        droid->character_values[1], strength, energy, random, staged_scratch, &droid->xp,
        &second_current, &rolled, &selected_slot);
    if (applied) {
        if (source_type == 'h') *forced_disable = true;
        if (rolled && *forced_disable) {
            /* 835A takes the single 83EE path while 92AE is set.
             * Placement is resolved by the caller after its staged hit commits. */
            uint8_t *raw = droid->captive_components[selected_slot];
            uint8_t prepared[4];
            memcpy(prepared, raw, sizeof(prepared));
            if (!captive_combat_prepare_transfer(prepared, captive_component_scales, energy))
                return false;
            memcpy(droid->captive_pending_drop_prepared[selected_slot], prepared, 4u);
            droid->captive_pending_drop_mask |= (uint16_t)(1u << selected_slot);
            memset(raw, 0, 4u);
            *forced_disable = false;
        }
    }
    if (applied) captive_check_disabled_current(droid, &second_current);
    return applied;
}

static bool captive_store_energy(Droid *droid) {
    if (!captive_components_configured || !droid || !droid->captive_components_valid ||
        droid->captive_disabled ||
        droid->energy < 0 || droid->energy > UINT16_MAX) return false;
    uint32_t energy = ((uint32_t)(uint16_t)droid->energy << 8u) |
                      droid->captive_energy_fraction;
    /* 5D46 visits slots in order. The last energy record owns the
     * droid-wide energy value. */
    for (unsigned i = CAPTIVE_COMBAT_SLOT_COUNT; i > 0u; --i) {
        uint8_t *raw = droid->captive_components[i - 1u];
        if (raw[1] < 11u || raw[1] > 20u) continue;
        uint8_t scale = captive_combat_energy_scale(raw, captive_component_scales);
        captive_combat_encode_energy(raw, scale, energy);
        return true;
    }
    return false;
}

void combat_captive_store_energy(Droid *droid) {
    (void)captive_store_energy(droid);
}

bool combat_captive_movement_delay(const GameState *gs, unsigned *delay) {
    if (!gs || !delay || !captive_components_configured || !captive_weight_configured ||
        gs->game_type != GAME_CAPTIVE || !gs->captive_runtime_active) return false;
    uint16_t capacity[4] = {0}, carried[4] = {0};
    unsigned result[4] = {0}, active = 0u;
    for (unsigned d = 0u; d < 4u; ++d) {
        const Droid *droid = &gs->droids[d];
        if (!droid->captive_components_valid) return false;
        uint16_t weight = 0u;
        for (unsigned i = 0u; i < sizeof(droid->items); ++i) {
            uint8_t id = droid->items[i];
            if (!id) continue;
            uint8_t raw[4];
            uint16_t item_weight;
            if (!captive_carried_item_record(id, raw) ||
                !captive_combat_catalogue_weight(raw, captive_catalogue_weights,
                                                  95u, &item_weight)) return false;
            weight = (uint16_t)(weight + item_weight);
        }
        for (unsigned i = 0u; i < sizeof(droid->weapons); ++i)
            if (droid->weapons[i]) return false;
        carried[d] = weight;
        for (unsigned i = 0u; i < 10u; ++i) {
            const uint8_t *raw = droid->captive_components[i];
            if (raw[1] > 24u) {
                uint16_t item_weight;
                if (!captive_combat_catalogue_weight(raw, captive_catalogue_weights,
                                                     95u, &item_weight)) return false;
                carried[d] = (uint16_t)(carried[d] + item_weight);
            } else {
                capacity[d] = (uint16_t)(capacity[d] + captive_combat_component_weight(
                    raw, captive_weight_classes));
            }
        }
        for (unsigned i = 0u; i < CAPTIVE_CARRIED_SLOT_COUNT; ++i) {
            const uint8_t *raw = droid->captive_carried_extra[i];
            if (!raw[1]) continue;
            uint16_t item_weight;
            if (!captive_combat_catalogue_weight(raw, captive_catalogue_weights,
                                                 95u, &item_weight)) return false;
            carried[d] = (uint16_t)(carried[d] + item_weight);
        }
        if (droid->captive_disabled) continue;
        ++active;
        uint16_t cached;
        uint8_t current;
        bool second = captive_combat_slot_cache(droid->captive_components[1],
            captive_component_scales, &cached, &current) && current;
        if ((!droid->energy && !droid->captive_energy_fraction) || !second) {
            result[d] = (carried[d] || capacity[d]) ? 0xffffu : 0u;
            continue;
        }
        bool first_bank = captive_combat_slot_cache(droid->captive_components[4],
            captive_component_scales, &cached, &current) && current;
        bool second_bank = captive_combat_slot_cache(droid->captive_components[8],
            captive_component_scales, &cached, &current) && current;
        result[d] = (unsigned)(!first_bank + !second_bank) * 3u;
    }
    unsigned value = 1u;
    for (unsigned d = 0u; d < 4u; ++d)
        value = captive_combat_move_delay(value, result[d], active,
                                         carried[d], capacity[d]);
    *delay = value;
    return true;
}

bool combat_captive_move_energy(Droid *droid) {
    if (!captive_components_configured || !droid || !droid->captive_components_valid ||
        !droid->chip_installed || droid->captive_disabled ||
        droid->energy < 0 || droid->energy > UINT16_MAX) return false;
    uint32_t energy = ((uint32_t)(uint16_t)droid->energy << 8u) |
                      droid->captive_energy_fraction;
    uint16_t bank_cache;
    uint8_t bank_current;
    if (!energy || !captive_combat_slot_cache(droid->captive_components[1],
            captive_component_scales, &bank_cache, &bank_current) || !bank_current)
        return true;
    bool any_bank = false;
    for (unsigned bank = 4u; bank < 10u; bank += 4u)
        any_bank |= captive_combat_slot_cache(droid->captive_components[bank],
            captive_component_scales, &bank_cache, &bank_current) && bank_current;
    if (!any_bank) {
        /* 7F84 applies the fallback condition update to slot 1. */
        uint8_t *raw = droid->captive_components[1];
        if (captive_combat_slot_cache(raw, captive_component_scales, &bank_cache, &bank_current)) {
            raw[3] = captive_combat_damage_slot(raw[3], raw[1], bank_cache, bank_current, 1u);
            if (raw[1] >= 11u && raw[1] <= 20u)
                (void)combat_captive_apply_component_energy(droid, raw);
            captive_check_disabled(droid);
        }
        return true;
    }
    for (unsigned bank = 4u; bank < 10u; bank += 4u) {
        uint16_t cached;
        uint8_t current, second;
        uint8_t *raw = droid->captive_components[bank];
        if (!captive_combat_slot_cache(raw, captive_component_scales, &cached, &current) ||
            !current) continue;
        uint32_t first = 2u * captive_combat_movement_profile(raw,
            captive_component_scales, captive_movement_classes);
        bool has_second = captive_combat_slot_cache(droid->captive_components[bank + 1u],
            captive_component_scales, &cached, &second) && second;
        uint32_t next = has_second ? 2u * captive_combat_movement_profile(
            droid->captive_components[bank + 1u], captive_component_scales,
            captive_movement_classes) : first;
        energy = energy > first ? energy - first : 0u;
        droid->energy = (int32_t)(energy >> 8u);
        droid->captive_energy_fraction = (uint8_t)energy;
        if (!has_second &&
            captive_combat_slot_cache(raw, captive_component_scales, &cached, &current)) {
            raw[3] = captive_combat_damage_slot(raw[3], raw[1], cached, current, 1u);
            if (raw[1] >= 11u && raw[1] <= 20u) {
                (void)combat_captive_apply_component_energy(droid, raw);
                energy = ((uint32_t)(uint16_t)droid->energy << 8u) |
                         droid->captive_energy_fraction;
            }
            captive_check_disabled(droid);
        }
        energy = ((uint32_t)(uint16_t)droid->energy << 8u) | droid->captive_energy_fraction;
        energy = energy > next ? energy - next : 0u;
        droid->energy = (int32_t)(energy >> 8u);
        droid->captive_energy_fraction = (uint8_t)energy;
        if (!droid->captive_disabled)
            droid->xp = captive_combat_movement_xp(droid->xp, droid->character_values[2]);
    }
    return true;
}

void combat_captive_sync_energy(Droid *droid) {
    if (captive_store_energy(droid)) captive_check_disabled(droid);
}

bool combat_captive_apply_component_energy(Droid *droid, const uint8_t raw[4]) {
    uint32_t current, maximum;
    if (!captive_components_configured || !droid || !raw ||
        !captive_combat_decode_energy(raw, captive_combat_energy_scale(raw, captive_component_scales),
                                      &current, &maximum)) return false;
    droid->energy = (int32_t)(current >> 8u);
    droid->energy_max = (int32_t)(maximum >> 8u);
    droid->captive_energy_fraction = (uint8_t)current;
    return true;
}

bool combat_captive_prepare_energy_transfer(const Droid *droid, uint8_t raw[4]) {
    if (!captive_components_configured || !droid || !raw || droid->energy < 0 ||
        droid->energy > UINT16_MAX) return false;
    uint32_t energy = ((uint32_t)droid->energy << 8u) | droid->captive_energy_fraction;
    return captive_combat_prepare_transfer(raw, captive_component_scales, energy);
}

void combat_captive_refresh_component_energy(Droid *droid) {
    if (!droid || !droid->captive_components_valid) return;
    /* 5D46 processes records in slot order, leaving the last energy
     * record as the owner of the droid-wide value. */
    for (unsigned i = CAPTIVE_COMBAT_SLOT_COUNT; i > 0u; --i) {
        const uint8_t *raw = droid->captive_components[i - 1u];
        if (raw[1] >= 11u && raw[1] <= 20u) {
            (void)combat_captive_apply_component_energy(droid, raw);
            return;
        }
    }
}

bool combat_captive_components_ready(void) { return captive_components_configured; }

/* Shared placement for a prepared component. A passage redraw consumes the
 * insertion without creating a floor record, as in the disabled-droid path. */
static bool captive_place_component(GameState *gs, const uint8_t raw[4]) {
    uint16_t position = (uint16_t)((gs->party_y << 8) | gs->party_x);
    MapCell *cell = &gs->levels[0].cells[gs->party_y][gs->party_x];
    unsigned code = cell->captive_code & 0x7fu;
    if ((code & 0x7eu) == 0x22u)
        return captive_passage_configured && captive_passage_redraw &&
            captive_passage_redraw(gs, captive_passage_source, captive_passage_selector);
    unsigned phase = (gs->captive_gm_cx == 0u || gs->captive_gm_cx == 1u) ? 3u : 0u;
    if (gs->captive_floor_component_count >= CAPTIVE_FLOOR_COMPONENT_GENERAL_CAPACITY) return false;
    if (code >= 0x30u && code <= 0x32u) {
        uint8_t quadrant[16];
        uint16_t directions[8];
        if (!captive_drop_tables || !captive_drop_tables(gs, quadrant, directions) ||
            !captive_combat_drop_destination(position, quadrant, directions, &position)) return false;
        cell = &gs->levels[0].cells[position >> 8u][position & 255u];
        code = cell->captive_code & 0x7fu;
    } else if (captive_combat_drop_tile_at((uint8_t)code, phase, position,
                   &gs->captive_step_records) != CAPTIVE_DROP_ALLOWED) return false;
    unsigned x = position & 255u, y = position >> 8u;
    bool restore_mark = captive_combat_drop_marks_tile((uint8_t)code) && !(code & 1u);
    for (unsigned i = 0; i < gs->captive_floor_component_count; ++i)
        if (gs->captive_floor_components[i].x == x && gs->captive_floor_components[i].y == y)
            restore_mark = gs->captive_floor_components[i].restore_mark;
    CaptiveFloorComponent *drop = &gs->captive_floor_components[gs->captive_floor_component_count++];
    drop->x = (uint8_t)x;
    drop->y = (uint8_t)y;
    memcpy(drop->raw, raw, sizeof(drop->raw));
    drop->restore_mark = restore_mark;
    if (captive_combat_drop_marks_tile((uint8_t)code)) cell->captive_code |= 1u;
    return true;
}

bool combat_captive_drop_inventory_component(GameState *gs, unsigned index, unsigned slot) {
    if (!captive_components_configured || !gs || gs->game_type != GAME_CAPTIVE ||
        !gs->captive_runtime_active || gs->num_levels != 1 || gs->current_level != 0 ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH || gs->party_y < 0 || gs->party_y >= MAP_HEIGHT ||
        index >= 4u || slot >= CAPTIVE_COMBAT_SLOT_COUNT) return false;
    Droid *droid = &gs->droids[index];
    if (!droid->captive_components_valid || droid->captive_disabled || droid->items[slot] ||
        !droid->captive_components[slot][1] || droid->energy < 0) return false;
    uint8_t prepared[4];
    memcpy(prepared, droid->captive_components[slot], sizeof(prepared));
    uint32_t energy = ((uint32_t)(uint16_t)droid->energy << 8u) | droid->captive_energy_fraction;
    if ((prepared[1] <= 24u &&
         !captive_combat_prepare_transfer(prepared, captive_component_scales, energy)) ||
        !captive_floor_record_supported(prepared) ||
        !captive_place_component(gs, prepared)) return false;
    memset(droid->captive_components[slot], 0, sizeof(prepared));
    captive_check_disabled(droid);
    return true;
}

bool combat_captive_drop_carried_extra(GameState *gs, unsigned index, unsigned slot) {
    if (!captive_components_configured || !gs || gs->game_type != GAME_CAPTIVE ||
        !gs->captive_runtime_active || gs->num_levels != 1 || gs->current_level != 0 ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH || gs->party_y < 0 || gs->party_y >= MAP_HEIGHT ||
        index >= 4u || slot >= CAPTIVE_CARRIED_SLOT_COUNT) return false;
    Droid *droid = &gs->droids[index];
    uint8_t *raw = droid->captive_carried_extra[slot];
    if (!droid->captive_components_valid || droid->captive_disabled ||
        !captive_floor_record_supported(raw) || !captive_place_component(gs, raw)) return false;
    memset(raw, 0, 4u);
    return true;
}

void combat_captive_resolve_disabled(GameState *gs) {
    if (!gs || gs->game_type != GAME_CAPTIVE || !gs->captive_runtime_active ||
        gs->current_level != 0 || gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT) return;
    for (unsigned d = 0; d < 4u; ++d) {
        Droid *droid = &gs->droids[d];
        for (unsigned slot = 0u; slot < CAPTIVE_COMBAT_SLOT_COUNT; ++slot) {
            if (!(droid->captive_pending_drop_mask & (1u << slot))) continue;
            uint8_t prepared[4];
            memcpy(prepared, droid->captive_pending_drop_prepared[slot], 4u);
            /* A passage placement may run another party-hit transaction. */
            droid->captive_pending_drop_mask &= (uint16_t)~(1u << slot);
            if (!captive_place_component(gs, prepared))
                memcpy(droid->captive_components[slot], prepared, 4u);
            else if (slot == 1u) {
                const uint8_t empty = 0u;
                captive_check_disabled_current(droid, &empty);
            }
        }
        if (!droid->captive_components_valid || !droid->captive_disabled ||
            droid->captive_drop_resolved) continue;
        droid->captive_drop_resolved = true;
        /* 835A places carried records before installed components. Stop the
         * entire sequence on a rejected placement, retaining unplaced items. */
        bool placed = true;
        for (unsigned n = 0u; n < sizeof(droid->items); ++n) {
            uint8_t *id = &droid->items[n];
            uint8_t raw[4];
            uint8_t *packed = droid->captive_components[n];
            if (!*id && packed[1] <= 24u) continue;
            bool valid = *id ? captive_carried_item_record(*id, raw) :
                               captive_floor_record_supported(packed);
            if (!*id) memcpy(raw, packed, 4u);
            if (!valid || !captive_place_component(gs, raw)) {
                placed = false;
                break;
            }
            if (*id) *id = 0u;
            else memset(packed, 0, 4u);
        }
        if (!placed) continue;
        for (unsigned n = 0u; n < CAPTIVE_CARRIED_SLOT_COUNT; ++n) {
            uint8_t *raw = droid->captive_carried_extra[n];
            if (!raw[1]) continue;
            if (!captive_floor_record_supported(raw) || !captive_place_component(gs, raw)) {
                placed = false;
                break;
            }
            memset(raw, 0, 4u);
        }
        if (!placed) continue;
        for (unsigned n = CAPTIVE_COMBAT_SLOT_COUNT; n > 0; --n) {
            uint8_t *raw = droid->captive_components[n - 1u];
            if (!raw[1]) {
                /* 83EE clears both words even for an empty record. */
                memset(raw, 0, 4u);
                continue;
            }
            /* 83EE advances SI by four before the outer loop subtracts
             * eight. A failed placement ends the outer loop. */
            if (!captive_components_configured ||
                !captive_combat_prepare_transfer(raw, captive_component_scales,
                                                 droid->captive_disable_energy)) break;
            if (!captive_place_component(gs, raw)) break;
            memset(raw, 0, 4u);
        }
    }
}
