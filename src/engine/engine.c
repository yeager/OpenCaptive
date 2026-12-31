#include "captive_probe_slots.h"
#include "captive_direction.h"
#include "captive_landing_event.h"
#include "game_state.h"
#include "captive_power_recovery.h"
#include "captive_data.h"
#include "map_gen.h"
#include "captive_dos_map_load.h"
#include "captive_dos_map.h"
#include "captive_gm_translate.h"
#include "captive_iris.h"
#include "captive_navigation.h"
#include "captive_combat_math.h"
#include "captive_components.h"
#include "captive_map_reveal.h"
#include "inventory.h"
#include "captive_carried_items.h"
#include <stdlib.h>
#include <string.h>

static void captive_reveal_auxiliary(DungeonLevel *level, int x, int y) {
    if (!level || x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT) return;
    const MapCell *cell = &level->cells[y][x];
    /* CAPPO uses the live cell code, even when GM provenance is unknown. */
    unsigned indices[5];
    unsigned count = captive_map_reveal_indices(x, y, cell->captive_code, indices);
    for (unsigned i = 0; i < count; ++i)
        level->cells[indices[i] / MAP_WIDTH][indices[i] % MAP_WIDTH].captive_aux |= 0x80u;
}

static void mark_gm_source_unknown(DungeonLevel *level) {
    if (!level) return;
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x) {
            level->cells[y][x].gm_source_type = UINT16_MAX;
            level->cells[y][x].gm_selector = UINT16_MAX;
        }
}

static void mark_gm_source_unknown_levels(DungeonLevel *levels, int count) {
    if (!levels || count < 0 || count > MAX_LEVELS) return;
    for (int i = 0; i < count; ++i)
        mark_gm_source_unknown(&levels[i]);
}

void game_state_init(GameState *gs, GameType type, int mission) {
    if (!gs) return;
    if (mission < 1) mission = 1;
    memset(gs, 0, sizeof(*gs));
    gs->captive_setup_x = gs->captive_setup_y = -1;
    mark_gm_source_unknown_levels(gs->levels, MAX_LEVELS);
    gs->game_type = type;
    gs->mode = STATE_MENU;
    gs->mission = mission;
    gs->captive_discovery_mask = 1u;
    gs->captive_ship_x_16_16 = gs->captive_ship_y_16_16 = 0x00008000u;
    gs->captive_ship_heading = 0x0040u;
    gs->base_id = 0;
    gs->selected_droid = 0;
    for (unsigned i = 0u; i < 4u; ++i) gs->captive_party_order[i] = (uint8_t)i;
    if (type == GAME_CAPTIVE) {
        /* CAPPO initializes DS:8DBD..8DC0 to 3,2,1,0. These are
         * record indices in display order, and remain reorderable. */
        for (unsigned i = 0u; i < 4u; ++i)
            gs->captive_party_order[i] = (uint8_t)(3u - i);
        gs->selected_droid = gs->captive_party_order[0];
    }
    gs->party_dir = DIR_NORTH;
    gs->gold = 100;

    /* Each original starting droid carries its own droid chip. The native
     * panel connects it and assigns the name. Health and body mappings
     * remain unresolved. Starting energy is applied by the CAPPO loader. */
    if (type == GAME_CAPTIVE) {
        for (int i = 0; i < 4; ++i)
            gs->droids[i].items[0] = ITEM_ID_DROID_CHIP;
    }
    if (type == GAME_LIBERATION) {
        uint32_t name_seed = 0;
        for (int i = 0; i < 4; i++) {
            captive_generate_name(&name_seed, gs->droids[i].name,
                                  sizeof(gs->droids[i].name));
            gs->droids[i].hp = 100;
            gs->droids[i].hp_max = 100;
            gs->droids[i].energy = 100;
            gs->droids[i].energy_max = 100;
            gs->droids[i].xp = 1024;
            /* Liberation keeps its existing app-side compatibility party. */
            gs->droids[i].weapons[0] = 13;
            gs->droids[i].weapon_damage = 0x2104;
            for (int p = 0; p < 6; p++) {
                gs->droids[i].body_parts[p] = (uint8_t)(p + 1);
                gs->droids[i].body_part_hp[p] = 255;
            }
        }
    }
}

bool game_state_new_mission(GameState *gs, int mission) {
    if (!gs) return false;
    if (mission < 1) mission = 1;
    uint32_t seed = (uint32_t)((uint64_t)(mission - 1) * UINT64_C(11) +
                               (uint64_t)(int64_t)gs->base_id);
    /* Let the seeded implementation commit mission metadata only after its
     * temporary dungeon allocation succeeds.  Updating these fields here
     * would reintroduce a partially changed state on allocation failure. */
    return game_state_new_mission_seeded(gs, mission, seed);
}

bool game_state_new_mission_seeded(GameState *gs, int mission, uint32_t seed) {
    if (!gs) return false;
    if (mission < 1) mission = 1;

    // Architect creates one flattened 64x32 base whose 16x8 sections are
    // connected by stairs and elevators.  map_generate_base exposes those
    // logical floors through levels[] for the current game-state API.
    int base_levels = 0;
    /* map_generate_base() may legally emit MAX_LEVELS logical floors even
       though only MAX_LEVELS - 1 can be copied after the exterior level. */
    /* A DungeonLevel contains the complete 64x32 map.  Keeping all possible
       base levels automatic here overflows the default Windows thread stack
       even though the caller only needs the copied levels below. */
    DungeonLevel *base_buf = calloc(MAX_LEVELS, sizeof(*base_buf));
    if (!base_buf) return false;
    map_generate_base(base_buf, &base_levels, seed);
    mark_gm_source_unknown_levels(base_buf, MAX_LEVELS);

    /* Do not partially replace the active mission before the temporary map
       storage exists.  If allocation fails, callers must retain a coherent
       old game state rather than seeing the new mission header over its old
       dungeon. */
    gs->mission = mission;
    gs->mission_seed = seed;
    memset(&gs->captive_navigation_snapshot, 0, sizeof(gs->captive_navigation_snapshot));
    gs->captive_runtime_active = 0u;
    gs->captive_floor_component_count = 0u;
    memset(&gs->captive_runtime, 0, sizeof(gs->captive_runtime));
    gs->captive_gm_ax = 0;
    gs->captive_gm_bx = 0;
    gs->captive_gm_cx = 0;
    gs->captive_gm_dx = 0;
    gs->captive_setup_x = gs->captive_setup_y = -1;
    gs->current_level = 0;

    /* Find base entrance x on floor 0 row 0 */
    int entrance_x = MAP_WIDTH / 2;
    for (int x = 0; x < MAP_WIDTH; x++) {
        if (base_buf[0].cells[0][x].type != CELL_WALL) {
            entrance_x = x;
            break;
        }
    }

    /* Exterior landing zone is level 0; base levels follow */
    map_generate_exterior(&gs->levels[0], entrance_x, gs->mission_seed);
    mark_gm_source_unknown(&gs->levels[0]);
    for (int i = 0; i < base_levels && i + 1 < MAX_LEVELS; i++)
        gs->levels[i + 1] = base_buf[i];
    free(base_buf);
    gs->num_levels = (base_levels + 1 <= MAX_LEVELS) ? base_levels + 1 : MAX_LEVELS;

    /* Place a STAIRS_UP at the base entrance so the exterior connects back */
    if (gs->num_levels > 1) {
        for (int x = 0; x < MAP_WIDTH; x++) {
            if (gs->levels[1].cells[0][x].type == CELL_FLOOR) {
                gs->levels[1].cells[0][x].type = CELL_STAIRS_UP;
                break;
            }
        }
    }

    gs->generators_total = 0;
    for (int i = 0; i < gs->num_levels; i++) {
        // Count generators
        for (int y = 0; y < MAP_HEIGHT; y++)
            for (int x = 0; x < MAP_WIDTH; x++)
                if (gs->levels[i].cells[y][x].type == CELL_GENERATOR)
                    gs->generators_total++;
    }
    gs->generators_destroyed = 0;

    // Place party at stairs up of level 0
    for (int y = 0; y < MAP_HEIGHT; y++) {
        for (int x = 0; x < MAP_WIDTH; x++) {
            if (gs->levels[0].cells[y][x].type == CELL_FLOOR ||
                gs->levels[0].cells[y][x].type == CELL_STAIRS_UP) {
                gs->party_x = x;
                gs->party_y = y;
                goto placed;
            }
        }
    }
    placed:
    gs->party_dir = DIR_NORTH;
    gs->mode = STATE_GAME;
    return true;
}

bool game_state_new_captive_mission(GameState *gs, int planet) {
    return game_state_new_captive_mission_with_params(gs, planet, 0, 0, 0);
}

