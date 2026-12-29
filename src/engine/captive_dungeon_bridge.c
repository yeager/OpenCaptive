#include "captive_dungeon_bridge.h"
#include "captive_actor.h"
#include "captive_combat_math.h"
#include "captive_dos_map_load.h"
#include "captive_direction.h"
#include "captive_iris.h"
#include "captive_landing_event.h"
#include "captive_spawn_dispatch.h"

#include <stdlib.h>
#include <string.h>

void captive_dungeon_bridge_reset(CaptiveDungeonBridge *bridge) {
    if (bridge) memset(bridge, 0, sizeof(*bridge));
}

static bool return_map_available(const GameState *gs) {
    return gs && gs->game_type == GAME_CAPTIVE && gs->num_levels == 1 &&
        gs->current_level == 0 && gs->captive_runtime_active;
}

static void return_map_read(const GameState *gs, uint8_t map[2048]) {
    for (unsigned i = 0u; i < 2048u; ++i) {
        const MapCell *cell = &gs->levels[0].cells[i / 64u][i % 64u];
        map[i] = (uint8_t)((cell->captive_code & 0x7fu) | (cell->flags & 0x80u));
    }
}

static void return_map_commit(GameState *gs, const uint8_t map[2048]) {
    for (unsigned i = 0u; i < 2048u; ++i) {
        MapCell *cell = &gs->levels[0].cells[i / 64u][i % 64u];
        uint8_t code = map[i] & 0x7fu;
        if ((cell->captive_code & 0x7fu) != code) {
            gs->captive_runtime.map_carved = true;
            cell->captive_code = (uint8_t)((cell->captive_code & 0x80u) | code);
            cell->type = captive_is_door_code(code) ? CELL_DOOR :
                captive_gm_output_cell_is_blocked(code) ? CELL_WALL : CELL_FLOOR;
            cell->captive_iris_index = 0u;
        }
        cell->flags = (uint8_t)((cell->flags & 0x7fu) | (map[i] & 0x80u));
    }
}

bool game_state_captive_return_entry_map(GameState *gs, uint16_t target) {
    if (!return_map_available(gs)) return false;
    uint8_t map[2048];
    return_map_read(gs, map);
    if (!captive_navigation_return_entry_map(map, sizeof(map), target)) return false;
    return_map_commit(gs, map);
    return true;
}

bool game_state_captive_return_path_valid(const GameState *gs, uint16_t position,
    const uint8_t aux_tail[32], const uint16_t directions[12],
    const uint8_t quadrant[16], const uint16_t special[8]) {
    if (!return_map_available(gs) || !aux_tail) return false;
    uint8_t aux[2080];
    for (unsigned i = 0u; i < 2048u; ++i)
        aux[i] = gs->levels[0].cells[i / 64u][i % 64u].captive_aux;
    memcpy(aux + 2048u, aux_tail, 32u);
    return captive_navigation_return_path_valid(position, aux, sizeof(aux),
                                                directions, quadrant, special);
}

bool game_state_captive_return_view_open(GameState *gs, uint16_t target, bool *opened) {
    if (!return_map_available(gs)) return false;
    uint8_t map[2048];
    return_map_read(gs, map);
    if (!captive_navigation_return_view_open(map, sizeof(map), target, opened)) return false;
    if (*opened) return_map_commit(gs, map);
    return true;
}

/* 985C calls 9881/6EFF after opening a passage. Keep the same writer for
 * both the camera and the group scan so the next placement pass sees it. */
static bool queue_passage_ordinal_values(GameState *gs, uint16_t position,
    uint8_t source, uint8_t selector, uint8_t ordinal) {
    if (!gs) return false;
    CaptiveCappoSpawnPlacement placement = {
        .source = source,
        .ordinal = ordinal,
        .packed_placement = 4u,
        .value = 0x1401u
    };
    /* A full ring drops the write in 4FD1. */
    (void)captive_cappo_placement_write(&gs->captive_runtime.slots, position,
                                        selector, &placement);
    return true;
}

static bool queue_passage_ordinal(GameState *gs, uint16_t position,
    const uint8_t *module, size_t size, uint8_t ordinal) {
    const size_t data = 0x0e3fu * 16u;
    return module && size > data + 0x9c72u &&
        queue_passage_ordinal_values(gs, position, module[data + 0x9c71u],
                                     module[data + 0x9c72u], ordinal);
}

static bool queue_passage_placement(GameState *gs, uint16_t position,
    const uint8_t *module, size_t size, uint8_t gate, uint8_t *cell) {
    if (!gs || !cell) return false;
    uint8_t ordinal = captive_landing_passage_ordinal(gs->captive_gm_ax,
        (uint8_t)(gs->captive_runtime.schedule.clock.random_word >> 8u), gate);
    if (!queue_passage_ordinal(gs, position, module, size, ordinal)) return false;
    /* 985C sets 8D73 before entering 6EA3. Each matching 93AE entry
     * therefore emits ordinal 25 and is retired, even if the ring is full. */
    CaptivePassageContinuation next;
    for (unsigned i = 0u; i < 4u && captive_landing_passage_continue(position,
            true, 0u, 0u, gs->captive_runtime.passages, cell, &next); ++i) {
        if (!queue_passage_ordinal(gs, position, module, size, next.ordinal)) return false;
    }
    return true;
}

static uint8_t *passage_live_cell(GameState *gs, uint16_t position) {
    return &gs->levels[0].cells[position >> 8u][position & 255u].captive_code;
}

bool game_state_captive_passage_command(GameState *gs, uint16_t canvas_x,
    uint8_t command, bool latched, CaptivePassageInputBranch *branch,
    uint8_t *raw_direction) {
    if (!return_map_available(gs) || !branch || !raw_direction ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT ||
        gs->party_dir < DIR_NORTH || gs->party_dir > DIR_WEST) return false;
    unsigned direction = captive_raw_direction(gs->party_dir);
    uint16_t position = (uint16_t)((gs->party_y << 8) | gs->party_x);
    uint16_t forward;
    if (!captive_landing_event_forward_position((uint8_t)gs->party_x,
            (uint8_t)gs->party_y, direction, &forward) ||
        (forward & 255u) >= MAP_WIDTH || (forward >> 8u) >= MAP_HEIGHT) return false;
    const MapCell *origin = &gs->levels[0].cells[gs->party_y][gs->party_x];
    const MapCell *target = &gs->levels[0].cells[forward >> 8u][forward & 255u];
    uint8_t source = (uint8_t)((origin->captive_code & 0x7fu) | (origin->flags & 0x80u));
    uint8_t raw = (uint8_t)((target->captive_code & 0x7fu) | (target->flags & 0x80u));
    const CaptivePassageRecord *records = gs->captive_runtime.passages;
    bool both = true;
    for (unsigned i = 0u; i < 4u; ++i) both = both && records[i].active == 1u;
    bool equal = true;
    if ((raw & 0x7fu) > 0x17u && !latched && !both && command == 0x1eu) {
        uint16_t mode = gs->captive_gm_cx == 2u ? 1u :
                        gs->captive_gm_cx == 6u ? 2u : 3u;
        if (!captive_spawn_passage_probe_equal(source, raw, (uint8_t)direction,
                forward, mode, &gs->captive_step_records, &equal)) return false;
    }
    *branch = captive_landing_passage_input(raw, canvas_x, (uint8_t)direction,
        latched, command, both, equal, raw_direction);
    if (*branch == CAPTIVE_PASSAGE_INPUT_ALLOCATE ||
        *branch == CAPTIVE_PASSAGE_INPUT_MARK) {
        uint8_t *cell = passage_live_cell(gs, forward);
        uint8_t previous = *cell;
        if (*branch == CAPTIVE_PASSAGE_INPUT_MARK) {
            /* 6E37 sets bit 1 on the forward cell before the redraw. */
            *cell |= 2u;
        } else {
            (void)captive_landing_passage_allocate(gs->captive_runtime.passages,
                position, (uint8_t)direction, (uint8_t)(previous & 0x7eu), cell);
        }
        if (*cell != previous) {
            MapCell *target = &gs->levels[0].cells[forward >> 8u][forward & 255u];
            uint8_t terrain = *cell & 0x7fu;
            target->type = captive_is_door_code(terrain) ? CELL_DOOR :
                captive_gm_output_cell_is_blocked(terrain) ? CELL_WALL : CELL_FLOOR;
            target->captive_iris_index = 0u;
            gs->captive_runtime.map_carved = true;
        }
    }
    return true;
}

bool game_state_captive_passage_click(GameState *gs, int x, int y) {
    if (!return_map_available(gs) || gs->mode != STATE_GAME || gs->paused ||
        gs->map_overlay || gs->captive_gm_cx != 0u || x < 0 || x > 319 ||
        y < 0 || y > 151 || gs->party_dir < DIR_NORTH || gs->party_dir > DIR_WEST)
        return false;
    if (y >= 0x8a) {
        if (gs->captive_runtime.passage_command != 0x1eu) return false;
        CaptivePassageInputBranch branch;
        uint8_t direction = 0xfeu;
        if (!game_state_captive_passage_command(gs, (uint16_t)x, 0x1eu, false,
                                                 &branch, &direction)) return false;
        gs->captive_runtime.passage_command = 0u;
        return true;
    }
    if (gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT) return false;
    uint16_t forward;
    if (!captive_landing_event_forward_position((uint8_t)gs->party_x,
            (uint8_t)gs->party_y, captive_raw_direction(gs->party_dir), &forward) ||
        (forward & 255u) >= MAP_WIDTH || (forward >> 8u) >= MAP_HEIGHT) return false;
    const MapCell *cell = &gs->levels[0].cells[forward >> 8u][forward & 255u];
    uint8_t selected;
    bool active = gs->party_x || gs->party_y || gs->party_dir != DIR_NORTH;
    if (!captive_landing_passage_select((uint16_t)x, cell->captive_code, active,
            gs->captive_runtime.passage_command, forward,
            gs->captive_runtime.passages, &selected)) return false;
    uint8_t *terrain = passage_live_cell(gs, forward);
    uint8_t previous = *terrain;
    if (!captive_landing_passage_select_commit(gs->captive_runtime.passages,
                                                forward, terrain)) return false;
    if (*terrain != previous) {
        MapCell *target = &gs->levels[0].cells[forward >> 8u][forward & 255u];
        uint8_t code = *terrain & 0x7fu;
        target->type = captive_is_door_code(code) ? CELL_DOOR :
            captive_gm_output_cell_is_blocked(code) ? CELL_WALL : CELL_FLOOR;
        gs->captive_runtime.map_carved = true;
    }
    gs->captive_runtime.passage_command = selected;
    return true;
}

bool game_state_captive_redraw_passage_at_party(GameState *gs, uint8_t source,
    uint8_t selector) {
    if (!return_map_available(gs) || gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT) return false;
    uint16_t position = (uint16_t)((gs->party_y << 8u) | gs->party_x);
    bool opened;
    if (!game_state_captive_return_view_open(gs, position, &opened) || !opened)
        return false;
    uint8_t ordinal = captive_landing_passage_ordinal(gs->captive_gm_ax,
        (uint8_t)(gs->captive_runtime.schedule.clock.random_word >> 8u), 0u);
    if (!queue_passage_ordinal_values(gs, position, source, selector, ordinal))
        return false;
    CaptivePassageContinuation next;
    uint8_t *cell = passage_live_cell(gs, position);
    for (unsigned i = 0u; i < 4u && captive_landing_passage_continue(position,
            true, 0u, 0u, gs->captive_runtime.passages, cell, &next); ++i)
        if (!queue_passage_ordinal_values(gs, position, source, selector, next.ordinal))
            return false;
    return true;
}

bool game_state_captive_return_view_open_with_placement(GameState *gs, uint16_t target,
    const uint8_t *module, size_t size, bool *opened) {
    const size_t data = 0x0e3fu * 16u;
    if (!module || size <= data + 0x9c72u || !opened || !return_map_available(gs) ||
        (target & 255u) >= MAP_WIDTH || (target >> 8u) >= MAP_HEIGHT) return false;
    if (!game_state_captive_return_view_open(gs, target, opened)) return false;
    return !*opened || queue_passage_placement(gs, target, module, size, 0u,
                                              passage_live_cell(gs, target));
}