bool game_state_new_captive_mission_with_params(GameState *gs, int planet,
                                                 uint16_t bx, uint16_t cx,
                                                 uint16_t dx) {
    if (planet < 1 || planet > 10) return false;
    return game_state_new_captive_mission_with_gm_params(
        gs, planet, (uint16_t)planet, bx, cx, dx);
}

static bool new_captive_mission_with_gm(
    GameState *gs, int mission, uint16_t ax, uint16_t bx, uint16_t cx,
    uint16_t dx, bool at_landing) {
    /* Native Captive dungeon entry: generate the level with the byte-exact GM.EXE
     * port (captive_gm_build_level) instead of running CAPPO/DOSBox.  The map is real
     * GM.EXE output. The campaign mission is distinct from GM's ax word; callers
     * with an authenticated handoff preserve all four generator parameters. */
    if (!gs || mission < 1 || mission > 10) return false;

    /* Build and validate separately so a failed handoff preserves the
     * previous map and all associated game state. */
    DungeonLevel *generated = malloc(sizeof(*generated));
    if (!generated) return false;
    int entry_x = -1, entry_y = -1;
    uint16_t return_target;
    CaptiveDosGmParams params = {ax, bx, cx, dx};
    int setup_x = -1, setup_y = -1;
    int result = cx == 2u
        ? captive_gm_build_level_with_waypoint(generated, &params, at_landing,
            &entry_x, &entry_y, &return_target, &setup_x, &setup_y)
        : captive_gm_build_level_with_return_target(
            generated, &params, at_landing, &entry_x, &entry_y, &return_target);
    if (result == 0 && at_landing && entry_x >= 0 && entry_x < MAP_WIDTH &&
        entry_y >= 0 && entry_y < MAP_HEIGHT) {
        generated->cells[entry_y][entry_x].type = CELL_FLOOR;
    }
    bool valid = result == 0 &&
                 entry_x >= 0 && entry_x < MAP_WIDTH &&
                 entry_y >= 0 && entry_y < MAP_HEIGHT &&
                 generated->cells[entry_y][entry_x].type == CELL_FLOOR;
    if (!valid) {
        free(generated);
        return false;
    }
    gs->levels[0] = *generated;
    free(generated);
    gs->num_levels = 1;
    gs->current_level = 0;
    gs->mission = mission;
    gs->captive_gm_ax = ax;
    gs->captive_gm_bx = bx;
    gs->captive_gm_cx = cx;
    gs->captive_gm_dx = dx;
    gs->captive_return_target = return_target;
    gs->captive_setup_x = (int16_t)setup_x;
    gs->captive_setup_y = (int16_t)setup_y;
    gs->captive_route_index = 0u;
    captive_step_records_init(&gs->captive_step_records);
    gs->captive_runtime_active = 0u;
    gs->captive_floor_component_count = 0u;
    memset(&gs->captive_runtime, 0, sizeof(gs->captive_runtime));

    gs->generators_total = 0;
    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            if (gs->levels[0].cells[y][x].type == CELL_GENERATOR)
                gs->generators_total++;
    gs->generators_destroyed = 0;

    gs->party_x = entry_x;
    gs->party_y = entry_y;
    /* The live map marks the party on both landing and setup handoffs.
     * Keep the original GM byte intact as provenance. */
    gs->levels[0].cells[entry_y][entry_x].flags |= 0x80u;
    gs->levels[0].cells[entry_y][entry_x].flags |= MAP_CELL_FLAG_VISITED;
    captive_reveal_auxiliary(&gs->levels[0], entry_x, entry_y);
    /* A generated dungeon starts in its first-person view. Transient
     * navigation and pause views belong to the previous map. */
    gs->map_overlay = false;
    gs->paused = false;
    /* A generated map starts a new movement session. The previous map's
     * pending input repeat must not delay the first step in this one. */
    gs->move_cooldown = 0u;
    gs->captive_move_fraction = 0u;
    /* The verified CAPPO landing checkpoints face south. */
    gs->party_dir = DIR_SOUTH;
    gs->mode = STATE_GAME;
    return true;
}

bool game_state_new_captive_mission_with_gm_params(
    GameState *gs, int mission, uint16_t ax, uint16_t bx, uint16_t cx,
    uint16_t dx) {
    return new_captive_mission_with_gm(gs, mission, ax, bx, cx, dx, false);
}

bool game_state_new_captive_mission_at_landing(
    GameState *gs, int mission, uint16_t ax, uint16_t bx, uint16_t cx,
    uint16_t dx) {
    return new_captive_mission_with_gm(gs, mission, ax, bx, cx, dx, true);
}

bool game_state_apply_captive_navigation_return(GameState *gs,
    CaptiveNavigationPointSets *points, uint16_t point_index,
    uint16_t selector, uint16_t special_counter, uint16_t *marked_count,
    bool *seed_advanced) {
    if (!gs || gs->game_type != GAME_CAPTIVE || !points || !marked_count ||
        !seed_advanced || gs->mission_seed > UINT16_MAX ||
        gs->captive_navigation_snapshot.valid > 1u ||
        point_index > CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT) return false;
    uint16_t seed = (uint16_t)gs->mission_seed;
    uint16_t map_seed = gs->captive_navigation_snapshot.valid
        ? gs->captive_navigation_snapshot.map_seed : seed;
    *seed_advanced = captive_navigation_apply_return(points, point_index,
        selector, special_counter, marked_count, &seed);
    gs->mission_seed = seed;
    return captive_navigation_points_capture(&gs->captive_navigation_snapshot,
                                            map_seed, points);
}

bool game_state_next_planet_probe(const GameState *gs, int *droid, int *slot) {
    return game_state_cycle_planet_probe(gs, droid, slot, 1);
}

bool game_state_cycle_planet_probe(const GameState *gs, int *droid, int *slot,
                                   int direction) {
    if (!gs || !droid || !slot || gs->game_type != GAME_CAPTIVE ||
        gs->mode != STATE_HOLAMAP || (direction != 1 && direction != -1)) return false;
    const int slots = (int)CAPTIVE_PROBE_TOTAL_SLOTS;
    int start = -1;
    unsigned seen = 0u;
    int start_display_slot = -1;
    for (unsigned i = 0u; i < 4u; ++i) {
        unsigned record = gs->captive_party_order[i];
        if (record >= 4u || (seen & (1u << record))) return false;
        seen |= 1u << record;
        if ((int)record == *droid) start_display_slot = (int)i;
    }
    if (*droid == -1 && *slot == -1) start = direction > 0 ? -1 : 0;
    else {
        if (start_display_slot < 0 || *slot < 0 || *slot >= slots)
            return false;
        start = start_display_slot * slots + *slot;
    }
    for (int step = 1; step <= 4 * slots; ++step) {
        int index = (start + direction * step + 4 * slots) % (4 * slots);
        /* Cycle in the same order as the displayed droid tabs. The public
         * selection still identifies the underlying record across swaps. */
        int d = gs->captive_party_order[index / slots], s = index % slots;
        if (captive_probe_at(&gs->droids[d], (unsigned)s)) {
            *droid = d;
            *slot = s;
            return true;
        }
    }
    return false;
}

bool game_state_begin_planet_probe(GameState *gs, unsigned droid, unsigned slot,
                                   uint8_t *marker_type) {
    uint8_t type;
    if (!gs || !marker_type || gs->game_type != GAME_CAPTIVE ||
        gs->mode != STATE_HOLAMAP || droid >= 4u ||
        !captive_probe_at(&gs->droids[droid], slot) ||
        !captive_navigation_next_discovery(gs->captive_discovery_mask, &type))
        return false;
    if (slot < CAPTIVE_PROBE_PRIMARY_SLOTS) {
        bool packed = !gs->droids[droid].items[slot];
        gs->droids[droid].items[slot] = 0u;
        if (packed && gs->droids[droid].captive_components_valid)
            memset(gs->droids[droid].captive_components[slot], 0, 4u);
    } else memset(gs->droids[droid].captive_carried_extra[slot - CAPTIVE_PROBE_PRIMARY_SLOTS], 0, 4u);
    *marker_type = type;
    return true;
}

void game_state_clear_navigation_probes(GameState *gs) {
    if (!gs || gs->game_type != GAME_CAPTIVE) return;
    for (unsigned d = 0u; d < 4u; ++d) {
        Droid *droid = &gs->droids[d];
        for (unsigned slot = 0u; slot < CAPTIVE_PROBE_PRIMARY_SLOTS; ++slot) {
            if (droid->items[slot] == ITEM_ID_PLANET_PROBE)
                droid->items[slot] = 0u;
            if (droid->captive_components_valid &&
                droid->captive_components[slot][1] == 0x5bu)
                memset(droid->captive_components[slot], 0, 4u);
        }
        if (droid->captive_components_valid)
            for (unsigned slot = 0u; slot < CAPTIVE_CARRIED_SLOT_COUNT; ++slot)
                if (droid->captive_carried_extra[slot][1] == 0x5bu)
                    memset(droid->captive_carried_extra[slot], 0, 4u);
    }
}