bool game_state_captive_redraw_party_cell(GameState *gs, const uint8_t *module, size_t size) {
    if (!return_map_available(gs) || gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT) return false;
    MapCell *cell = &gs->levels[0].cells[gs->party_y][gs->party_x];
    if ((cell->captive_code & 0x7eu) == 0x22u) {
        /* 71B1 enters 98E8 directly for a passage, leaving 929B unchanged. */
        if (!module || size <= 0x0e3fu * 16u + 0x9c72u) return false;
        size_t data = 0x0e3fu * 16u;
        return game_state_captive_redraw_passage_at_party(gs, module[data + 0x9c71u],
                                                         module[data + 0x9c72u]);
    }
    uint8_t before = cell->captive_code;
    cell->captive_code = captive_landing_redraw_cell(before);
    if (cell->captive_code != before) gs->captive_runtime.map_carved = true;
    return true;
}

CaptiveNavigationReturnStep game_state_captive_return_map_step(GameState *gs,
    const uint8_t aux_tail[32], const uint16_t directions[12],
    const uint8_t quadrant[16], const uint16_t special[8], uint16_t *position) {
    if (!return_map_available(gs) || !position) return CAPTIVE_RETURN_STEP_INVALID;
    unsigned at = (*position >> 8u) * 64u + (*position & 255u);
    if (!aux_tail && at + 32u >= 2048u) return CAPTIVE_RETURN_STEP_INVALID;
    uint8_t map[2048], aux[2080];
    return_map_read(gs, map);
    for (unsigned i = 0u; i < 2048u; ++i)
        aux[i] = gs->levels[0].cells[i / 64u][i % 64u].captive_aux;
    if (aux_tail) memcpy(aux + 2048u, aux_tail, 32u);
    else memset(aux + 2048u, 0, 32u);
    uint16_t next = *position;
    CaptiveNavigationReturnStep result = captive_navigation_return_map_step(map,
        sizeof(map), aux, sizeof(aux), directions, quadrant, special, &next);
    if (result == CAPTIVE_RETURN_STEP_MOVED) {
        if ((next & 255u) >= 64u || (next >> 8u) >= 32u)
            return CAPTIVE_RETURN_STEP_INVALID;
        return_map_commit(gs, map);
        *position = next;
    }
    return result;
}

bool captive_dungeon_sync_actor_motion(CreatureList *actors, uint16_t from,
                                       uint16_t to, uint16_t group_offset, uint8_t species) {
    if (!group_offset || !actors || actors->num_creatures < 0 || actors->num_creatures > MAX_CREATURES ||
        (from & 255u) >= MAP_WIDTH || (from >> 8u) >= MAP_HEIGHT ||
        (to & 255u) >= MAP_WIDTH || (to >> 8u) >= MAP_HEIGHT) return false;
    int match = -1;
    for (int i = 0; i < actors->num_creatures; ++i) {
        const Creature *actor = &actors->creatures[i];
        if (!actor->active || actor->level != 0) continue;
        if (actor->captive_group_offset == group_offset) {
            if (actor->x != (from & 255u) || actor->y != (from >> 8u) ||
                (unsigned)actor->type != species) return false;
            if (match >= 0) return false;
            match = i;
        }
    }
    if (match < 0) return true;
    for (int i = 0; i < actors->num_creatures; ++i) {
        const Creature *actor = &actors->creatures[i];
        if (i != match && actor->active && actor->level == 0 &&
            actor->x == (to & 255u) && actor->y == (to >> 8u)) return false;
    }
    actors->creatures[match].x = to & 255u;
    actors->creatures[match].y = to >> 8u;
    return true;
}

bool captive_dungeon_sync_group_motion(CreatureList *actors, const CaptiveDungeonSchedule *schedule,
                              uint16_t from, uint16_t to, uint16_t offset) {
    CaptiveGmSpawnGroup group;
    uint8_t first_species;
    if (!actors || !schedule || !offset ||
        !captive_dungeon_schedule_group_at(schedule, offset, &group, &first_species) ||
        actors->num_creatures < 0 || actors->num_creatures > MAX_CREATURES ||
        (from & 255u) >= MAP_WIDTH || (from >> 8u) >= MAP_HEIGHT ||
        (to & 255u) >= MAP_WIDTH || (to >> 8u) >= MAP_HEIGHT) return false;
    uint8_t retired[511u];
    if (!captive_dungeon_schedule_retired_instances(schedule, offset, retired, sizeof(retired)))
        return false;
    for (int i = 0; i < actors->num_creatures; ++i) {
        const Creature *actor = &actors->creatures[i];
        if (!actor->active || actor->level != 0) continue;
        if (actor->captive_group_offset == offset) {
            uint8_t species;
            if (actor->captive_group_instance >= group.instance_count ||
                retired[actor->captive_group_instance] ||
                actor->x != (from & 255u) || actor->y != (from >> 8u) ||
                !captive_dungeon_schedule_instance_species(schedule, offset,
                    actor->captive_group_instance, &species) || species != (unsigned)actor->type)
                return false;
            for (int j = 0; j < i; ++j)
                if (actors->creatures[j].active && actors->creatures[j].level == 0 &&
                    actors->creatures[j].captive_group_offset == offset &&
                    actors->creatures[j].captive_group_instance == actor->captive_group_instance)
                    return false;
        }
    }
    bool moving = false;
    for (int i = 0; i < actors->num_creatures; ++i)
        if (actors->creatures[i].active && actors->creatures[i].level == 0 &&
            actors->creatures[i].captive_group_offset == offset) moving = true;
    if (!moving) return true;
    for (int i = 0; i < actors->num_creatures; ++i) {
        const Creature *actor = &actors->creatures[i];
        if (actor->active && actor->level == 0 && actor->captive_group_offset != offset &&
            actor->x == (to & 255u) && actor->y == (to >> 8u)) {
            /* The native map marker controls movement. A scheduled actor can
             * remain in a cell after that marker has been cleared. */
            CaptiveGmSpawnGroup other;
            uint8_t species;
            if (!actor->captive_group_offset ||
                !captive_dungeon_schedule_group_at(schedule, actor->captive_group_offset,
                    &other, &species) || other.packed_position != to ||
                !captive_dungeon_schedule_instance_species(schedule, actor->captive_group_offset,
                    actor->captive_group_instance, &species) || species != (unsigned)actor->type)
                return false;
        }
    }
    for (int i = 0; i < actors->num_creatures; ++i) {
        Creature *actor = &actors->creatures[i];
        if (actor->active && actor->level == 0 && actor->captive_group_offset == offset) {
            actor->x = to & 255u;
            actor->y = to >> 8u;
        }
    }
    return true;
}

static void captive_bridge_commit_map(GameState *gs, const CaptiveDungeonBridge *bridge) {
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x) {
            MapCell *cell = &gs->levels[0].cells[y][x];
            uint8_t live = bridge->map[(size_t)y * MAP_WIDTH + x];
            /* 74A5 clears bit zero for these redraw families. Preserve
             * occupancy and synchronize the terrain used by collision/save. */
            unsigned family = cell->captive_code & 0x7eu;
            bool redraw_bit = family == 0x1eu || family == 0x20u ||
                family == 0x24u || family == 0x26u || family == 0x28u ||
                family == 0x34u || family == 0x36u || family == 0x60u;
            if (redraw_bit && (cell->captive_code & 1u) &&
                (live & 0x7fu) == ((cell->captive_code & 0x7fu) & 0x7eu)) {
                cell->captive_code &= 0xfeu;
                cell->type = captive_is_door_code(live) ? CELL_DOOR :
                    captive_gm_output_cell_is_blocked(live & 0x7fu) ? CELL_WALL : CELL_FLOOR;
                gs->captive_runtime.map_carved = true;
            } else if ((cell->captive_code & 0x7Eu) == 0x20u &&
                       (live & 0x7Eu) == 0x20u &&
                       ((cell->captive_code ^ live) & 1u)) {
                cell->captive_code = (uint8_t)((cell->captive_code & 0x80u) | (live & 0x7Fu));
                gs->captive_runtime.map_carved = true;
            } else if (captive_combat_drop_marks_tile(cell->captive_code) &&
                       !(cell->captive_code & 1u) &&
                       (live & 0x7fu) == ((cell->captive_code & 0x7fu) | 1u)) {
                cell->captive_code |= 1u;
                gs->captive_runtime.map_carved = true;
            } else if ((cell->captive_code & 0x7Eu) == 0x22u &&
                       (live & 0x7Eu) == 0x20u) {
                cell->captive_code = (uint8_t)((cell->captive_code & 0x80u) |
                                               (live & 0x7Fu));
                /* Keep the native collision and rendering type in sync with
                 * the newly opened raw passage. Preserve cell metadata. */
                cell->type = CELL_FLOOR;
                gs->captive_runtime.map_carved = true;
            } else if (((cell->captive_code & 0x7Fu) == 0x40u ||
                        (cell->captive_code & 0x7Fu) == 0x48u ||
                        (cell->captive_code & 0x7Fu) == 0x47u ||
                        (cell->captive_code & 0x7Fu) == 0x4Fu) &&
                       (live & 0x7Fu) == ((cell->captive_code & 0x7Fu) | 0x10u)) {
                cell->captive_code = (uint8_t)((cell->captive_code & 0x80u) | (live & 0x7Fu));
                cell->type = captive_is_door_code(live) ? CELL_DOOR :
                    captive_gm_output_cell_is_blocked(live & 0x7fu) ? CELL_WALL : CELL_FLOOR;
                gs->captive_runtime.map_carved = true;
            }
            cell->flags = (uint8_t)((cell->flags & 0x7Fu) | (live & 0x80u));
        }
}

typedef struct {
    const uint8_t *module;
    size_t module_size;
    Droid droids[4];
    CaptiveDungeonRuntime *runtime;
    CaptivePlacementParty *party;
} PlacementPartyHit;

/* 8933 calls 8C3D for each matching active droid. All writes here are
 * staged by the scan, including the component random stream. */
static bool placement_party_hit(void *context, uint8_t selector, uint16_t damage_word,
    CaptiveDeathRewards *rewards) {
    PlacementPartyHit *hit = context;
    uint8_t order[4], matches;
    const size_t scratch = 0x0e3fu * 16u + 0xa4c5u;
    if (!hit || !hit->module || !rewards || !captive_cappo_party_selection(hit->module, hit->module_size,
            hit->party->facing, hit->party->order, selector, hit->party->inactive_mask,
            order, &matches)) return false;
    unsigned count = 0u;
    for (unsigned i = 0u; i < 4u; ++i) if (matches & (1u << i)) ++count;
    if (!count) return false;
    uint16_t strength = (uint16_t)(captive_combat_scaled_damage(damage_word) / count) | 1u;
    for (unsigned i = 0u; i < 4u; ++i) {
        if (!(matches & (1u << i))) continue;
        Droid *d = &hit->droids[i];
        d->xp = rewards->party[i].xp;
        size_t block = scratch + captive_combat_scratch_offset((uint8_t)d->name[2],
                                                               (uint8_t)d->name[3]);
        if (block > hit->module_size || hit->module_size - block < 16u ||
            !combat_captive_apply_component_hit_pending(d, strength,
                &hit->runtime->combat_random, hit->module + block,
                &hit->runtime->forced_component_disable)) return false;
        rewards->party[i].xp = d->xp;
        if (d->captive_disabled) {
            hit->party->inactive_mask |= (uint8_t)(1u << i);
            rewards->party[i].inactive = 2u;
        }
    }
    return true;
}

/* Commit staged component changes before applying any earned level-ups.
 * Level-up handling can update other droids through disabled-party recovery. */
static void placement_commit_party(GameState *gs, const PlacementPartyHit *hit,
    const CaptiveDeathRewards *rewards, CreatureList *actors) {
    uint32_t previous_xp[4];
    bool newly_disabled = false;
    for (unsigned i = 0u; i < 4u; ++i) {
        previous_xp[i] = gs->droids[i].xp;
        newly_disabled |= !gs->droids[i].captive_disabled && hit->droids[i].captive_disabled;
        gs->droids[i] = hit->droids[i];
        gs->droids[i].xp = previous_xp[i];
    }
    for (unsigned i = 0u; i < 4u; ++i) {
        if (!rewards->party[i].inactive)
            combat_apply_kill_xp(gs, actors, &gs->droids[i], rewards->party[i].xp);
        else
            gs->droids[i].xp = rewards->party[i].xp;
    }
    if (newly_disabled) combat_captive_resolve_disabled(gs);
}