bool game_state_drop_planet_probe(GameState *gs, unsigned droid, unsigned slot,
                                  uint8_t *marker_type) {
    if (!game_state_begin_planet_probe(gs, droid, slot, marker_type)) return false;
    /* begin validated the next discovery against this unchanged mask. */
    return captive_navigation_commit_discovery(&gs->captive_discovery_mask, *marker_type);
}

bool game_state_captive_near_landing(const GameState *gs) {
    if (!gs || gs->game_type != GAME_CAPTIVE || gs->num_levels != 1 ||
        gs->current_level != 0 || gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT) return false;
    /* Selector zero is the interior handoff. Its header does not contain
     * the surface landing position, even when a similar marker is present. */
    if (gs->captive_gm_cx == 0u) return false;
    /* Avoid regenerating the map unless a landing-shaped cell is nearby. */
    static const int dx[5] = {0, 1, -1, 0, 0};
    static const int dy[5] = {0, 0, 0, 1, -1};
    bool nearby = false;
    for (unsigned i = 0; i < 5u; ++i) {
        int x = gs->party_x + dx[i], y = gs->party_y + dy[i];
        if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT) continue;
        const MapCell *cell = &gs->levels[0].cells[y][x];
        if ((cell->captive_code & 0x7Fu) == 0x2Eu &&
            cell->gm_source_type != UINT16_MAX &&
            (cell->gm_source_type & 0xFFu) == 0x13u) nearby = true;
    }
    if (!nearby) return false;
    CaptiveDosGmParams params = {gs->captive_gm_ax, gs->captive_gm_bx,
                                 gs->captive_gm_cx, gs->captive_gm_dx};
    int x, y;
    if (!captive_gm_landing_position(&params, &x, &y) ||
        abs(gs->party_x - x) + abs(gs->party_y - y) > 1) return false;
    const MapCell *cell = &gs->levels[0].cells[y][x];
    return (cell->captive_code & 0x7Fu) == 0x2Eu &&
        cell->gm_source_type != UINT16_MAX && (cell->gm_source_type & 0xFFu) == 0x13u;
}

bool game_state_captive_return_ready(const GameState *gs) {
    if (!gs || gs->game_type != GAME_CAPTIVE || gs->num_levels != 1 ||
        gs->current_level != 0) return false;
    /* CAPPO 6F5F/700E tests the party position, facing and phase 3.
     * The separate 4520 phase-4 guard applies to the setup waypoint. */
    return gs->captive_gm_cx == 0u && gs->captive_route_index != 0u;
}

bool game_state_captive_mark_return_edge(GameState *gs) {
    if (!gs || gs->mode != STATE_GAME || gs->paused ||
        !gs->captive_route_index || !game_state_captive_return_ready(gs) ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT) return false;
    uint8_t dirty = 0u;
    captive_landing_check_return_edge((uint16_t)gs->party_x,
        (uint16_t)gs->party_y, captive_raw_direction(gs->party_dir),
        gs->captive_return_target, 3u, &dirty);
    if (!dirty) return false;
    if (gs->captive_runtime_active) gs->captive_runtime.navigation_dirty = dirty;
    return true;
}

bool game_state_captive_setup_pending(const GameState *gs) {
    if (!gs || gs->game_type != GAME_CAPTIVE || gs->num_levels != 1 ||
        gs->current_level != 0 || !gs->captive_route_index ||
        (gs->captive_runtime_active && gs->captive_runtime.return_clock.phase == 4u) ||
        gs->captive_setup_x < 0 || gs->captive_setup_x >= MAP_WIDTH ||
        gs->captive_setup_y < 0 || gs->captive_setup_y >= MAP_HEIGHT ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT) return false;
    CaptiveNavigationGmHandoff current = {gs->captive_gm_ax, gs->captive_gm_bx,
        gs->captive_gm_cx, gs->captive_gm_dx}, next;
    return captive_navigation_setup_handoff(1u, 0u, (uint16_t)gs->party_x,
        (uint16_t)gs->party_y, (uint16_t)gs->captive_setup_x,
        (uint16_t)gs->captive_setup_y, gs->captive_route_index, &current, &next);
}

bool game_state_captive_advance_setup(GameState *gs) {
    if (!game_state_captive_setup_pending(gs)) return false;
    CaptiveNavigationGmHandoff current = {gs->captive_gm_ax, gs->captive_gm_bx,
        gs->captive_gm_cx, gs->captive_gm_dx}, next;
    if (!captive_navigation_setup_handoff(1u, 0u, (uint16_t)gs->party_x,
            (uint16_t)gs->party_y, (uint16_t)gs->captive_setup_x,
            (uint16_t)gs->captive_setup_y, gs->captive_route_index, &current, &next))
        return false;
    uint16_t route = gs->captive_route_index;
    if (!new_captive_mission_with_gm(gs, gs->mission, next.ax, next.bx,
                                     next.cx, next.dx, false)) return false;
    /* CAPPO 0DBC initializes 5E84 to 2 after every GM execution. */
    gs->party_dir = DIR_SOUTH;
    gs->captive_route_index = route;
    return true;
}

bool game_state_relocate_party(GameState *gs, int x, int y) {
    if (!gs || gs->current_level < 0 || gs->current_level >= gs->num_levels ||
        gs->num_levels > MAX_LEVELS || gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT || x < 0 || x >= MAP_WIDTH ||
        y < 0 || y >= MAP_HEIGHT) return false;
    if (gs->party_x == x && gs->party_y == y) return true;
    if (gs->game_type == GAME_CAPTIVE) {
        MapCell *origin = &gs->levels[gs->current_level].cells[gs->party_y][gs->party_x];
        MapCell *target = &gs->levels[gs->current_level].cells[y][x];
        if (gs->captive_runtime_active) {
            gs->captive_runtime.camera_preview = false;
            bool underlay = (target->flags & 0x80u) != 0u;
            origin->flags = (uint8_t)((origin->flags & (uint8_t)~0x80u) |
                (gs->captive_runtime.party_marker_underlay ? 0x80u : 0u));
            gs->captive_runtime.party_marker_underlay = underlay;
        } else if (origin->gm_source_type != UINT16_MAX)
            origin->flags = (uint8_t)((origin->flags & (uint8_t)~0x80u) |
                                      (origin->captive_code & 0x80u));
        if (gs->captive_runtime_active || target->gm_source_type != UINT16_MAX)
            target->flags |= 0x80u;
        origin->flags |= MAP_CELL_FLAG_VISITED;
        target->flags |= MAP_CELL_FLAG_VISITED;
        captive_reveal_auxiliary(&gs->levels[gs->current_level], x, y);
    }
    gs->party_x = x;
    gs->party_y = y;
    return true;
}

bool game_state_turn_party(GameState *gs, int quarter_turns) {
    if (!gs || gs->party_dir < DIR_NORTH || gs->party_dir > DIR_WEST)
        return false;
    unsigned turn = (unsigned)quarter_turns & 3u;
    if (!turn) return true;
    gs->party_dir = (Direction)(((unsigned)gs->party_dir + turn) & 3u);
    if (gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active)
        gs->captive_runtime.camera_preview = false;
    return true;
}