bool game_state_captive_return_view_open_with_effects(GameState *gs,
    const CaptiveDungeonBridge *bridge, uint16_t target, const uint8_t *module,
    size_t size, CreatureList *actors, bool *opened) {
    if (!return_map_available(gs) || !bridge || !bridge->initialized || !module ||
        !opened || gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT ||
        (target & 255u) >= MAP_WIDTH || (target >> 8u) >= MAP_HEIGHT)
        return false;
    uint8_t map[MAP_WIDTH * MAP_HEIGHT];
    return_map_read(gs, map);
    unsigned at = (target >> 8u) * MAP_WIDTH + (target & 255u);
    *opened = (map[at] & 0x7eu) == 0x22u;
    if (!*opened) return true;

    CaptiveDungeonRuntime staged = gs->captive_runtime;
    CaptiveStepRecords records = gs->captive_step_records;
    CreatureList staged_actors;
    if (actors) staged_actors = *actors;
    CaptiveDeathRewards rewards = {.kills = staged.schedule.death_count,
                                   .return_result = staged.return_result};
    CaptivePlacementParty party = {
        .position = (uint16_t)((gs->party_y << 8) | gs->party_x),
        .facing = captive_raw_direction(gs->party_dir)
    };
    memcpy(party.order, gs->captive_party_order, sizeof(party.order));
    for (unsigned i = 0u; i < 4u; ++i) {
        const Droid *d = &gs->droids[i];
        bool active = !d->captive_disabled && (d->hp_max > 0 ? d->hp > 0 : d->chip_installed);
        rewards.party[i] = (CaptiveDeathPartySlot){d->xp, active ? 0u : 2u,
                                                   d->character_values[2]};
        if (!active) party.inactive_mask |= (uint8_t)(1u << i);
    }
    PlacementPartyHit hit = {.module = module, .module_size = size, .runtime = &staged,
                             .party = &party};
    memcpy(hit.droids, gs->droids, sizeof(hit.droids));
    CaptivePlacementPassages effects = {
        .records = staged.passages, .depth = gs->captive_gm_ax,
        .random_high = (uint8_t)(staged.schedule.clock.random_word >> 8u),
        .groups = staged.schedule.records, .groups_size = staged.schedule.size,
        .dispatch_state = &staged.dispatch_state, .selector_random = &staged.selector_random,
        .effect_random = &staged.effect_random, .feedback = &staged.group_feedback,
        .schedule = &staged.schedule, .death_rewards = &rewards,
        .remove_instance = captive_dungeon_schedule_remove_instance,
        .redraw_records = &records, .redraw_tables = bridge->work.b, .redraw_party = &party,
        .special_selector_mode = &staged.special_selector_mode,
        .party_hit = placement_party_hit, .party_hit_context = &hit
    };
    if (!captive_cappo_redraw_passage(&staged.slots, target, module, size, map,
                                      &party, &effects) ||
        (actors && !combat_rebind_captive_actors(&staged_actors,
            &gs->captive_runtime.schedule, &staged.schedule))) return false;
    if (actors) for (int i = 0; i < staged_actors.num_creatures; ++i) {
        Creature *actor = &staged_actors.creatures[i];
        uint8_t species;
        uint16_t hp;
        if (actor->active && actor->captive_group_offset &&
            captive_dungeon_schedule_instance_stats(&staged.schedule, actor->captive_group_offset,
                actor->captive_group_instance, &species, &hp) &&
            species == (unsigned)actor->type && hp < actor->hp) actor->hp = hp;
    }
    staged.return_result = rewards.return_result;
    gs->captive_runtime = staged;
    gs->captive_step_records = records;
    return_map_commit(gs, map);
    if (actors) *actors = staged_actors;
    placement_commit_party(gs, &hit, &rewards, actors);
    return true;
}

static CaptiveDungeonBridgeResult scan_with_actors(GameState *gs,
    CaptiveDungeonBridge *bridge, const uint8_t *module, size_t module_size,
    uint8_t source_high, CaptiveDungeonRuntimeStep *step, CreatureList *actors,
    bool rollback_event, bool apply_passage_effects) {
    if (!gs || !bridge || !module || !step || gs->game_type != GAME_CAPTIVE ||
        gs->captive_runtime_active != 1u || gs->num_levels != 1 ||
        gs->current_level != 0 || gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT ||
        gs->captive_runtime.event_pending) return CAPTIVE_BRIDGE_INVALID;
    uint16_t params[] = {gs->captive_gm_ax, gs->captive_gm_bx,
                         gs->captive_gm_cx, gs->captive_gm_dx};
    if (!bridge->initialized || memcmp(params, bridge->params, sizeof(params))) {
        captive_gm_generate(&bridge->work, params[0], params[1], params[2], params[3]);
        memcpy(bridge->params, params, sizeof(params));
        bridge->initialized = true;
    }
    for (int y = 0; y < MAP_HEIGHT; ++y) {
        for (int x = 0; x < MAP_WIDTH; ++x) {
            const MapCell *cell = &gs->levels[0].cells[y][x];
            size_t at = (size_t)y * MAP_WIDTH + x;
            bridge->map[at] = (uint8_t)((cell->captive_code & 0x7Fu) | (cell->flags & 0x80u));
            bridge->work.b[CAPTIVE_GM_SECOND_MAP + at] = cell->captive_aux;
        }
    }
    CaptiveDungeonRuntime original = gs->captive_runtime;
    CaptiveStepRecords staged_records = gs->captive_step_records;
    CreatureList staged;
    if (actors) staged = *actors;
    CaptiveDeathRewards rewards = {.kills = gs->captive_runtime.schedule.death_count,
                                   .return_result = gs->captive_runtime.return_result};
    PlacementPartyHit party_hit = {.module = module, .module_size = module_size,
                                    .runtime = &gs->captive_runtime};
    memcpy(party_hit.droids, gs->droids, sizeof(party_hit.droids));
    for (unsigned i = 0u; i < 4u; ++i) {
        const Droid *d = &gs->droids[i];
        bool active = !d->captive_disabled && (d->hp_max > 0 ? d->hp > 0 : d->chip_installed);
        rewards.party[i] = (CaptiveDeathPartySlot){d->xp, active ? 0u : 2u,
                                                   d->character_values[2]};
    }
    if (!gs->captive_runtime.schedule.scanning) {
        size_t offset;
        CaptivePlacementDeferredReason reason;
        CaptivePlacementFailureSnapshot snapshot;
        CaptivePlacementParty party = {
            .position = (uint16_t)(((unsigned)gs->party_y << 8u) | (unsigned)gs->party_x),
            .facing = captive_raw_direction(gs->party_dir)
        };
        memcpy(party.order, gs->captive_party_order, sizeof(party.order));
        for (unsigned i = 0u; i < 4u; ++i) {
            const Droid *droid = &gs->droids[i];
            bool active = !droid->captive_disabled &&
                (droid->hp_max > 0 ? droid->hp > 0 : droid->chip_installed);
            if (!active)
                party.inactive_mask |= (uint8_t)(1u << i);
        }
        CaptivePlacementPassages passages = {
            gs->captive_runtime.passages, gs->captive_gm_ax,
            (uint8_t)(gs->captive_runtime.schedule.clock.random_word >> 8u),
            gs->captive_runtime.schedule.valid ? gs->captive_runtime.schedule.records : NULL,
            gs->captive_runtime.schedule.size,
            &gs->captive_runtime.dispatch_state,
            &gs->captive_runtime.selector_random,
            &gs->captive_runtime.effect_random,
            &gs->captive_runtime.group_feedback,
            &gs->captive_runtime.schedule, &rewards, NULL,
            captive_dungeon_schedule_remove_instance
        };
        passages.redraw_tables = bridge->work.b;
        passages.special_selector_mode = &gs->captive_runtime.special_selector_mode;
        party_hit.party = &party;
        passages.party_hit = placement_party_hit;
        passages.party_hit_context = &party_hit;
        if (!captive_cappo_placement_expire_pass_with_passages(&gs->captive_runtime.slots,
                gs->captive_runtime.placement_gate, &offset, module, module_size,
                bridge->map, sizeof(bridge->map),
                gs->captive_gm_cx == 2u ? 1u : gs->captive_gm_cx == 6u ? 2u : 3u,
                &staged_records, &reason, &snapshot,
                &party, &passages)) {
            /* The pass is atomic. Keep the last safe state available for
             * saving until this external placement effect is implemented. */
            memset(step, 0, sizeof(*step));
            step->placement_deferred = true;
            step->deferred_placement_offset = offset;
            step->deferred_placement_reason = reason;
            step->placement_snapshot = snapshot;
            gs->captive_runtime = original;
            return CAPTIVE_BRIDGE_EVENT;
        }
        if (!captive_dungeon_runtime_begin(&gs->captive_runtime)) {
            gs->captive_runtime = original;
            return CAPTIVE_BRIDGE_INVALID;
        }
        if (actors && original.schedule.size != gs->captive_runtime.schedule.size &&
            !combat_rebind_captive_actors(&staged, &original.schedule,
                                          &gs->captive_runtime.schedule)) {
            gs->captive_runtime = original;
            return CAPTIVE_BRIDGE_INVALID;
        }
        gs->captive_runtime.return_result = rewards.return_result;
        /* Placement damage changes the schedule before the group scan.
         * Reflect it in already materialized actors without healing them. */
        if (actors) for (int i = 0; i < staged.num_creatures && i < MAX_CREATURES; ++i) {
            Creature *actor = &staged.creatures[i];
            uint8_t species;
            uint16_t hp;
            if (actor->active && actor->captive_group_offset &&
                captive_dungeon_schedule_instance_stats(&gs->captive_runtime.schedule,
                    actor->captive_group_offset, actor->captive_group_instance, &species, &hp) &&
                species == (unsigned)actor->type && hp < actor->hp)
                actor->hp = hp;
        }
    }
    CaptiveDungeonBridgeResult result;
    for (;;) {
        CaptiveDungeonRuntimeResult next = captive_dungeon_runtime_next(
            &gs->captive_runtime, module, module_size, &bridge->work, bridge->map,
            sizeof(bridge->map), (uint8_t)gs->party_x, (uint8_t)gs->party_y,
            source_high, &staged_records, bridge->instances,
            sizeof(bridge->instances) / sizeof(bridge->instances[0]), step, gs->captive_gm_cx == 2u ? 1u : gs->captive_gm_cx == 6u ? 2u : 3u);
        if (next == CAPTIVE_RUNTIME_INVALID) {
            gs->captive_runtime = original;
            return CAPTIVE_BRIDGE_INVALID;
        }
        if (actors && next != CAPTIVE_RUNTIME_DONE && step->has_motion &&
            step->motion.action == CAPTIVE_SPAWN_MOVED) {
            if (!captive_dungeon_sync_group_motion(&staged, &gs->captive_runtime.schedule, step->previous_position,
                    step->group.packed_position, step->group.record_offset) ||
                !combat_materialize_captive_group(&staged, &gs->captive_runtime.schedule,
                                                   step->group.record_offset)) {
                gs->captive_runtime = original;
                return CAPTIVE_BRIDGE_INVALID;
            }
        }
        /* A stationary group can also become relevant after the initial
         * import. Reconcile only after CAPPO accepted a placement-ring
         * write, so rejected and special-only placements do not create
         * actors merely because their records were scanned. */
        if (actors && next == CAPTIVE_RUNTIME_GROUP &&
            step->dispatch.boundary == CAPTIVE_SPAWN_PLACE && step->writes.written &&
            !combat_materialize_captive_group(&staged, &gs->captive_runtime.schedule,
                                               step->group.record_offset)) {
            gs->captive_runtime = original;
            return CAPTIVE_BRIDGE_INVALID;
        }
        if (next == CAPTIVE_RUNTIME_DONE) { result = CAPTIVE_BRIDGE_DONE; break; }
        if (next == CAPTIVE_RUNTIME_EVENT) {
            /* CAPPO 9853 changes a 0x22/0x23 passage cell to 0x20/0x21
             * before its redraw. Apply it to the staged map so later groups
             * in this scan see the change. Other effects remain pending. */
            if (apply_passage_effects && step->has_special &&
                step->special.action == CAPTIVE_SPECIAL_EFFECT_THEN_FINALIZE) {
                unsigned x = step->special.position & 255u;
                unsigned y = step->special.position >> 8u;
                if (x >= MAP_WIDTH || y >= MAP_HEIGHT) {
                    gs->captive_runtime = original;
                    return CAPTIVE_BRIDGE_INVALID;
                }
                size_t at = (size_t)y * MAP_WIDTH + x;
                if (!module || module_size <= 0x0e3fu * 16u + 0x9c72u) {
                    gs->captive_runtime = original;
                    return CAPTIVE_BRIDGE_INVALID;
                }
                if ((bridge->map[at] & 0x7Eu) != 0x22u ||
                    step->special.cell != (uint8_t)(bridge->map[at] - 2u) ||
                    !captive_dungeon_runtime_acknowledge(&gs->captive_runtime)) {
                    gs->captive_runtime = original;
                    return CAPTIVE_BRIDGE_INVALID;
                }
                uint8_t opened_cell = step->special.cell;
                if (!queue_passage_placement(gs, step->special.position, module, module_size,
                                             0u, &opened_cell)) {
                    gs->captive_runtime = original;
                    return CAPTIVE_BRIDGE_INVALID;
                }
                bridge->map[at] = opened_cell;
                continue;
            }
            if (rollback_event) {
                gs->captive_runtime = original;
                return CAPTIVE_BRIDGE_EVENT;
            }
            result = CAPTIVE_BRIDGE_EVENT;
            break;
        }
    }
    captive_bridge_commit_map(gs, bridge);
    if (actors) *actors = staged;
    placement_commit_party(gs, &party_hit, &rewards, actors);
    gs->captive_step_records = staged_records;
    return result;
}