bool game_state_can_move_party(const GameState *gs, int dx, int dy) {
    if (!gs || gs->current_level < 0 || gs->current_level >= gs->num_levels ||
        gs->num_levels > MAX_LEVELS || gs->party_x < 0 ||
        gs->party_x >= MAP_WIDTH || gs->party_y < 0 ||
        gs->party_y >= MAP_HEIGHT ||
        (dx == 0 && dy == 0) || dx < -1 || dx > 1 || dy < -1 || dy > 1 ||
        (dx != 0 && dy != 0))
        return false;
    if (gs->game_type == GAME_CAPTIVE && !game_state_captive_party_has_power(gs))
        return false;

    int x = gs->party_x + dx;
    int y = gs->party_y + dy;
    if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT)
        return false;
    const MapCell *destination_cell =
        &gs->levels[gs->current_level].cells[y][x];
    CellType destination = destination_cell->type;
    uint8_t raw = destination_cell->captive_code;
    uint8_t value = (uint8_t)(raw & 0x7Fu);
    /* A panel can be closed while its 50h passage animation is still live.
     * CAPPO gates that step by the position record, independently of the
     * panel's input state. The raw closed 40h cell remains blocked. */
    bool live_iris_passage = gs->game_type == GAME_CAPTIVE &&
        gs->captive_runtime_active && gs->captive_step_records.valid &&
        destination_cell->captive_iris_index && destination_cell->captive_iris_index <= 24u &&
        (value == 0x54u || value == 0x5cu);
    if (gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active &&
        gs->captive_gm_cx != 2u && destination_cell->gm_source_type != UINT16_MAX) {
        /* CAPPO 6284 rejects 40h..4Fh even when the separate iris
         * interaction record is open. Opening it does not change the map. */
        if (value >= 0x40u && value <= 0x4fu) return false;
        /* CAPPO 6284 checks the edge on the origin for north/east
         * and on the destination for west/south. */
        unsigned direction = dx > 0 ? 3u : dx < 0 ? 1u : dy > 0 ? 2u : 0u;
        uint8_t edge = (direction == 1u || direction == 2u) ? value :
            (uint8_t)(gs->levels[gs->current_level].cells[gs->party_y][gs->party_x]
                      .captive_code & 0x7fu);
        if (edge == 0x3au || edge == 0x38u + (direction & 1u)) return false;
        /* In phase three, 7E5B continues the step for statuses FDh, FAh
         * and FBh. The general map classification marks these cells solid. */
        uint8_t feature = value & 0x7eu;
        if ((feature == 0x1cu || feature == 0x3cu || value == 0x30u) &&
            gs->captive_gm_cx == 0u &&
            (destination == CELL_FLOOR || destination == CELL_WALL))
            return !(destination_cell->flags & 0x80u);
        /* These codes describe directional edges. Once the relevant edge
         * passes, the destination's general wall classification does not
         * block the step. The live occupancy marker still applies. */
        if (value >= 0x38u && value <= 0x3au &&
            !(destination_cell->flags & 0x80u) &&
            (destination == CELL_FLOOR || destination == CELL_WALL)) return true;
    }
    if (gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active &&
        gs->captive_gm_cx == 2u && destination_cell->gm_source_type != UINT16_MAX) {
        /* CAPPO 6284 uses a different classifier in setup phase 1.
         * Its negative statuses still block movement, while 2A/2C/2E
         * remain traversable until the phase-3 handoff. */
        raw = (uint8_t)((raw & 0x7fu) | (destination_cell->flags & 0x80u));
        if (raw & 0x80u) return false;
        unsigned direction = dx > 0 ? 3u : dx < 0 ? 1u : dy > 0 ? 2u : 0u;
        const MapCell *origin = &gs->levels[gs->current_level].cells[gs->party_y][gs->party_x];
        uint8_t source = (direction == 1u || direction == 2u) ? value :
                         (uint8_t)(origin->captive_code & 0x7fu);
        if (source == 0x3au || source == 0x38u + (direction & 1u)) return false;
        /* Opening a native door retains its GM provenance. The setup
         * classifier otherwise rejects that code before reaching the shared
         * opened-door handling below. Live markers still block entry. */
        if (destination == CELL_FLOOR &&
            (uint8_t)destination_cell->gm_source_type == 0x22u &&
            (captive_is_door_code(raw) || captive_is_open_door_code(raw))) return true;
        if (destination == CELL_DOOR || destination == CELL_DOOR_LOCKED ||
            (captive_iris_is_locked(destination) && !live_iris_passage)) return false;
        if (value != 0x1bu && !(value >= 0x50u && value <= 0x5fu)) {
            uint8_t feature = value & 0x7eu;
            if (feature == 0x20u || feature == 0x60u || feature == 0x1eu) return true;
            if (value >= 0x40u && value <= 0x4fu) return false;
            return value > 0x1bu;
        }
        /* Position-dependent records are handled by the shared gate below. */
    }
    if (gs->game_type == GAME_CAPTIVE && gs->captive_step_records.valid &&
        (value == 0x1Bu || (value >= 0x50u && value <= 0x5Fu))) {
        /* CAPPO 7DC0 checks the live marker before consulting the position
         * records. GM's original byte can retain a marker that has moved. */
        if (gs->captive_runtime_active || destination_cell->gm_source_type != UINT16_MAX)
            raw = (uint8_t)((raw & 0x7Fu) | (destination_cell->flags & 0x80u));
        if ((raw & 0x80u) || destination == CELL_DOOR ||
            destination == CELL_DOOR_LOCKED ||
            (captive_iris_is_locked(destination) && !live_iris_passage))
            return false;
        const CaptiveStepRecord *records = value == 0x1Bu
            ? gs->captive_step_records.code_1b : gs->captive_step_records.code_50;
        return !captive_step_record_blocks(raw, (uint16_t)((y << 8) | x), records);
    }
    if (destination == CELL_WALL || destination == CELL_DOOR ||
        destination == CELL_DOOR_LOCKED || captive_iris_is_locked(destination))
        return false;
    if (gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active) {
        raw = (uint8_t)((raw & 0x7Fu) | (destination_cell->flags & 0x80u));
        /* The live CAPPO step gate rejects a marked destination before
         * dispatching its cell status. */
        if (raw & 0x80u) return false;
    }
    if ((destination_cell->gm_source_type != UINT16_MAX ||
         (gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active)) &&
        (gs->game_type == GAME_CAPTIVE
            ? captive_gm_cell_blocks_step(raw, dx, dy)
            : captive_gm_cell_is_blocked(destination_cell->captive_code))) {
        /* GM translates doors from source type 0x22 into raw 0x10..0x13.
         * Their CellType changes to FLOOR after the native interaction; keep
         * that interaction state authoritative. Legacy maps without a live
         * runtime retain the marked-floor compatibility rule. */
        bool opened_gm_door = destination == CELL_FLOOR &&
            (uint8_t)destination_cell->gm_source_type == 0x22u &&
            (captive_is_door_code(destination_cell->captive_code) ||
             captive_is_open_door_code(destination_cell->captive_code));
        uint8_t raw_cell = destination_cell->captive_code;
        uint8_t base_cell = (uint8_t)(raw_cell & 0x7Fu);
        bool marked_passable_cell = !gs->captive_runtime_active && destination == CELL_FLOOR &&
            (raw_cell & 0x80u) != 0u &&
            (base_cell == 0x1Eu || base_cell == 0x20u ||
             base_cell == 0x60u);
        /* CAPPO 6284 rejects the raw 0x2E landing marker during a step,
         * including when it was the initial LAND position. Interaction with
         * that cell is a separate dispatch. */
        if (!opened_gm_door && !marked_passable_cell &&
            !captive_iris_is_open(destination)) return false;
    }
    return true;
}

static bool captive_door_faces_step(const GameState *gs, int dx, int dy) {
    if (!gs || gs->game_type != GAME_CAPTIVE || gs->current_level < 0 ||
        gs->current_level >= gs->num_levels || gs->num_levels > MAX_LEVELS ||
        dx < -1 || dx > 1 || dy < -1 || dy > 1 ||
        (dx == 0) == (dy == 0) ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT)
        return false;
    /* CAPPO 7054h returns before changing the door while 931Eh is above
     * one. The native return clock represents that phase during play. */
    if (gs->captive_runtime_active && gs->captive_runtime.return_clock.phase > 1u)
        return false;
    int x = gs->party_x + dx, y = gs->party_y + dy;
    if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT) return false;
    if (gs->captive_runtime_active && gs->captive_step_records.valid) {
        /* CAPPO 2313h rejects a position already present in the 50h bank,
         * regardless of the record's animation state. */
        uint16_t position = (uint16_t)((y << 8) | x);
        for (unsigned i = 0u; i < 4u; ++i)
            if (gs->captive_step_records.code_50[i].position == position)
                return false;
    }
    const MapCell *cell = &gs->levels[gs->current_level].cells[y][x];
    /* The interaction dispatcher accepts the door only when the party
     * faces its encoded direction. Turning in place can satisfy that
     * condition only when the door lies in that direction. */
    Direction facing = dx == 1 ? DIR_EAST : dx == -1 ? DIR_WEST :
                       dy == 1 ? DIR_SOUTH : DIR_NORTH;
    return cell->type == CELL_DOOR && cell->gm_source_type != UINT16_MAX &&
           (uint8_t)cell->gm_source_type == 0x22u &&
           captive_is_door_code(cell->captive_code) &&
           (cell->captive_code & 3u) == captive_raw_direction(facing);
}

bool game_state_can_enter_after_opening_door(const GameState *gs, int dx, int dy) {
    if (!captive_door_faces_step(gs, dx, dy)) return false;
    /* Opening a door does not restore the energy needed to cross it. */
    if (!game_state_captive_party_has_power(gs)) return false;
    const MapCell *cell = &gs->levels[gs->current_level]
        .cells[gs->party_y + dy][gs->party_x + dx];
    if (gs->captive_runtime_active) {
        unsigned direction = dx > 0 ? 3u : dx < 0 ? 1u : dy > 0 ? 2u : 0u;
        uint8_t source = (direction == 1u || direction == 2u)
            ? (uint8_t)(cell->captive_code & 0x7fu)
            : (uint8_t)(gs->levels[gs->current_level]
                .cells[gs->party_y][gs->party_x].captive_code & 0x7fu);
        if (source == 0x3au || source == 0x38u + (direction & 1u)) return false;
    }
    /* Opening changes the door type, while the live marker still blocks
     * movement. A marked door therefore cannot serve as an immediate exit. */
    return !gs->captive_runtime_active || !(cell->flags & 0x80u);
}