CaptiveDungeonBridgeResult game_state_captive_runtime_scan_with_actors(GameState *gs,
    CaptiveDungeonBridge *bridge, const uint8_t *module, size_t module_size,
    uint8_t source_high, CaptiveDungeonRuntimeStep *step, CreatureList *actors) {
    return scan_with_actors(gs, bridge, module, module_size, source_high, step, actors, false, false);
}

CaptiveDungeonBridgeResult game_state_captive_runtime_scan_recoverable(GameState *gs,
    CaptiveDungeonBridge *bridge, const uint8_t *module, size_t module_size,
    uint8_t source_high, CaptiveDungeonRuntimeStep *step, CreatureList *actors) {
    return scan_with_actors(gs, bridge, module, module_size, source_high, step, actors, true, false);
}

CaptiveDungeonBridgeResult game_state_captive_runtime_scan(GameState *gs,
    CaptiveDungeonBridge *bridge, const uint8_t *module, size_t module_size,
    uint8_t source_high, CaptiveDungeonRuntimeStep *step) {
    return game_state_captive_runtime_scan_with_actors(gs, bridge, module,
        module_size, source_high, step, NULL);
}

/* Stage the 5277/5354 effect together with its step record. */
static bool captive_bridge_step_special(GameState *gs, CaptiveDungeonBridge *bridge,
    const uint8_t *module, size_t size, unsigned index, CreatureList *actors) {
    CaptiveStepRecord *live = &gs->captive_step_records.code_50[index];
    uint16_t position = live->position;
    if (!module || position == UINT16_MAX) return false;
    CaptiveDungeonRuntime staged = gs->captive_runtime;
    CreatureList staged_actors;
    if (actors) staged_actors = *actors;
    CaptiveDeathRewards rewards = {.kills = staged.schedule.death_count,
                                   .return_result = staged.return_result};
    for (unsigned i = 0u; i < 4u; ++i) {
        const Droid *d = &gs->droids[i];
        bool active = !d->captive_disabled && (d->hp_max > 0 ? d->hp > 0 : d->chip_installed);
        rewards.party[i] = (CaptiveDeathPartySlot){d->xp, active ? 0u : 2u,
                                                   d->character_values[2]};
    }
    CaptivePlacementPassages p = {
        staged.passages, gs->captive_gm_ax,
        (uint8_t)(staged.schedule.clock.random_word >> 8u),
        staged.schedule.records, staged.schedule.size, &staged.dispatch_state,
        &staged.selector_random, &staged.effect_random, &staged.group_feedback,
        &staged.schedule, &rewards, &staged.slots, captive_dungeon_schedule_remove_instance,
        bridge->map, &gs->captive_step_records, bridge->work.b
    };
    p.special_selector_mode = &staged.special_selector_mode;
    CaptivePlacementParty party = {
        .position = (uint16_t)((gs->party_y << 8) | gs->party_x),
        .facing = captive_raw_direction(gs->party_dir)
    };
    memcpy(party.order, gs->captive_party_order, sizeof(party.order));
    for (unsigned i = 0u; i < 4u; ++i)
        if (rewards.party[i].inactive == 2u) party.inactive_mask |= (uint8_t)(1u << i);
    p.redraw_party = &party;
    PlacementPartyHit party_hit = {.module = module, .module_size = size, .runtime = &staged,
                                    .party = &party};
    memcpy(party_hit.droids, gs->droids, sizeof(party_hit.droids));
    p.party_hit = placement_party_hit;
    p.party_hit_context = &party_hit;
    uint8_t original_map[MAP_WIDTH * MAP_HEIGHT];
    memcpy(original_map, bridge->map, sizeof(original_map));
    int result;
    if (position == (uint16_t)((gs->party_y << 8) | gs->party_x)) {
        uint8_t order[4], matches;
        size_t selector_at = 0x0e3fu * 16u + 0x9c5fu;
        if (!module || size <= selector_at ||
            !captive_cappo_party_selection(module, size, party.facing, party.order,
                module[selector_at] & 15u, party.inactive_mask, order, &matches))
            return false;
        if (matches && !placement_party_hit(&party_hit, module[selector_at] & 15u, 0x1019u, &rewards))
            return false;
        /* 8933 returns zero after processing matches and FFFF otherwise. */
        staged.special_selector_mode = true;
        result = matches ? 1 : 0;
    } else result = captive_cappo_special_group(module, size, &p, position);
    if (result < 0 || (actors && !combat_rebind_captive_actors(
            &staged_actors, &gs->captive_runtime.schedule, &staged.schedule))) {
        memcpy(bridge->map, original_map, sizeof(original_map));
        return false;
    }
    if (actors) for (int i = 0; i < staged_actors.num_creatures; ++i) {
        Creature *actor = &staged_actors.creatures[i];
        uint8_t species;
        uint16_t hp;
        if (actor->active && actor->captive_group_offset &&
            captive_dungeon_schedule_instance_stats(&staged.schedule, actor->captive_group_offset,
                actor->captive_group_instance, &species, &hp) &&
            species == (unsigned)actor->type && hp < actor->hp) actor->hp = hp;
    }
    staged.return_result = rewards.return_result;
    staged.return_position = position;
    gs->captive_runtime = staged;
    live->flags &= 0xfdu;
    live->state = 0u;
    if (result) {
        ++live->state;
        live->flags = (uint8_t)((live->flags ^ 0x10u) | 0x20u);
    }
    captive_bridge_commit_map(gs, bridge);
    if (actors) *actors = staged_actors;
    placement_commit_party(gs, &party_hit, &rewards, actors);
    return true;
}