bool game_state_captive_open_door(GameState *gs) {
    if (!gs || gs->party_dir < DIR_NORTH || gs->party_dir > DIR_WEST)
        return false;
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    int sx = dx[gs->party_dir], sy = dy[gs->party_dir];
    if (!captive_door_faces_step(gs, sx, sy)) return false;
    int x = gs->party_x + sx, y = gs->party_y + sy;
    DungeonLevel *level = &gs->levels[gs->current_level];
    MapCell *door = &level->cells[y][x];
    door->type = CELL_FLOOR;
    if (gs->captive_runtime_active) {
        /* CAPPO 7073h sets bit 2. A matching 7B8Fh entry then clears
         * its destination without relocating the party. */
        door->captive_code |= 4u;
        uint16_t position = (uint16_t)((y << 8) | x);
        for (unsigned i = 0u; i < 32u; ++i) {
            uint8_t *link = gs->captive_runtime.door_links + i * 4u;
            if ((uint16_t)(link[0] | ((unsigned)link[1] << 8u)) != position)
                continue;
            unsigned tx = link[2], ty = link[3];
            link[0] = link[1] = 0xffu;
            if (tx < MAP_WIDTH && ty < MAP_HEIGHT) {
                MapCell *target = &level->cells[ty][tx];
                target->captive_code = 0x20u;
                target->flags &= 0x7fu;
                target->type = CELL_FLOOR;
                target->captive_iris_index = 0u;
                if (tx == (unsigned)gs->party_x && ty == (unsigned)gs->party_y) {
                    /* The linked cell is beneath the party. Keep the live
                     * marker while clearing its underlying occupancy bit. */
                    gs->captive_runtime.party_marker_underlay = false;
                    target->flags |= 0x80u;
                }
                gs->captive_runtime.map_carved = true;
            }
            break;
        }
    }
    return true;
}

bool game_state_captive_select_panel(GameState *gs, unsigned *selection) {
    if (!gs || !selection || gs->game_type != GAME_CAPTIVE ||
        gs->mode != STATE_GAME || gs->paused || !gs->captive_runtime_active ||
        gs->num_levels != 1 || gs->current_level != 0 ||
        (gs->captive_gm_cx != 0u && gs->captive_gm_cx != 1u) ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT ||
        gs->party_dir < DIR_NORTH || gs->party_dir > DIR_WEST) return false;
    uint16_t position;
    if (!captive_landing_event_forward_position((uint8_t)gs->party_x,
            (uint8_t)gs->party_y, captive_raw_direction(gs->party_dir), &position)) return false;
    unsigned x = position & 255u, y = position >> 8u;
    if (x >= MAP_WIDTH || y >= MAP_HEIGHT ||
        (gs->levels[0].cells[y][x].captive_code & 0x7eu) != 0x2cu) return false;
    CaptiveGmWork *work = malloc(sizeof(*work));
    if (!work) return false;
    captive_gm_generate(work, gs->captive_gm_ax, gs->captive_gm_bx,
                        gs->captive_gm_cx, gs->captive_gm_dx);
    uint16_t records[9];
    for (unsigned i = 0u; i < 9u; ++i)
        records[i] = captive_gm_wget(work, CAPTIVE_GM_PANEL_RECORDS + 2u * i);
    free(work);
    unsigned panel;
    if (!captive_panel_selection(3u, position, records, &panel)) return false;
    gs->captive_runtime.selected_panel = (uint8_t)panel;
    *selection = panel;
    return true;
}

void game_state_captive_step_endpoint(const GameState *gs, int x, int y,
                                      int *end_x, int *end_y) {
    if (!end_x || !end_y) return;
    *end_x = x;
    *end_y = y;
    if (!gs || gs->game_type != GAME_CAPTIVE || !gs->captive_runtime_active ||
        gs->current_level < 0 || gs->current_level >= gs->num_levels ||
        gs->current_level >= MAX_LEVELS || x < 0 || x >= MAP_WIDTH ||
        y < 0 || y >= MAP_HEIGHT ||
        (gs->levels[gs->current_level].cells[y][x].captive_code & 0x7fu) != 0x36u)
        return;
    uint16_t source = (uint16_t)((unsigned)y << 8u | (unsigned)x);
    for (unsigned i = 0u; i < 16u; ++i) {
        const uint8_t *record = gs->captive_runtime.links + i * 6u;
        if (((uint16_t)record[1] << 8u | record[0]) != source) continue;
        if (record[2] < MAP_WIDTH && record[3] < MAP_HEIGHT) {
            *end_x = record[2];
            *end_y = record[3];
        }
        return;
    }
}

bool game_state_move_party(GameState *gs, int dx, int dy) {
    return game_state_move_party_guarded(gs, dx, dy, NULL, NULL);
}

bool game_state_move_party_guarded(GameState *gs, int dx, int dy,
    bool (*blocked)(const void *context, int level, int x, int y), const void *context) {
    if (!game_state_can_move_party(gs, dx, dy)) return false;
    if (blocked) {
        int x = gs->party_x + dx, y = gs->party_y + dy, end_x, end_y;
        game_state_captive_step_endpoint(gs, x, y, &end_x, &end_y);
        if (blocked(context, gs->current_level, x, y) ||
            ((end_x != x || end_y != y) &&
             blocked(context, gs->current_level, end_x, end_y))) return false;
    }
    if (!game_state_relocate_party(gs, gs->party_x + dx, gs->party_y + dy))
        return false;
    if (gs->game_type != GAME_CAPTIVE || !gs->captive_runtime_active) return true;
    DungeonLevel *level = &gs->levels[gs->current_level];
    /* CAPPO 7E05 turns on the FAh continuation before committing the step.
     * CAPPO's direction order runs opposite to the native enum. */
    const MapCell *entered = &level->cells[gs->party_y][gs->party_x];
    if (gs->captive_gm_cx == 0u && entered->gm_source_type != UINT16_MAX &&
        (entered->captive_code & 0x7eu) == 0x3cu)
        game_state_turn_party(gs, (entered->captive_code & 1u) ? -1 : 1);
    if ((level->cells[gs->party_y][gs->party_x].captive_code & 0x7fu) != 0x36u)
        return true;
    uint8_t map[2048], links[96];
    for (unsigned i = 0u; i < 2048u; ++i) {
        const MapCell *cell = &level->cells[i / 64u][i % 64u];
        map[i] = (uint8_t)((cell->captive_code & 0x7fu) | (cell->flags & 0x80u));
    }
    memcpy(links, gs->captive_runtime.links, sizeof(links));
    uint16_t source = (uint16_t)((unsigned)gs->party_y << 8u | (unsigned)gs->party_x);
    uint16_t target;
    if (!captive_landing_link_enter(source, links, map, sizeof(map), &target))
        return true;
    unsigned x = target & 255u, y = target >> 8u;
    /* A malformed destination addresses CAPPO's dummy cell. Keep the
     * native party on the source while retaining the retired record. */
    memcpy(gs->captive_runtime.links, links, sizeof(links));
    if (x >= 64u || y >= 32u) return true;
    MapCell *destination = &level->cells[y][x];
    destination->captive_code = 0u;
    destination->flags &= 0x7fu;
    destination->type = CELL_FLOOR;
    destination->captive_iris_index = 0u;
    gs->captive_runtime.map_carved = true;
    if (x == (unsigned)gs->party_x && y == (unsigned)gs->party_y) {
        gs->captive_runtime.party_marker_underlay = false;
        destination->flags |= 0x80u;
    } else {
        (void)game_state_relocate_party(gs, (int)x, (int)y);
    }
    return true;
}

bool game_state_captive_droid_active(const Droid *droid) {
    if (!droid) return false;
    if (droid->captive_components_valid && droid->captive_disabled) return false;
    if (droid->hp_max > 0) return droid->hp > 0;
    return droid->chip_installed;
}

/* Unconnected starting droids can still receive a chip. Native disabled
 * records and legacy scalar health must be evaluated independently. */
bool game_state_captive_party_defeated(const GameState *gs) {
    if (!gs) return false;
    bool all_native_disabled = true;
    bool has_scalar_health = false;
    for (unsigned i = 0u; i < 4u; ++i) {
        const Droid *droid = &gs->droids[i];
        if (game_state_captive_droid_active(droid)) return false;
        all_native_disabled &= droid->captive_components_valid && droid->captive_disabled;
        has_scalar_health |= droid->hp_max > 0;
    }
    return all_native_disabled || has_scalar_health;
}

unsigned game_state_captive_known_leg_damage(const Droid *droid) {
    if (!droid) return 0u;
    unsigned count = 0u;
    for (unsigned slot = 4u; slot < 6u; ++slot)
        if (droid->body_parts[slot] && droid->body_part_hp[slot] < 128u)
            ++count;
    return count;
}

bool game_state_captive_party_has_power(const GameState *gs) {
    if (!gs) return false;
    bool registered = false;
    for (unsigned i = 0; i < 4u; ++i) {
        const Droid *droid = &gs->droids[i];
        if (droid->chip_installed || droid->hp_max > 0) registered = true;
        if (!game_state_captive_droid_active(droid)) continue;
        if (droid->energy_max > 0 &&
            (droid->energy > 0 || (droid->captive_components_valid && droid->captive_energy_fraction)) &&
            droid->energy >= 0 &&
            droid->energy <= droid->energy_max) return true;
    }
    /* Native dungeons require a connected droid. Keep the legacy
     * uninitialized behavior for non-runtime map fixtures. */
    return !registered && !gs->captive_runtime_active;
}

bool game_state_captive_power_recovery_target(const GameState *gs, const ItemDatabase *db,
                                    int *droid, int *slot) {
    if (!gs || !db || !droid || !slot || gs->game_type != GAME_CAPTIVE ||
        game_state_captive_party_has_power(gs)) return false;
    for (int party_slot = 0; party_slot < 4; ++party_slot) {
        int record = gs->captive_party_order[party_slot] < 4u ? gs->captive_party_order[party_slot] : -1;
        if (record < 0) continue;
        const Droid *candidate = &gs->droids[record];
        if (!game_state_captive_droid_active(candidate) || candidate->energy_max <= 0 ||
            candidate->energy < 0 || candidate->energy >= candidate->energy_max) continue;
        for (int i = 0; i < (int)sizeof(candidate->items); ++i) {
            const Item *item = item_db_get(db, candidate->items[i]);
            bool native_battery = !candidate->items[i] && candidate->captive_components_valid &&
                candidate->captive_components[i][1] == 26u;
            if ((item && item->category == ITEM_BATTERY) || native_battery) {
                *droid = record;
                *slot = i;
                return true;
            }
        }
        if (candidate->captive_components_valid) {
            for (unsigned i = 0u; i < CAPTIVE_CARRIED_SLOT_COUNT; ++i) {
                if (candidate->captive_carried_extra[i][1] != 26u) continue;
                *droid = record;
                *slot = (int)sizeof(candidate->items) + (int)i;
                return true;
            }
        }
    }
    return false;
}

bool game_state_captive_has_floor_component(const GameState *gs) {
    if (!gs || gs->game_type != GAME_CAPTIVE || !gs->captive_runtime_active ||
        gs->current_level != 0 || gs->captive_floor_component_count > CAPTIVE_FLOOR_COMPONENT_CAPACITY)
        return false;
    for (unsigned i = 0; i < gs->captive_floor_component_count; ++i)
        if (gs->captive_floor_components[i].x == gs->party_x &&
            gs->captive_floor_components[i].y == gs->party_y) return true;
    return false;
}

CaptivePickupResult game_state_captive_collect_floor_item(GameState *gs) {
    if (!gs || gs->game_type != GAME_CAPTIVE || gs->current_level < 0 ||
        gs->current_level >= gs->num_levels || gs->num_levels > MAX_LEVELS ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT) return CAPTIVE_PICKUP_UNAVAILABLE;
    MapCell *cell = &gs->levels[gs->current_level].cells[gs->party_y][gs->party_x];
    bool native_component = !cell->item_id && game_state_captive_has_floor_component(gs);
    if (!cell->item_id && !native_component) return CAPTIVE_PICKUP_EMPTY;
    if (gs->selected_droid < 0 || gs->selected_droid >= 4 ||
        !game_state_captive_droid_active(&gs->droids[gs->selected_droid]))
        return CAPTIVE_PICKUP_UNAVAILABLE;
    Droid *droid = &gs->droids[gs->selected_droid];
    if (native_component) {
        if (!droid->captive_components_valid) return CAPTIVE_PICKUP_UNAVAILABLE;
        for (size_t slot = 0; slot < CAPTIVE_COMBAT_SLOT_COUNT; ++slot) {
            if (droid_inventory_slot_occupied(droid, (unsigned)slot)) continue;
            for (unsigned n = gs->captive_floor_component_count; n > 0u; --n) {
                unsigned i = n - 1u;
                CaptiveFloorComponent *drop = &gs->captive_floor_components[i];
                if (drop->x != gs->party_x || drop->y != gs->party_y) continue;
                if (drop->raw[1] > 24u &&
                    droid_captive_carried_count(droid) >= CAPTIVE_CARRIED_SLOT_COUNT) continue;
                bool restore_mark = drop->restore_mark;
                uint8_t carried_id = captive_carried_record_item(drop->raw);
                if (carried_id) droid->items[slot] = carried_id;
                else if (captive_floor_record_supported(drop->raw)) {
                    memcpy(droid->captive_components[slot], drop->raw, 4u);
                    if (drop->raw[1] >= 11u && drop->raw[1] <= 20u)
                        (void)combat_captive_apply_component_energy(droid, drop->raw);
                } else return CAPTIVE_PICKUP_UNAVAILABLE;
                memmove(drop, drop + 1, (gs->captive_floor_component_count - i - 1u) * sizeof(*drop));
                --gs->captive_floor_component_count;
                if (!game_state_captive_has_floor_component(gs) && restore_mark)
                    cell->captive_code &= 0xfeu;
                return CAPTIVE_PICKUP_COLLECTED;
            }
        }
        if (droid_captive_carried_count(droid) < CAPTIVE_CARRIED_SLOT_COUNT) {
            for (unsigned n = gs->captive_floor_component_count; n > 0u; --n) {
                unsigned i = n - 1u;
                CaptiveFloorComponent *drop = &gs->captive_floor_components[i];
                if (drop->x != gs->party_x || drop->y != gs->party_y ||
                    !captive_floor_record_supported(drop->raw)) continue;
                for (unsigned slot = 0u; slot < CAPTIVE_CARRIED_SLOT_COUNT; ++slot) {
                    if (droid->captive_carried_extra[slot][1]) continue;
                    bool restore_mark = drop->restore_mark;
                    memcpy(droid->captive_carried_extra[slot], drop->raw, 4u);
                    memmove(drop, drop + 1, (gs->captive_floor_component_count - i - 1u) * sizeof(*drop));
                    --gs->captive_floor_component_count;
                    if (!game_state_captive_has_floor_component(gs) && restore_mark)
                        cell->captive_code &= 0xfeu;
                    return CAPTIVE_PICKUP_COLLECTED;
                }
            }
        }
        return CAPTIVE_PICKUP_FULL;
    }
    if (gs->captive_runtime_active && droid_captive_carried_count(droid) >= CAPTIVE_CARRIED_SLOT_COUNT)
        return CAPTIVE_PICKUP_FULL;
    for (size_t i = 0u; i < sizeof(droid->items); ++i) {
        if (droid_inventory_slot_occupied(droid, (unsigned)i)) continue;
        droid->items[i] = cell->item_id;
        cell->item_id = 0u;
        return CAPTIVE_PICKUP_COLLECTED;
    }
    if (gs->captive_runtime_active && droid->captive_components_valid) {
        uint8_t raw[4];
        if (captive_carried_item_record(cell->item_id, raw)) {
            for (unsigned i = 0u; i < CAPTIVE_CARRIED_SLOT_COUNT; ++i) {
                if (droid->captive_carried_extra[i][1]) continue;
                memcpy(droid->captive_carried_extra[i], raw, 4u);
                cell->item_id = 0u;
                return CAPTIVE_PICKUP_COLLECTED;
            }
        }
    }
    return CAPTIVE_PICKUP_FULL;
}

void game_state_tick_move_cooldown(GameState *gs) {
    if (gs && gs->move_cooldown > 0) {
        gs->move_cooldown--;
        if (!gs->move_cooldown) gs->captive_move_fraction = 0u;
    }
}