static CaptiveDungeonBridgeResult advance_tick_impl(GameState *gs,
    CaptiveDungeonBridge *bridge, const uint8_t *module, size_t module_size,
    uint8_t source_high, CaptiveDungeonRuntimeStep *step, CreatureList *actors) {
    if (!gs) return CAPTIVE_BRIDGE_INVALID;
    uint32_t tick = gs->tick;
    ++gs->tick;
    CaptiveDungeonBridgeResult result = scan_with_actors(
        gs, bridge, module, module_size, source_high, step, actors, true, true);
    if (result != CAPTIVE_BRIDGE_DONE) {
        gs->tick = tick;
    } else {
        /* CAPPO calls the placement scan at 42C6 before 63D7 increments
         * 5E8C. The scan's random latch must see the previous value. */
        ++gs->captive_runtime.schedule.clock.mode_word;
    }
    if (result == CAPTIVE_BRIDGE_DONE && gs->captive_step_records.valid) {
        for (unsigned i = 0; i < 4u; ++i) {
            CaptiveStepRecord *record = &gs->captive_step_records.code_50[i];
            unsigned x = record->position & 255u, y = record->position >> 8u;
            if (x < MAP_WIDTH && y < MAP_HEIGHT && record->flags != 0xFFu &&
                !(record->flags & 0x10u)) {
                MapCell *cell = &gs->levels[0].cells[y][x];
                uint8_t raw = (uint8_t)((cell->captive_code & 0x7Fu) | (cell->flags & 0x80u));
                if (record->state == 1u && (raw & 0x80u)) {
                    if (!captive_bridge_step_special(gs, bridge, module, module_size, i, actors))
                        return CAPTIVE_BRIDGE_INVALID;
                    continue;
                }
                uint8_t before = raw;
                uint16_t position = record->position;
                bool advanced = captive_step_record_50_countdown(record, &raw);
                if (advanced) gs->captive_runtime.return_position = position;
                if (advanced && raw != before) {
                    cell->captive_code = (uint8_t)((cell->captive_code & 0x80u) | (raw & 0x7Fu));
                    /* Expiring an opened iris clears bit 4. Keep its panel
                     * identity so it can be opened again after the timer. */
                    if (cell->captive_iris_index && cell->captive_iris_index <= 24u &&
                        (captive_iris_is_open(cell->type) || captive_iris_is_locked(cell->type)) &&
                        ((raw & 0x7fu) == 0x44u || (raw & 0x7fu) == 0x4cu)) {
                        if (captive_iris_is_open(cell->type)) cell->type = CELL_IRIS_LOCKED_0;
                    }
                    else cell->type = captive_is_door_code(raw) ? CELL_DOOR :
                        captive_gm_output_cell_is_blocked(raw & 0x7fu) ? CELL_WALL : CELL_FLOOR;
                    gs->captive_runtime.map_carved = true;
                }
            } else captive_step_record_50_idle_tick(record);
        }
        /* 50A2 visits the 50h bank first, then 50BCh visits the 1Bh bank.
         * Both can write the shared position at 5E95. */
        for (unsigned i = 0; i < 4u; ++i) {
            CaptiveStepRecord *record = &gs->captive_step_records.code_1b[i];
            unsigned x = record->position & 255u, y = record->position >> 8u;
            if (x < MAP_WIDTH && y < MAP_HEIGHT && (record->flags & 0x10u)) {
                uint8_t raw = (uint8_t)(gs->levels[0].cells[y][x].flags & 0x80u);
                (void)captive_step_record_1b_countdown(record, raw,
                    &gs->captive_runtime.return_position);
            } else captive_step_record_idle_tick(record);
        }
    }
    return result;
}

CaptiveDungeonBridgeResult game_state_captive_runtime_advance_tick(GameState *gs,
    CaptiveDungeonBridge *bridge, const uint8_t *module, size_t module_size,
    uint8_t source_high, CaptiveDungeonRuntimeStep *step, CreatureList *actors) {
    /* A state-1 record can invoke a compound damage or redraw continuation
     * after the scan has already changed the world. Stage that whole tick so
     * a failed continuation cannot leave a partially advanced checkpoint. */
    bool may_need_special = false;
    if (gs && gs->captive_step_records.valid) {
        for (unsigned i = 0u; i < 4u; ++i) {
            const CaptiveStepRecord *record = &gs->captive_step_records.code_50[i];
            if (record->state == 1u && record->flags != 0xffu && !(record->flags & 0x10u) &&
                (record->position & 255u) < MAP_WIDTH && (record->position >> 8u) < MAP_HEIGHT)
                may_need_special = true;
        }
    }
    if (!may_need_special)
        return advance_tick_impl(gs, bridge, module, module_size, source_high, step, actors);
    if (!bridge || !step) return CAPTIVE_BRIDGE_INVALID;
    GameState *next = malloc(sizeof(*next));
    CaptiveDungeonBridge *workspace = malloc(sizeof(*workspace));
    CreatureList *moving = actors ? malloc(sizeof(*moving)) : NULL;
    if (!next || !workspace || (actors && !moving)) {
        free(next); free(workspace); free(moving);
        return CAPTIVE_BRIDGE_INVALID;
    }
    *next = *gs;
    *workspace = *bridge;
    if (actors) *moving = *actors;
    CaptiveDungeonBridgeResult result = advance_tick_impl(next, workspace, module,
        module_size, source_high, step, moving);
    if (result == CAPTIVE_BRIDGE_DONE) {
        *gs = *next;
        *bridge = *workspace;
        if (actors) *actors = *moving;
    } else if (result == CAPTIVE_BRIDGE_INVALID) {
        memset(step, 0, sizeof(*step));
    }
    free(next); free(workspace); free(moving);
    return result;
}