static void game_state_update_native_clock(GameState *gs, GameNativeTickClock *clock,
                                           uint64_t now_ms, unsigned rate, bool probe_view) {
    if (!clock) return;
    if (!gs || gs->game_type != GAME_CAPTIVE || gs->num_levels < 1 ||
        gs->num_levels > MAX_LEVELS || gs->paused ||
        (gs->mode != STATE_GAME && !(probe_view && gs->mode == STATE_HOLAMAP &&
                                     gs->captive_runtime_active))) {
        /* Resume from a fresh host timestamp. Time spent outside play must
         * never be included when the next frame arrives. */
        clock->initialized = false;
        clock->last_update_ms = now_ms;
        if (!gs || gs->game_type != GAME_CAPTIVE || gs->num_levels < 1 ||
            gs->num_levels > MAX_LEVELS)
            clock->tick_millis = 0u;
        return;
    }
    if (!clock->initialized || now_ms < clock->last_update_ms) {
        /* A host clock reset changes the time origin, not the simulation
         * phase. On a fresh clock, restore the saved dungeon fraction. */
        if (!clock->initialized && gs->captive_runtime_active)
            clock->tick_millis = gs->captive_runtime.tick_fraction;
        if (gs->captive_runtime_active)
            gs->captive_runtime.tick_fraction = (uint16_t)clock->tick_millis;
        clock->initialized = true;
        clock->last_update_ms = now_ms;
        return;
    }
    uint64_t elapsed = now_ms - clock->last_update_ms;
    clock->last_update_ms = now_ms;
    /* A suspended host must not advance the dungeon by minutes on resume. */
    if (elapsed > 134u) elapsed = 134u;
    uint32_t advance = (uint32_t)elapsed * 60u;
    /* A 134 ms host interval exceeds eight 60 Hz ticks slightly. Keep
     * the prior fractional tick without allowing a ninth world tick. */
    if (advance > 8000u) advance = 8000u;
    /* Sleep advances simulation time at a fixed multiple of active play,
     * independent of the host's rendering rate. Bound catch-up to 64 ticks. */
    if (rate < 1u) rate = 1u;
    if (rate > 8u) rate = 8u;
    advance *= rate;
    uint32_t ticks = clock->tick_millis + advance;
    gs->tick += ticks / 1000u;
    clock->tick_millis = ticks % 1000u;
    if (gs->captive_runtime_active)
        gs->captive_runtime.tick_fraction = (uint16_t)clock->tick_millis;
}

void game_state_update_native_ticks_at_rate(GameState *gs, GameNativeTickClock *clock,
                                            uint64_t now_ms, unsigned rate) {
    game_state_update_native_clock(gs, clock, now_ms, rate, false);
}

void game_state_update_native_probe_ticks(GameState *gs, GameNativeTickClock *clock,
                                          uint64_t now_ms) {
    game_state_update_native_clock(gs, clock, now_ms, 1u, true);
}

void game_state_update_native_ticks(GameState *gs, GameNativeTickClock *clock,
                                    uint64_t now_ms) {
    game_state_update_native_ticks_at_rate(gs, clock, now_ms, 1u);
}

static void update_native_move_cooldown(GameState *gs, GameMoveCooldownClock *clock,
                                        uint64_t now_ms, bool placement_pause) {
    if (!clock) return;
    bool active = gs && ((gs->mode == STATE_GAME && !gs->paused) ||
        (placement_pause && gs->mode == STATE_PAUSE && gs->paused));
    if (!gs || gs->game_type != GAME_CAPTIVE || !active ||
        gs->num_levels <= 0 || gs->move_cooldown == 0) {
        clock->initialized = false;
        clock->last_update_ms = now_ms;
        clock->tick_millis = 0;
        if (gs && !gs->move_cooldown) gs->captive_move_fraction = 0u;
        return;
    }

    if (!clock->initialized || now_ms < clock->last_update_ms) {
        if (!clock->initialized) clock->tick_millis = gs->captive_move_fraction;
        clock->initialized = true;
        clock->last_update_ms = now_ms;
        return;
    }

    uint64_t elapsed = now_ms - clock->last_update_ms;
    clock->last_update_ms = now_ms;
    /* Match the native simulation's 60 Hz cadence at any render rate.
     * Bound elapsed time after a host stall to eight simulation ticks. */
    if (elapsed > 134u) elapsed = 134u;
    uint32_t advance = (uint32_t)elapsed * 60u;
    if (advance > 8000u) advance = 8000u;
    clock->tick_millis += advance;
    while (clock->tick_millis >= 1000u && gs->move_cooldown > 0) {
        game_state_tick_move_cooldown(gs);
        clock->tick_millis -= 1000u;
    }
    gs->captive_move_fraction = (uint16_t)clock->tick_millis;
    if (gs->move_cooldown == 0) {
        gs->captive_move_fraction = 0u;
        clock->tick_millis = 0;
        clock->initialized = false;
    }
}

void game_state_update_native_move_cooldown(GameState *gs, GameMoveCooldownClock *clock,
                                            uint64_t now_ms) {
    update_native_move_cooldown(gs, clock, now_ms, false);
}

void game_state_update_placement_move_cooldown(GameState *gs, GameMoveCooldownClock *clock,
                                               uint64_t now_ms) {
    update_native_move_cooldown(gs, clock, now_ms, true);
}

static bool restore_captive_iris_records(DungeonLevel *level,
    const uint8_t *memory, size_t size, uint16_t ds) {
    for (unsigned i = 0; i < CAPTIVE_DOS_IRIS_RECORD_COUNT; ++i) {
        uint16_t position, record;
        if (!captive_dos_iris_record_read(memory, size, ds, i, &position, &record))
            return false;
        if (!position && !record) continue;
        unsigned x = position & 255u, y = position >> 8u;
        if (x >= MAP_WIDTH || y >= MAP_HEIGHT) continue;
        MapCell *cell = &level->cells[y][x];
        unsigned kind = cell->captive_code & 0x6Fu;
        if (kind != 0x42u && kind != 0x44u) continue;
        if (cell->captive_iris_index ||
            !captive_iris_restore_record(cell, record,
                                        (cell->captive_code & 0x10u) != 0u))
            return false;
    }
    return true;
}

/* A DOS map import replaces the dungeon without importing the native
 * scheduler or a verified navigation route. Discard checkpoints belonging
 * to the previous dungeon only after the new map has been validated. */
static void captive_reset_imported_runtime(GameState *gs) {
    gs->captive_runtime_active = 0u;
    gs->captive_floor_component_count = 0u;
    memset(&gs->captive_runtime, 0, sizeof(gs->captive_runtime));
    gs->captive_setup_x = gs->captive_setup_y = -1;
    gs->captive_route_index = 0u;
    memset(&gs->captive_navigation_snapshot, 0, sizeof(gs->captive_navigation_snapshot));
    gs->captive_saved_orbit_valid = 0u;
    memset(&gs->captive_saved_orbit, 0, sizeof(gs->captive_saved_orbit));
    memset(&gs->captive_saved_reveal, 0, sizeof(gs->captive_saved_reveal));
    gs->captive_view_valid = 0u;
    gs->captive_view_symbols_valid = 0u;
    gs->captive_view_focused_discovery = 0u;
}

bool game_state_new_captive_dos_handoff(GameState *gs,
                                        const uint8_t *memory,
                                        size_t memory_size) {
    return game_state_new_captive_dos_handoff_at(gs, memory, memory_size,
                                                CAPTIVE_DOS_DGROUP_SEGMENT);
}

bool game_state_new_captive_dos_handoff_at(GameState *gs,
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment) {
    if (!gs || gs->game_type != GAME_CAPTIVE || gs->mission < 1 ||
        gs->mission > 10)
        return false;

    CaptiveDosMapState source;
    CaptiveDosGmParams params;
    if (!captive_dos_dungeon_handoff_decode_at(memory, memory_size,
                                             ds_segment, &source, &params))
        return false;

    DungeonLevel imported;
    captive_gm_output_map_to_level(&imported, source.cells);
    /* A real entry handoff must be reproducible from GM's four EXEC words.
     * The raw entry tile and player coordinate alone are not enough to label
     * an arbitrary CAPPO map as authentic GM output. */
    DungeonLevel generated;
    int generated_entry_x = -1, generated_entry_y = -1;
    uint16_t return_target;
    bool at_landing = (source.cells[source.player_y * MAP_WIDTH + source.player_x]
                       & 0x7Fu) == 0x2Eu;
    if (captive_gm_build_level_with_return_target(&generated, &params, at_landing,
            &generated_entry_x, &generated_entry_y, &return_target) != 0 ||
        generated_entry_x != source.player_x || generated_entry_y != source.player_y)
        return false;
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x) {
            uint8_t actual = imported.cells[y][x].captive_code;
            uint8_t expected = generated.cells[y][x].captive_code;
            /* CAPPO changes the high marker bit on multiple cells during
             * LAND. The generated cell code remains in the low seven bits. */
            if ((actual & 0x7Fu) != (expected & 0x7Fu))
                return false;
        }
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x) {
            imported.cells[y][x].gm_source_type =
                generated.cells[y][x].gm_source_type;
            imported.cells[y][x].gm_selector =
                generated.cells[y][x].gm_selector;
            imported.cells[y][x].captive_aux = source.auxiliary[y * MAP_WIDTH + x];
        }
    CaptiveStepRecords step_records;
    if (!captive_dos_step_records_decode(memory, memory_size, ds_segment,
                                         &step_records) ||
        !restore_captive_iris_records(&imported, memory, memory_size, ds_segment))
        return false;
    /* GM's parameter-dependent boundary entry is authenticated by the exact
     * generated-map comparison above. CAPPO's generic wall predicate may
     * classify that raw generator marker as solid, so open the verified entry. */
    if (!captive_iris_is_open(imported.cells[source.player_y][source.player_x].type))
        imported.cells[source.player_y][source.player_x].type = CELL_FLOOR;

    /* Commit only after the entire source handoff has passed validation. */
    captive_reset_imported_runtime(gs);
    gs->levels[0] = imported;
    gs->num_levels = 1;
    gs->current_level = 0;
    /* Preserve the campaign mission selected before importing the child
     * generator's independent AX/BX/CX/DX words. */
    gs->captive_gm_ax = params.ax;
    gs->captive_gm_bx = params.bx;
    gs->captive_gm_cx = params.cx;
    gs->captive_gm_dx = params.dx;
    gs->captive_return_target = return_target;
    gs->captive_route_index = 0u;
    gs->captive_step_records = step_records;
    gs->party_x = source.player_x;
    gs->party_y = source.player_y;
    gs->party_dir = captive_native_direction(source.facing);
    gs->generators_total = 0;
    gs->generators_destroyed = 0;
    gs->tick = 0;
    gs->move_cooldown = 0;
    gs->captive_move_fraction = 0u;
    gs->map_overlay = false;
    gs->paused = false;
    gs->mode = STATE_GAME;
    return true;
}

bool game_state_new_captive_dos_snapshot(GameState *gs,
                                         const uint8_t *memory,
                                         size_t memory_size,
                                         uint16_t ds_segment) {
    if (!gs || gs->game_type != GAME_CAPTIVE || gs->mission < 1 ||
        gs->mission > 10)
        return false;

    CaptiveDosMapState source;
    if (!captive_dos_dungeon_snapshot_decode(memory, memory_size,
                                              ds_segment, &source))
        return false;
    CaptiveStepRecords records;
    if (!captive_dos_step_records_decode(memory, memory_size, ds_segment, &records))
        return false;

    DungeonLevel imported;
    /* Live dungeon bytes use CAPPO's state-3 movement results, not the
     * holomap stamp threshold. Keep position-list dependent features blocked
     * until their runtime records are imported. */
    captive_gm_output_map_to_level(&imported, source.cells);

    /* A live CAPPO map can have changed marker/status bits since GM generated
     * it. When the fixed low-memory words regenerate every cell's base code,
     * retain GM's exact source/selector/auxiliary provenance and parameters.
     * Compare only bit 7: it is mutable runtime state, while the low seven bits
     * are the translated cell code. Never infer generator inputs from the
     * visible layout alone. */
    CaptiveDosGmParams params = {0u, 0u, 0u, 0u};
    DungeonLevel generated;
    int generated_x, generated_y;
    uint16_t return_target = 0u;
    bool gm_provenance_valid =
        captive_dos_gm_params_decode(memory, memory_size, &params) &&
        captive_gm_build_level_with_return_target(&generated, &params, false,
            &generated_x, &generated_y, &return_target) == 0;
    if (gm_provenance_valid) {
        for (size_t i = 0; i < CAPTIVE_DOS_MAP_SIZE; ++i) {
            uint8_t live_code = source.cells[i];
            uint8_t generated_code =
                generated.cells[i / MAP_WIDTH][i % MAP_WIDTH].captive_code;
            if ((live_code & 0x7Fu) != (generated_code & 0x7Fu)) {
                gm_provenance_valid = false;
                break;
            }
        }
    }
    for (size_t i = 0; i < CAPTIVE_DOS_MAP_SIZE; ++i)
        imported.cells[i / MAP_WIDTH][i % MAP_WIDTH].captive_aux = source.auxiliary[i];
    if (gm_provenance_valid) {
        for (size_t i = 0; i < CAPTIVE_DOS_MAP_SIZE; ++i) {
            MapCell *live = &imported.cells[i / MAP_WIDTH][i % MAP_WIDTH];
            const MapCell *original =
                &generated.cells[i / MAP_WIDTH][i % MAP_WIDTH];
            live->gm_source_type = original->gm_source_type;
            live->gm_selector = original->gm_selector;
        }
    }
    if (!restore_captive_iris_records(&imported, memory, memory_size, ds_segment))
        return false;

    /* The original dungeon runtime may be several steps past GM's boundary
     * marker. Keep the authenticated live player cell walkable regardless. */
    if (!captive_iris_is_open(imported.cells[source.player_y][source.player_x].type))
        imported.cells[source.player_y][source.player_x].type = CELL_FLOOR;

    captive_reset_imported_runtime(gs);
    gs->levels[0] = imported;
    gs->num_levels = 1;
    gs->current_level = 0;
    gs->party_x = source.player_x;
    gs->party_y = source.player_y;
    gs->party_dir = captive_native_direction(source.facing);
    gs->captive_step_records = records;
    gs->captive_gm_ax = gm_provenance_valid ? params.ax : 0u;
    gs->captive_gm_bx = gm_provenance_valid ? params.bx : 0u;
    gs->captive_gm_cx = gm_provenance_valid ? params.cx : 0u;
    gs->captive_gm_dx = gm_provenance_valid ? params.dx : 0u;
    gs->captive_return_target = gm_provenance_valid ? return_target : 0u;
    gs->captive_route_index = 0u;
    gs->generators_total = 0;
    gs->generators_destroyed = 0;
    gs->tick = 0;
    gs->move_cooldown = 0;
    gs->captive_move_fraction = 0u;
    gs->map_overlay = false;
    gs->paused = false;
    gs->mode = STATE_GAME;
    return true;
}

bool game_state_floor_destination(const GameState *gs, int direction,
                                  int *level, int *out_x, int *out_y) {
    if (!gs || !level || !out_x || !out_y ||
        (direction != -1 && direction != 1)) return false;
    if (gs->num_levels < 1 || gs->num_levels > MAX_LEVELS ||
        gs->current_level < 0 || gs->current_level >= gs->num_levels ||
        gs->current_level >= MAX_LEVELS ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT) return false;

    const DungeonLevel *current = &gs->levels[gs->current_level];
    CellType required = direction > 0 ? CELL_STAIRS_DOWN : CELL_STAIRS_UP;
    if (current->cells[gs->party_y][gs->party_x].type != required) return false;

    int destination = gs->current_level + direction;
    if (destination < 0 || destination >= gs->num_levels) return false;
    CellType arrival = direction > 0 ? CELL_STAIRS_UP : CELL_STAIRS_DOWN;
    for (int y = 0; y < MAP_HEIGHT; y++) {
        for (int x = 0; x < MAP_WIDTH; x++) {
            if (gs->levels[destination].cells[y][x].type == arrival) {
                *level = destination;
                *out_x = x;
                *out_y = y;
                return true;
            }
        }
    }
    return false;
}

bool game_state_change_floor(GameState *gs, int direction) {
    int level, x, y;
    if (!game_state_floor_destination(gs, direction, &level, &x, &y))
        return false;
    if (gs->game_type == GAME_CAPTIVE) {
        MapCell *origin = &gs->levels[gs->current_level].cells[gs->party_y][gs->party_x];
        MapCell *arrival = &gs->levels[level].cells[y][x];
        if (gs->captive_runtime_active) {
            gs->captive_runtime.camera_preview = false;
            bool underlay = (arrival->flags & 0x80u) != 0u;
            origin->flags = (uint8_t)((origin->flags & (uint8_t)~0x80u) |
                (gs->captive_runtime.party_marker_underlay ? 0x80u : 0u));
            gs->captive_runtime.party_marker_underlay = underlay;
            arrival->flags |= 0x80u;
        } else {
            if (origin->gm_source_type != UINT16_MAX)
                origin->flags = (uint8_t)((origin->flags & (uint8_t)~0x80u) |
                                          (origin->captive_code & 0x80u));
            if (arrival->gm_source_type != UINT16_MAX) arrival->flags |= 0x80u;
        }
        origin->flags |= MAP_CELL_FLAG_VISITED;
        arrival->flags |= MAP_CELL_FLAG_VISITED;
        /* Floor transitions must reveal the arrival neighborhood just like
         * other party relocations. The map uses the auxiliary visibility bit. */
        captive_reveal_auxiliary(&gs->levels[level], x, y);
    }
    gs->current_level = level;
    gs->party_x = x;
    gs->party_y = y;
    return true;
}

bool game_state_complete_mission(GameState *gs) {
    if (!gs || gs->game_type != GAME_CAPTIVE || gs->generators_total <= 0 ||
        gs->generators_destroyed != gs->generators_total)
        return false;

    if (gs->mission >= 10) {
        gs->mode = STATE_VICTORY;
    } else {
        gs->mode = STATE_HOLAMAP;
    }
    return true;
}
