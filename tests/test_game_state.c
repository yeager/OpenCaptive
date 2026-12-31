#include "game_state.h"
#include "captive_map_route.h"
#include "custom_features.h"
#include "captive_power_recovery.h"
#include "inventory.h"
#include "captive_data.h"
#include "captive_dos_map.h"
#include "captive_dos_map_load.h"
#include "captive_iris.h"
#include "captive_gm_generator.h"
#include "combat.h"
#include "captive_actor.h"
#include "captive_combat_math.h"
#include "captive_components.h"
#include "puzzle.h"
#include "xp_level.h"
#include "test_game_state_fixture.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static int generator_count(const GameState *gs) {
    int count = 0;
    for (int level = 0; level < gs->num_levels; level++)
        for (int y = 0; y < MAP_HEIGHT; y++)
            for (int x = 0; x < MAP_WIDTH; x++)
                count += gs->levels[level].cells[y][x].type == CELL_GENERATOR;
    return count;
}

static void test_captive_computer_panel_selection(void) {
    GameState *gs = calloc(1u, sizeof(*gs));
    CaptiveGmWork *work = malloc(sizeof(*work));
    assert(gs && work);
    game_state_init(gs, GAME_CAPTIVE, 1);
    gs->mode = STATE_GAME;
    gs->num_levels = 1;
    gs->current_level = 0;
    gs->captive_runtime_active = 1u;
    gs->captive_gm_ax = 3u;
    gs->captive_gm_bx = 2u;
    gs->captive_gm_dx = 1u;
    captive_gm_generate(work, 3u, 2u, 0u, 1u);
    unsigned tested = 0u;
    for (unsigned i = 0u; i < 9u; ++i) {
        uint16_t pos = captive_gm_wget(work, CAPTIVE_GM_PANEL_RECORDS + 2u * i);
        unsigned x = pos & 255u, y = pos >> 8u;
        if (x == 0u || x >= MAP_WIDTH || y >= MAP_HEIGHT) continue;
        gs->party_x = (int)x - 1;
        gs->party_y = (int)y;
        gs->party_dir = DIR_EAST;
        uint8_t raw = work->b[CAPTIVE_GM_OUTPUT_MAP + y * MAP_WIDTH + x];
        assert((raw & 0x7eu) == 0x2cu);
        gs->levels[0].cells[y][x].captive_code = raw;
        unsigned selected = 0u;
        assert(game_state_captive_select_panel(gs, &selected));
        assert(selected == i + 1u && gs->captive_runtime.selected_panel == selected);
        gs->paused = true;
        assert(!game_state_captive_select_panel(gs, &selected));
        gs->paused = false;
        gs->levels[0].cells[y][x].captive_code = 0x2eu;
        assert(!game_state_captive_select_panel(gs, &selected));
        ++tested;
    }
    assert(tested);
    free(work);
    free(gs);
}

static bool test_link_destination_blocked(const void *context, int level, int x, int y) {
    const int *blocked_x = context;
    return blocked_x && level == 0 && x == *blocked_x && y == 12;
}

static void test_captive_generated_link_step(void) {
    GameState *gs = calloc(1u, sizeof(*gs));
    assert(gs);
    test_game_state_init_with_droids(gs, GAME_CAPTIVE, 1);
    gs->num_levels = 1;
    gs->current_level = 0;
    gs->captive_runtime_active = 1u;
    gs->party_x = 10;
    gs->party_y = 10;
    memset(gs->captive_runtime.links, 0xff, sizeof(gs->captive_runtime.links));
    uint8_t record[] = {11, 10, 20, 12, 21, 12};
    memcpy(gs->captive_runtime.links, record, sizeof(record));
    MapCell *source = &gs->levels[0].cells[10][11];
    MapCell *destination = &gs->levels[0].cells[12][20];
    source->type = destination->type = CELL_FLOOR;
    source->captive_code = 0x36u;
    destination->captive_code = 0x20u;
    source->flags = destination->flags = 0u;
    int x, y;
    game_state_captive_step_endpoint(gs, 11, 10, &x, &y);
    assert(x == 20 && y == 12 && gs->captive_runtime.links[0] == 11u);
    game_state_captive_step_endpoint(gs, 10, 10, &x, &y);
    assert(x == 10 && y == 10);
    int blocked_x = 20;
    assert(!game_state_move_party_guarded(gs, 1, 0, test_link_destination_blocked, &blocked_x));
    assert(gs->party_x == 10 && gs->party_y == 10 && gs->captive_runtime.links[0] == 11u);
    assert(destination->captive_code == 0x20u && destination->flags == 0u &&
           !gs->captive_runtime.map_carved);
    blocked_x = -1;
    assert(game_state_move_party_guarded(gs, 1, 0, test_link_destination_blocked, &blocked_x));
    assert(game_state_relocate_party(gs, 10, 10));
    memcpy(gs->captive_runtime.links, record, sizeof(record));
    destination->captive_code = 0x20u;
    gs->captive_runtime.map_carved = false;
    destination->flags = 0u;
    source->flags = 0u;
    assert(game_state_move_party(gs, 1, 0));
    assert(gs->party_x == 20 && gs->party_y == 12);
    assert(destination->captive_code == 0u && (destination->flags & 0x80u));
    assert(gs->captive_runtime.links[0] == 0xffu &&
           gs->captive_runtime.links[1] == 0x20u && gs->captive_runtime.map_carved);
    assert(!(source->flags & 0x80u));
    game_state_captive_step_endpoint(gs, 11, 10, &x, &y);
    assert(x == 11 && y == 10);
    /* A linked step must resolve floor events at its destination. */
    assert(game_state_relocate_party(gs, 10, 10));
    memcpy(gs->captive_runtime.links, record, sizeof(record));
    gs->levels[0].cells[12][30].type = CELL_FLOOR;
    gs->levels[0].cells[12][31].type = CELL_FLOOR;
    PuzzleList events = {0};
    events.num_puzzles = 2;
    events.puzzles[0] = (Puzzle){.type = PUZZLE_TELEPORTER_TRAP, .level = 0,
        .x = 11, .y = 10, .target_x = 30, .target_y = 12};
    events.puzzles[1] = (Puzzle){.type = PUZZLE_TELEPORTER_TRAP, .level = 0,
        .x = 20, .y = 12, .target_x = 31, .target_y = 12};
    assert(game_state_move_party(gs, 1, 0));
    assert(gs->party_x == 20 && gs->party_y == 12);
    puzzle_check_party_step_guarded(&events, gs, NULL, NULL);
    assert(gs->party_x == 31 && gs->party_y == 12);
    free(gs);
}

static void test_captive_navigation_probe_reset(void) {
    GameState *gs = calloc(1, sizeof(*gs));
    assert(gs);
    game_state_init(gs, GAME_CAPTIVE, 1);
    for (unsigned d = 0; d < 4; ++d) {
        Droid *droid = &gs->droids[d];
        droid->captive_components_valid = true;
        droid->items[0] = ITEM_ID_PLANET_PROBE;
        droid->items[1] = ITEM_ID_DROID_CHIP;
        memcpy(droid->captive_components[2], (uint8_t[]){1, 0x5b, 3, 4}, 4);
        memcpy(droid->captive_components[3], (uint8_t[]){1, 0x5c, 3, 4}, 4);
        memcpy(droid->captive_carried_extra[22], (uint8_t[]){0, 0x5b, 0, 0}, 4);
        memcpy(droid->captive_carried_extra[0], (uint8_t[]){0, 0x63, 0, 0}, 4);
    }
    game_state_clear_navigation_probes(gs);
    for (unsigned d = 0; d < 4; ++d) {
        const Droid *droid = &gs->droids[d];
        assert(!droid->items[0] && droid->items[1] == ITEM_ID_DROID_CHIP);
        assert(!memcmp(droid->captive_components[2], (uint8_t[4]){0}, 4));
        assert(!memcmp(droid->captive_components[3], (uint8_t[]){1, 0x5c, 3, 4}, 4));
        assert(!memcmp(droid->captive_carried_extra[22], (uint8_t[4]){0}, 4));
        assert(droid->captive_carried_extra[0][1] == 0x63);
    }
    free(gs);
}

static void test_captive_probe_discovery(void) {
    GameState *gs = calloc(1, sizeof(*gs));
    assert(gs);
    game_state_init(gs, GAME_CAPTIVE, 1);
    assert(gs->captive_discovery_mask == 1u);
    gs->droids[2].items[4] = ITEM_ID_PLANET_PROBE;
    uint8_t type = 0;
    assert(!game_state_drop_planet_probe(gs, 2, 4, &type));
    gs->mode = STATE_HOLAMAP;
    int droid = -1, slot = -1;
    gs->droids[0].items[9] = ITEM_ID_PLANET_PROBE;
    gs->droids[3].items[0] = ITEM_ID_PLANET_PROBE;
    assert(game_state_next_planet_probe(gs, &droid, &slot) && droid == 3 && slot == 0);
    assert(game_state_next_planet_probe(gs, &droid, &slot) && droid == 2 && slot == 4);
    assert(game_state_next_planet_probe(gs, &droid, &slot) && droid == 0 && slot == 9);
    assert(game_state_next_planet_probe(gs, &droid, &slot) && droid == 3 && slot == 0);
    assert(game_state_cycle_planet_probe(gs, &droid, &slot, -1) && droid == 0 && slot == 9);
    assert(game_state_cycle_planet_probe(gs, &droid, &slot, -1) && droid == 2 && slot == 4);
    assert(game_state_cycle_planet_probe(gs, &droid, &slot, -1) && droid == 3 && slot == 0);
    droid = slot = -1;
    assert(game_state_cycle_planet_probe(gs, &droid, &slot, -1) && droid == 0 && slot == 9);
    assert(!game_state_cycle_planet_probe(gs, &droid, &slot, 0) && droid == 0 && slot == 9);
    /* A swap changes the next displayed tab without changing record identity. */
    gs->captive_party_order[0] = 0u;
    gs->captive_party_order[3] = 3u;
    droid = slot = -1;
    assert(game_state_next_planet_probe(gs, &droid, &slot) && droid == 0 && slot == 9);
    assert(game_state_next_planet_probe(gs, &droid, &slot) && droid == 2 && slot == 4);
    assert(game_state_next_planet_probe(gs, &droid, &slot) && droid == 3 && slot == 0);
    gs->captive_party_order[3] = 0u;
    assert(!game_state_next_planet_probe(gs, &droid, &slot) && droid == 3 && slot == 0);
    gs->captive_party_order[3] = 3u;
    droid = 4;
    assert(!game_state_next_planet_probe(gs, &droid, &slot) && droid == 4 && slot == 0);
    gs->droids[0].items[9] = gs->droids[3].items[0] = 0u;
    assert(!game_state_drop_planet_probe(gs, 2, 3, &type));
    assert(!game_state_drop_planet_probe(gs, 4, 4, &type));
    assert(!game_state_drop_planet_probe(gs, 2, 10, &type));
    assert(gs->droids[2].items[4] == ITEM_ID_PLANET_PROBE);
    assert(!game_state_begin_planet_probe(gs, 2, 4, NULL));
    gs->droids[2].captive_components_valid = true;
    gs->droids[2].captive_components[4][1] = 3u;
    assert(game_state_begin_planet_probe(gs, 2, 4, &type) && type == 2u);
    assert(gs->captive_discovery_mask == 1u && gs->droids[2].items[4] == 0u);
    assert(gs->droids[2].captive_components[4][1] == 3u);
    assert(!game_state_begin_planet_probe(gs, 2, 4, &type));
    assert(gs->captive_discovery_mask == 1u);
    gs->droids[2].items[4] = ITEM_ID_PLANET_PROBE;
    assert(game_state_drop_planet_probe(gs, 2, 4, &type) && type == 2u);
    assert(gs->captive_discovery_mask == 3u && gs->droids[2].items[4] == 0u);
    gs->droids[2].captive_components_valid = true;
    gs->droids[2].captive_carried_extra[22][1] = 91u;
    gs->droids[2].items[4] = ITEM_ID_PLANET_PROBE;
    droid = 2;
    slot = 4;
    assert(game_state_next_planet_probe(gs, &droid, &slot) && droid == 2 && slot == 32);
    assert(game_state_cycle_planet_probe(gs, &droid, &slot, -1) && droid == 2 && slot == 4);
    gs->droids[2].captive_carried_extra[22][2] = 1u;
    assert(!game_state_begin_planet_probe(gs, 2, 32, &type));
    gs->droids[2].captive_carried_extra[22][2] = 0u;
    assert(game_state_begin_planet_probe(gs, 2, 32, &type) && type == 3u);
    assert(gs->droids[2].captive_carried_extra[22][1] == 0u);
    /* A packed primary slot must be selectable and consumed without
     * leaving a second representation behind. */
    gs->droids[2].captive_components[5][1] = 91u;
    gs->droids[2].captive_components[5][2] = 1u;
    assert(!game_state_begin_planet_probe(gs, 2, 5, &type));
    gs->droids[2].captive_components[5][2] = 0u;
    assert(game_state_begin_planet_probe(gs, 2, 5, &type) && type == 3u);
    assert(!gs->droids[2].captive_components[5][1]);
    gs->droids[2].items[4] = 0u;
    gs->captive_discovery_mask = 0x03FFu;
    gs->droids[2].items[4] = ITEM_ID_PLANET_PROBE;
    assert(game_state_drop_planet_probe(gs, 2, 4, &type) && type == 11u);
    assert(gs->captive_discovery_mask == 0x07FFu && gs->droids[2].items[4] == 0u);
    gs->droids[2].items[4] = ITEM_ID_PLANET_PROBE;
    assert(!game_state_drop_planet_probe(gs, 2, 4, &type));
    assert(gs->droids[2].items[4] == ITEM_ID_PLANET_PROBE);
    free(gs);
}

static void test_captive_combat_redirect_redraw(void) {
    GameState *gs = calloc(1u, sizeof(*gs));
    CreatureList *actors = calloc(1u, sizeof(*actors));
    CaptiveGmWork *work = malloc(sizeof(*work));
    uint8_t *module = calloc(0x20000u, 1u);
    assert(gs && actors && work && module);
    bool tested = false;
    for (unsigned depth = 1u; depth <= 32u && !tested; ++depth) {
        captive_gm_generate(work, depth, 1u, 0u, 0u);
        CaptiveGmSpawnGroup groups[256];
        size_t count = 0u;
        assert(captive_gm_spawn_groups_decode(work, groups, 256u, &count));
        for (size_t i = 0u; i < count && !tested; ++i) {
            uint16_t pos = groups[i].packed_position, destination;
            if (groups[i].instance_count != 1u ||
                !captive_combat_redraw_destination(pos, work->b, &destination) ||
                destination == pos) continue;
            game_state_init(gs, GAME_CAPTIVE, 1);
            gs->num_levels = 1;
            gs->captive_runtime_active = 1u;
            gs->captive_gm_ax = depth;
            gs->captive_gm_bx = 1u;
            assert(captive_dungeon_schedule_init(&gs->captive_runtime.schedule,
                                                 work, (CaptiveSpawnClock){0}));
            uint8_t species;
            uint16_t hp, offset = groups[i].record_offset;
            if (!captive_dungeon_schedule_instance_stats(&gs->captive_runtime.schedule,
                    offset, 0u, &species, &hp) || !hp) continue;
            size_t header = offset - CAPTIVE_DUNGEON_RECORD_START;
            gs->captive_runtime.schedule.records[header + 4u] |= 0x80u;
            gs->levels[0].cells[pos >> 8u][pos & 255u].captive_code = 0x30u;
            gs->levels[0].cells[destination >> 8u][destination & 255u].captive_code = 0x20u;
            actors->num_creatures = 1;
            actors->creatures[0] = (Creature){.type = (CreatureType)species, .active = true,
                .level = 0, .x = pos & 255u, .y = pos >> 8u, .hp_max = hp,
                .captive_group_offset = offset};
            combat_captive_set_death_module(module, 0x20000u);
            combat_register_kill(gs, actors, &actors->creatures[0]);
            assert(gs->levels[0].cells[destination >> 8u][destination & 255u].captive_code == 0x21u);
            assert(gs->levels[0].cells[pos >> 8u][pos & 255u].captive_code == 0x30u);
            tested = true;
        }
    }
    assert(tested);
    combat_captive_set_death_module(NULL, 0u);
    free(module); free(work); free(actors); free(gs);
}

static void test_captive_combat_passage_redraw(void) {
    GameState *gs = calloc(1u, sizeof(*gs));
    CreatureList *actors = calloc(1u, sizeof(*actors));
    CaptiveGmWork *work = malloc(sizeof(*work));
    uint8_t *module = calloc(0x20000u, 1u);
    assert(gs && actors && work && module);
    captive_gm_generate(work, 21u, 1u, 0u, 0u);
    CaptiveGmSpawnGroup groups[256];
    size_t count = 0u;
    assert(captive_gm_spawn_groups_decode(work, groups, 256u, &count));
    bool tested = false;
    for (size_t i = 0u; i < count && !tested; ++i) {
        uint16_t pos = groups[i].packed_position;
        unsigned x = pos & 255u, y = pos >> 8u;
        if (groups[i].instance_count != 1u || x < 2u || y < 2u) continue;
        bool duplicate = false;
        for (size_t j = 0u; j < count; ++j)
            if (j != i && groups[j].packed_position == pos) duplicate = true;
        if (duplicate) continue;
        game_state_init(gs, GAME_CAPTIVE, 1);
        gs->num_levels = 1;
        gs->captive_runtime_active = 1u;
        gs->captive_gm_ax = 21u;
        gs->captive_gm_bx = 1u;
        assert(captive_dungeon_schedule_init(&gs->captive_runtime.schedule,
                                             work, (CaptiveSpawnClock){0}));
        uint8_t species;
        uint16_t hp, offset = groups[i].record_offset;
        if (!captive_dungeon_schedule_instance_stats(&gs->captive_runtime.schedule,
                offset, 0u, &species, &hp) || !hp) continue;
        size_t header = offset - CAPTIVE_DUNGEON_RECORD_START;
        gs->captive_runtime.schedule.records[header + 4u] |= 0x80u;
        gs->captive_runtime.passages[0] = (CaptivePassageRecord){pos, 2u, 3u, 1u};
        assert(captive_cappo_placement_reset(&gs->captive_runtime.slots, 0u));
        /* The first redraw opens 23h to 21h. The random second redraw
         * clears bit zero before the enclosing instance is removed. */
        gs->levels[0].cells[y][x].captive_code = 0x23u;
        gs->captive_runtime.effect_random = UINT16_MAX;
        actors->num_creatures = 1;
        actors->creatures[0] = (Creature){.type = (CreatureType)species, .active = true,
            .level = 0, .x = (int)x, .y = (int)y, .hp_max = hp, .captive_group_offset = offset};
        uint8_t value = gs->captive_runtime.schedule.records[header + 13u];
        gs->droids[0].hp = gs->droids[0].hp_max = 100;
        gs->droids[0].character_values[2] = 2u;
        uint32_t initial_xp = gs->droids[0].xp;
        combat_captive_set_death_module(module, 0x20000u);
        combat_register_kill(gs, actors, &actors->creatures[0]);
        assert(gs->levels[0].cells[y][x].captive_code == 0x20u);
        assert(!gs->captive_runtime.passages[0].active);
        assert(gs->captive_runtime.slots.slots[8u + 4u] == 15u);
        assert(gs->captive_runtime.slots.slots[16u + 4u] == 255u);
        assert(!actors->creatures[0].active && !actors->creatures[0].captive_group_offset);
        assert(gs->captive_runtime.schedule.death_count == 1u);
        assert(gs->droids[0].xp == initial_xp + 2u * (value + 3u + 21u) * 12u);
        tested = true;
    }
    assert(tested);
    combat_captive_set_death_module(NULL, 0u);
    free(module); free(work); free(actors); free(gs);
}

static void test_native_weapon_group_hit(void) {
    GameState *gs = calloc(1u, sizeof(*gs));
    CreatureList *actors = calloc(1u, sizeof(*actors));
    CaptiveGmWork *work = malloc(sizeof(*work));
    assert(gs && actors && work);
    captive_gm_generate(work, 21u, 1u, 0u, 0u);
    CaptiveGmSpawnGroup groups[256];
    size_t count = 0u;
    assert(captive_gm_spawn_groups_decode(work, groups, 256u, &count));
    bool tested = false;
    for (size_t i = 0u; i < count && !tested; ++i) {
        unsigned x = groups[i].packed_position & 255u, y = groups[i].packed_position >> 8u;
        if (!x || x >= MAP_WIDTH || y >= MAP_HEIGHT) continue;
        game_state_init(gs, GAME_CAPTIVE, 1);
        gs->num_levels = 1;
        gs->current_level = 0;
        gs->captive_runtime_active = true;
        assert(captive_dungeon_schedule_init(&gs->captive_runtime.schedule,
                                             work, (CaptiveSpawnClock){0}));
        uint16_t offset = groups[i].record_offset, hp;
        uint8_t species;
        if (!captive_dungeon_schedule_instance_stats(&gs->captive_runtime.schedule,
                offset, 0u, &species, &hp) || hp < 100u) continue;
        size_t at = offset - CAPTIVE_DUNGEON_RECORD_START + 8u;
        uint8_t *record = gs->captive_runtime.schedule.records + at;
        record[4] = 0u;
        gs->party_x = (int)x - 1;
        gs->party_y = (int)y;
        gs->party_dir = DIR_EAST;
        gs->levels[0].cells[y][x].type = CELL_FLOOR;
        gs->droids[0].hp = gs->droids[0].hp_max = 100;
        gs->droids[0].energy = 100;
        gs->droids[0].weapons[0] = 13u;
        gs->droids[0].weapon_damage = 0x2104u;
        actors->num_creatures = 1;
        Creature *actor = &actors->creatures[0];
        *actor = (Creature){.type = (CreatureType)species, .hp = hp, .hp_max = hp,
            .x = (int)x, .y = (int)y, .level = 0, .active = true,
            .captive_group_offset = offset};
        for (unsigned mode = 0u; mode < 2u; ++mode) {
            CaptiveGroupHitState expected;
            CaptiveGroupHitResult result;
            uint16_t seed = 0u;
            do {
                expected = (CaptiveGroupHitState){.state = record[0], .health = (uint16_t)actor->hp,
                                                 .random = seed++};
                result = captive_cappo_group_hit(&expected, record[4], 1057u);
            } while (result != (mode ? CAPTIVE_GROUP_HIT : CAPTIVE_GROUP_MISS));
            gs->captive_runtime.combat_random = (uint16_t)(seed - 1u);
            assert(combat_droid_attack(gs, actors, 0));
            assert(actor->active && actor->hp == expected.health);
            assert(record[0] == expected.state && gs->captive_runtime.combat_random == expected.random);
            uint16_t recorded;
            uint8_t recorded_species;
            assert(captive_dungeon_schedule_instance_stats(&gs->captive_runtime.schedule,
                offset, 0u, &recorded_species, &recorded) && recorded == expected.health);
        }
        /* CAPPO treats exact subtraction to zero as a live instance.
         * A later successful hit takes the death continuation. */
        assert(captive_dungeon_schedule_update_health(&gs->captive_runtime.schedule,
            offset, 0u, groups[i].packed_position, 1u));
        actor->hp = 1u;
        record[4] = 255u;
        for (unsigned mode = 0u; mode < 2u; ++mode) {
            uint16_t seed = 0u;
            CaptiveGroupHitState expected;
            CaptiveGroupHitResult result;
            do {
                expected = (CaptiveGroupHitState){.state = record[0], .health = 1u, .random = seed++};
                if (mode) expected.health = 0u;
                result = captive_cappo_group_hit(&expected, record[4], 1057u);
            } while (result != (mode ? CAPTIVE_GROUP_DEATH : CAPTIVE_GROUP_HIT) ||
                     (!mode && expected.health != 0u));
            gs->captive_runtime.combat_random = (uint16_t)(seed - 1u);
            assert(combat_droid_attack(gs, actors, 0));
            assert(actor->hp == 0u && actor->active == !mode);
        }
        tested = true;
    }
    assert(tested);
    free(work); free(actors); free(gs);
}

static void test_captive_combat_surviving_group_flag(void) {
    GameState *gs = calloc(1u, sizeof(*gs));
    CreatureList *actors = calloc(1u, sizeof(*actors));
    CaptiveGmWork *work = malloc(sizeof(*work));
    assert(gs && actors && work);
    captive_gm_generate(work, 21u, 1u, 0u, 0u);
    CaptiveGmSpawnGroup groups[256];
    size_t count = 0u;
    assert(captive_gm_spawn_groups_decode(work, groups, 256u, &count));
    bool tested = false;
    for (size_t i = 0u; i < count && !tested; ++i) {
        if (groups[i].instance_count < 2u) continue;
        for (unsigned trial = 0u; trial < 2u; ++trial) {
            game_state_init(gs, GAME_CAPTIVE, 1);
            gs->num_levels = 1;
            gs->captive_runtime_active = 1u;
            assert(captive_dungeon_schedule_init(&gs->captive_runtime.schedule,
                                                 work, (CaptiveSpawnClock){0}));
            uint16_t offset = groups[i].record_offset, hp;
            uint8_t species;
            if (!captive_dungeon_schedule_instance_stats(&gs->captive_runtime.schedule,
                    offset, 0u, &species, &hp) || !hp) break;
            size_t header = offset - CAPTIVE_DUNGEON_RECORD_START;
            gs->captive_runtime.schedule.records[header + 5u] |= 8u;
            gs->captive_runtime.selector_random = trial ? 0x10b9u : 0x10b8u;
            gs->captive_runtime.effect_random = UINT16_MAX;
            *actors = (CreatureList){0};
            actors->num_creatures = 1;
            Creature *actor = &actors->creatures[0];
            *actor = (Creature){.type = (CreatureType)species, .active = true,
                .level = 0, .x = groups[i].packed_position & 255u,
                .y = groups[i].packed_position >> 8u, .hp_max = hp,
                .captive_group_offset = offset};
            gs->levels[0].cells[actor->y][actor->x].captive_code = 0x21u;
            combat_register_kill(gs, actors, actor);
            assert(!actor->active && !actor->captive_group_offset);
            assert(!!(gs->captive_runtime.schedule.records[header + 5u] & 8u) == !!trial);
            assert(gs->levels[0].cells[actor->y][actor->x].captive_code ==
                   (groups[i].instance_count == 2u ? 0x20u : 0x21u));
            if (trial) tested = true;
        }
    }
    assert(tested);
    free(work); free(actors); free(gs);
}

static void test_captive_probe_guard_clipboard(void) {
    GameState *gs = calloc(1u, sizeof(*gs));
    CreatureList *actors = calloc(1u, sizeof(*actors));
    CaptiveGmWork *work = malloc(sizeof(*work));
    uint8_t *module = calloc(0x20000u, 1u);
    assert(gs && actors && work && module);
    size_t data = 0x0e3fu * 16u;
    module[data + 0xa163u] = 0x42u;
    module[data + 0xa227u + 2u * 0x1fu] = 0x71u;
    combat_captive_set_death_module(module, 0x20000u);
    game_state_init(gs, GAME_CAPTIVE, 1);
    gs->mode = STATE_GAME;
    gs->num_levels = 1;
    gs->captive_runtime_active = 1u;
    gs->captive_gm_ax = 21u;
    gs->captive_gm_bx = 1u;
    captive_gm_generate(work, 21u, 1u, 0u, 0u);
    CaptiveGmSpawnGroup groups[256];
    size_t count = 0u;
    assert(captive_gm_spawn_groups_decode(work, groups, 256u, &count));
    unsigned seen = 0u;
    bool compacted_guard = false;
    for (size_t i = 0u; i < count; ++i) {
        unsigned index;
        if (!captive_gm_probe_clipboard_index(work, groups[i].record_offset, &index)) continue;
        assert(captive_dungeon_schedule_init(&gs->captive_runtime.schedule, work,
                                              (CaptiveSpawnClock){0}));
        uint16_t live_offset = groups[i].record_offset;
        if (i > 0u) {
            CaptiveGroupRemoval removal;
            assert(captive_dungeon_schedule_remove_instance(&gs->captive_runtime.schedule,
                groups[0].record_offset, 0u, groups[0].packed_position, &removal));
            live_offset = (uint16_t)(live_offset - removal.removed_bytes);
            compacted_guard = true;
        }
        uint8_t species;
        assert(captive_dungeon_schedule_instance_species(&gs->captive_runtime.schedule,
                    live_offset, 0u, &species));
        int x = groups[i].packed_position & 255u, y = groups[i].packed_position >> 8u;
        Creature *guard = &actors->creatures[0];
        *guard = (Creature){.type = (CreatureType)species, .active = true, .level = 0, .x = x, .y = y,
                            .hp_max = 1, .captive_group_offset = live_offset};
        Creature original = *guard;
        size_t instance = live_offset - CAPTIVE_DUNGEON_RECORD_START + 8u;
        gs->captive_runtime.schedule.records[instance] = 0x1fu;
        gs->captive_runtime.schedule.records[instance - 3u] |= 0x10u;
        CaptiveDungeonSchedule original_schedule = gs->captive_runtime.schedule;
        uint8_t reward_value = original_schedule.records[instance + 5u];
        uint8_t selector = original_schedule.records[instance + 1u];
        assert(captive_cappo_placement_reset(&gs->captive_runtime.slots, 0u));
        gs->captive_runtime.return_result = 0u;
        gs->droids[0].chip_installed = true;
        gs->droids[0].character_values[2] = 3u;
        gs->droids[0].xp = 100u;
        actors->num_creatures = 1;
        gs->levels[0].cells[y][x].item_id = 0u;
        combat_register_kill(gs, actors, guard);
        assert(gs->captive_runtime.schedule.death_count == 1u);
        assert(gs->captive_runtime.return_result == 4u);
        const uint8_t *placed = gs->captive_runtime.slots.slots + gs->captive_runtime.slots.cursor;
        assert(placed[0] == x && placed[1] == y && placed[2] == 0x42u &&
               placed[3] == 0x65u && placed[4] == 0x1fu &&
               placed[5] == (selector & 15u) && placed[6] == 0x14u && placed[7] == 1u);
        assert(gs->droids[0].xp == 100u + 3u * (reward_value + 3u + 21u) * 12u);
        assert(!guard->active && guard->respawn_timer == 0 && !guard->captive_group_offset);
        assert(gs->levels[0].cells[y][x].item_id ==
               (index ? ITEM_ID_PROBE_CLIPBOARD_1 : ITEM_ID_PROBE_CLIPBOARD_0));
        guard->active = true;
        combat_register_kill(gs, actors, guard);
        assert(!guard->active && guard->respawn_timer == 600);
        assert(gs->levels[0].cells[y][x].item_id ==
               (index ? ITEM_ID_PROBE_CLIPBOARD_1 : ITEM_ID_PROBE_CLIPBOARD_0));
        /* An existing floor item must not destroy the mission clipboard. */
        gs->captive_runtime.schedule = original_schedule;
        *guard = original;
        gs->levels[0].cells[y][x].item_id = 13u;
        /* Ordinary drops may already fill their share of the floor bank. */
        gs->captive_floor_component_count = CAPTIVE_FLOOR_COMPONENT_GENERAL_CAPACITY;
        for (unsigned slot = 0u; slot < CAPTIVE_FLOOR_COMPONENT_GENERAL_CAPACITY; ++slot)
            gs->captive_floor_components[slot] =
                (CaptiveFloorComponent){(uint8_t)(x == 0 ? 1 : 0), 0u, {0u, 91u, 0u, 0u}, false};
        unsigned floor_count = gs->captive_floor_component_count;
        combat_register_kill(gs, actors, guard);
        assert(!guard->active && !guard->respawn_timer);
        assert(gs->levels[0].cells[y][x].item_id == 13u);
        assert(gs->captive_floor_component_count == floor_count + 1u);
        gs->party_x = x;
        gs->party_y = y;
        gs->selected_droid = 0;
        gs->droids[0].chip_installed = true;
        gs->droids[0].captive_components_valid = true;
        assert(game_state_captive_collect_floor_item(gs) == CAPTIVE_PICKUP_COLLECTED);
        assert(game_state_captive_collect_floor_item(gs) == CAPTIVE_PICKUP_COLLECTED);
        assert(gs->captive_floor_component_count == floor_count);
        bool recovered = false;
        for (unsigned slot = 0u; slot < CAPTIVE_COMBAT_SLOT_COUNT; ++slot)
            recovered |= gs->droids[0].items[slot] ==
                (index ? ITEM_ID_PROBE_CLIPBOARD_1 : ITEM_ID_PROBE_CLIPBOARD_0);
        assert(recovered);
        gs->captive_floor_component_count = 0u;
        memset(&gs->droids[0], 0, sizeof(gs->droids[0]));
        seen |= 1u << index;
    }
    assert((seen & 1u) && compacted_guard);
    combat_captive_set_death_module(NULL, 0u);
    free(module); free(work); free(actors); free(gs);
}

static void test_captive_name_stats_match_cappo_initializer(void) {
    uint8_t stats[3] = {0u, 0u, 0u};
    static const uint8_t one_letter_expected[3] = {12u, 10u, 14u};
    static const uint8_t name_expected[3] = {12u, 15u, 8u};
    static const uint8_t max_length_expected[3] = {13u, 14u, 6u};

    assert(captive_name_stats("A", stats));
    assert(memcmp(stats, one_letter_expected, sizeof(stats)) == 0);
    assert(captive_name_stats("BOSSE", stats));
    assert(memcmp(stats, name_expected, sizeof(stats)) == 0);
    assert(captive_name_stats("1234567890123456789", stats));
    assert(memcmp(stats, max_length_expected, sizeof(stats)) == 0);

    memset(stats, 0xA5, sizeof(stats));
    assert(!captive_name_stats("", stats));
    assert(!captive_name_stats("12345678901234567890", stats));
    assert(!captive_name_stats(NULL, stats));
    assert(!captive_name_stats("A", NULL));
    for (size_t i = 0; i < sizeof(stats); ++i) assert(stats[i] == 0xA5u);
}

static void test_captive_character_commit_matches_cappo_fields(void) {
    Droid droid = {.hp = 73, .hp_max = 91, .body_parts = {1, 2, 3, 4, 5, 6}};
    assert(captive_droid_initialize_character(&droid, "BOSSE"));
    assert(strcmp(droid.name, "BOSSE") == 0);
    static const uint8_t expected_character_values[3] = {12, 15, 8};
    assert(memcmp(droid.character_values, expected_character_values,
                  sizeof(expected_character_values)) == 0);
    assert(droid.skill_levels[0] == 1 && droid.skill_levels[1] == 1);
    for (size_t i = 2; i < sizeof(droid.skill_levels); ++i)
        assert(droid.skill_levels[i] == 0);
    assert(droid.hp == 73 && droid.hp_max == 91);
    static const uint8_t expected_parts[6] = {1, 2, 3, 4, 5, 6};
    assert(memcmp(droid.body_parts, expected_parts, sizeof(expected_parts)) == 0);

    Droid before = droid;
    assert(!captive_droid_initialize_character(&droid, ""));
    assert(memcmp(&droid, &before, sizeof(droid)) == 0);
    assert(!captive_droid_initialize_character(&droid,
                                               "12345678901234567890"));
    assert(memcmp(&droid, &before, sizeof(droid)) == 0);
    assert(!captive_droid_initialize_character(NULL, "BOSSE"));
}

static void test_captive_init_has_inactive_droids_and_their_chips(void) {
    GameState gs;
    ItemDatabase db;
    item_db_init(&db);
    const Item *chip = item_db_get(&db, ITEM_ID_DROID_CHIP);
    assert(chip && chip->category == ITEM_DROID_CHIP);
    memset(&gs, 0xA5, sizeof(gs));
    game_state_init(&gs, GAME_CAPTIVE, 1);
    assert(gs.selected_droid == 3);
    for (int i = 0; i < 4; ++i) {
        assert(gs.captive_party_order[i] == 3 - i);
        assert(gs.droids[i].name[0] == '\0');
        assert(gs.droids[i].character_values[0] == 0 &&
               gs.droids[i].character_values[1] == 0 &&
               gs.droids[i].character_values[2] == 0);
        assert(gs.droids[i].hp == 0 && gs.droids[i].hp_max == 0);
        assert(gs.droids[i].energy == 0 && gs.droids[i].energy_max == 0);
        assert(gs.droids[i].xp == 0);
        for (size_t j = 0; j < sizeof(gs.droids[i].body_parts); ++j)
            assert(gs.droids[i].body_parts[j] == 0);
        assert(gs.droids[i].items[0] == ITEM_ID_DROID_CHIP);
        for (size_t j = 1; j < sizeof(gs.droids[i].items); ++j)
            assert(gs.droids[i].items[j] == 0);
    }
}

static void test_liberation_init_keeps_compatibility_roster(void) {
    GameState gs;
    game_state_init(&gs, GAME_LIBERATION, 1);
    for (int i = 0; i < 4; ++i) {
        assert(gs.captive_party_order[i] == i);
        assert(gs.droids[i].name[0] != '\0');
        assert(gs.droids[i].hp == 100 && gs.droids[i].hp_max == 100);
        assert(gs.droids[i].energy == 100 &&
               gs.droids[i].energy_max == 100);
        assert(gs.droids[i].weapons[0] == 13);
    }
}

static void test_iris_remaining_input(void) {
    uint8_t corners[5];
    unsigned count;
    MapCell cell = {0};
    assert(!captive_iris_input_sequence(NULL, corners, &count));
    for (unsigned index = 1u; index <= 24u; ++index) {
        cell.captive_iris_index = (uint8_t)index;
        for (unsigned state = 0u; state < 18u; ++state) {
            cell.type = state < 4u ? (CellType)(CELL_IRIS_LOCKED_0 + state)
                                  : (CellType)(CELL_IRIS_INVALID_1 + state - 4u);
            CellType initial = cell.type;
            assert(captive_iris_input_sequence(&cell, corners, &count));
            assert(cell.type == initial && count >= 1u && count <= 5u);
            for (unsigned i = 0u; i < count; ++i) {
                bool accepted = captive_iris_press(&cell, corners[i]);
                if (!accepted) {
                    assert(i == 0u && initial >= CELL_IRIS_INVALID_1 &&
                           initial <= CELL_IRIS_INVALID_14 &&
                           cell.type == CELL_IRIS_LOCKED_0);
                }
            }
            assert(captive_iris_is_open(cell.type));
            assert(!captive_iris_input_sequence(&cell, corners, &count));
        }
    }
    cell.type = CELL_IRIS_LOCKED_0;
    cell.captive_iris_index = 25u;
    assert(!captive_iris_input_sequence(&cell, corners, &count));
}

static void test_iris_pressed_masks(void) {
    assert(captive_iris_pressed_mask(NULL) == 0u);
    for (unsigned index = 0u; index < 24u; ++index) {
        MapCell cell = {.type = CELL_IRIS_LOCKED_0,
                        .captive_iris_index = (uint8_t)(index + 1u)};
        uint16_t record = (uint16_t)(((index & 15u) << 12u) | (index >> 4u));
        uint8_t sequence[4];
        assert(captive_iris_sequence_from_record(record, sequence));
        unsigned mask = 0u;
        for (unsigned i = 0u; i < 4u; ++i) {
            assert(captive_iris_pressed_mask(&cell) == mask);
            assert(captive_iris_press(&cell, sequence[i]));
            mask |= 1u << sequence[i];
        }
        assert(captive_iris_pressed_mask(&cell) == 15u);
    }
    for (unsigned mask = 1u; mask < 15u; ++mask) {
        MapCell cell = {.type = (CellType)(CELL_IRIS_INVALID_1 + mask - 1u)};
        assert(captive_iris_pressed_mask(&cell) == mask);
    }
}

static void test_first_base_iris_native_sequence(void) {
    MapCell cell = {
        .type = CELL_WALL,
        .captive_code = 0x44u,
        .gm_source_type = 0u,
        .gm_selector = 0u,
    };
    assert(captive_iris_mark_locked(&cell));
    CellType before = cell.type;
    assert(!captive_iris_press(&cell, 0u) && cell.type == before);
    cell.captive_iris_index = 25u;
    assert(!captive_iris_press(&cell, 0u) && cell.type == before);
    cell.captive_iris_index = 9u;
    assert(captive_iris_is_locked(cell.type));

    /* A repeated corner clears the panel before the valid sequence. */
    assert(captive_iris_press(&cell, 1u));
    assert(!captive_iris_press(&cell, 1u));
    assert(cell.type == CELL_IRIS_LOCKED_0);
    assert(captive_iris_press(&cell, 0u));
    assert(cell.type == CELL_IRIS_LOCKED_1);
    assert(captive_iris_press(&cell, 2u));
    assert(cell.type == CELL_IRIS_LOCKED_2);
    assert(captive_iris_press(&cell, 1u));
    assert(cell.type == CELL_IRIS_LOCKED_3);
    assert(captive_iris_press(&cell, 3u));
    assert(captive_iris_is_open(cell.type));

    /* Captive iris doors can be closed again by pressing a corner. */
    assert(captive_iris_press(&cell, 0u));
    assert(captive_iris_is_locked(cell.type));

    GameState *gs = calloc(1, sizeof(*gs));
    assert(gs);
    gs->num_levels = 1;
    gs->party_x = 3;
    gs->party_y = 4;
    MapCell *iris = &gs->levels[0].cells[4][3];
    iris->type = CELL_IRIS_OPEN;
    iris->captive_iris_index = 9u;
    assert(!captive_iris_press_at(gs, 3, 4, 0));
    assert(captive_iris_is_open(iris->type));
    gs->party_x = 2;
    assert(captive_iris_press_at(gs, 3, 4, 0));
    assert(captive_iris_is_locked(iris->type));
    assert(!captive_iris_press_at(gs, -1, 4, 0));
    gs->captive_runtime_active = 1u;
    captive_step_records_init(&gs->captive_step_records);
    iris->captive_code = 0x4cu;
    iris->flags = 0x80u;
    iris->captive_iris_index = 1u;
    iris->type = CELL_IRIS_LOCKED_0;
    uint8_t sequence[4];
    assert(captive_iris_sequence_from_record(0u, sequence));
    for (unsigned i = 0u; i < 4u; ++i)
        assert(captive_iris_press_at(gs, 3, 4, sequence[i]));
    assert(iris->captive_code == 0x5cu && iris->flags == 0x80u);
    assert(gs->captive_runtime.map_carved);
    assert(gs->captive_step_records.code_50[0].position == 0x0403u);
    assert(gs->captive_step_records.code_50[0].flags == 0x1cu);
    assert(captive_step_record_blocks(iris->captive_code, 0x0403u,
                                      gs->captive_step_records.code_50));
    for (unsigned i = 0u; i < 2u; ++i)
        captive_step_record_50_idle_tick(&gs->captive_step_records.code_50[0]);
    assert(!captive_step_record_blocks(iris->captive_code, 0x0403u,
                                       gs->captive_step_records.code_50));
    CaptiveStepRecord *passage = &gs->captive_step_records.code_50[0];
    uint8_t prior_state = passage->state;
    assert(captive_iris_press_at(gs, 3, 4, sequence[0]));
    assert(captive_iris_is_locked(iris->type) && iris->captive_code == 0x5cu);
    assert(passage->state == prior_state && passage->flags == 0x0cu);
    for (unsigned i = 0u; i < 4u; ++i)
        assert(captive_iris_press_at(gs, 3, 4, sequence[i]));
    assert(captive_iris_is_open(iris->type) && passage->flags == 0x1cu);
    free(gs);
}

static void test_iris_position_allocation(void) {
    CaptiveStepRecords records;
    captive_step_records_init(&records);
    MapCell cell = {.type = CELL_IRIS_OPEN, .captive_code = 0x44u};
    records.code_50[0] = (CaptiveStepRecord){0x0102u, 3u, 0x17u};
    records.code_1b[0].position = 0x0403u;
    captive_iris_apply_open(&cell, &records, 0x0403u);
    assert(records.code_50[0].position == 0x0102u);
    assert(records.code_50[1].position == 0x0403u);
    assert(cell.captive_code == 0x54u);

    cell.captive_code = 0x44u;
    captive_iris_apply_open(&cell, &records, 0x0403u);
    assert(cell.captive_code == 0x44u);
    for (unsigned i = 2u; i < 4u; ++i)
        records.code_50[i].position = (uint16_t)(0x100u + i);
    captive_iris_apply_open(&cell, &records, 0x0506u);
    assert(cell.captive_code == 0x44u);
    assert(records.code_50[0].position == 0x0102u);
}

static void test_closed_iris_live_passage(void) {
    static GameState gs;
    game_state_init(&gs, GAME_CAPTIVE, 1);
    gs.num_levels = 1;
    gs.party_x = gs.party_y = 2;
    gs.captive_runtime_active = 1u;
    assert(captive_droid_connect_chip(&gs.droids[0], 0, "TEST"));
    gs.droids[0].energy = gs.droids[0].energy_max = 10;
    captive_step_records_init(&gs.captive_step_records);
    MapCell *iris = &gs.levels[0].cells[2][3];
    iris->gm_source_type = 0x0415u;
    iris->captive_iris_index = 1u;
    iris->type = CELL_IRIS_LOCKED_0;
    for (unsigned phase = 0u; phase < 2u; ++phase) {
        gs.captive_gm_cx = phase ? 2u : 0u;
        iris->captive_code = 0x44u;
        assert(!game_state_can_move_party(&gs, 1, 0));
        iris->captive_code = 0x54u;
        gs.captive_step_records.code_50[0] = (CaptiveStepRecord){0x0203u, 0u, 0x04u};
        assert(!game_state_can_move_party(&gs, 1, 0));
        gs.captive_step_records.code_50[0].state = 2u;
        assert(game_state_can_move_party(&gs, 1, 0));
        iris->flags = 0x80u;
        assert(!game_state_can_move_party(&gs, 1, 0));
        iris->flags = 0u;
    }
}

static void test_multiple_iris_records(void) {
    DungeonLevel *level = calloc(1, sizeof(*level));
    assert(level);
    MapCell *first = &level->cells[2][3];
    MapCell *second = &level->cells[5][7];
    MapCell *other = &level->cells[6][8];
    MapCell *unindexed = &level->cells[7][9];
    *first = (MapCell){.type = CELL_WALL, .captive_code = 0x44u,
                       .gm_source_type = 0x0415u, .gm_selector = 1u,
                       .captive_iris_index = 9u};
    *second = *first;
    second->captive_code = 0x4cu;
    second->gm_source_type = 0x0c15u;
    *other = *first;
    other->gm_selector = 2u;
    *unindexed = *first;
    unindexed->captive_iris_index = 0u;
    assert(captive_iris_mark_level(NULL) == 0u);
    assert(captive_iris_mark_level(level) == 2u);
    assert(first->type == CELL_IRIS_LOCKED_0);
    assert(second->type == CELL_IRIS_LOCKED_0);
    assert(other->type == CELL_WALL && unindexed->type == CELL_WALL);
    assert(captive_iris_press(first, 0u));
    CellType partial = first->type;
    second->type = CELL_IRIS_OPEN;
    assert(captive_iris_mark_level(level) == 2u);
    assert(first->type == partial && second->type == CELL_IRIS_OPEN);
    free(level);
}

static void test_generated_landing_iris_indices(void) {
    CaptiveGmWork *work = malloc(sizeof(*work));
    DungeonLevel *level = malloc(sizeof(*level));
    assert(work && level);
    for (unsigned route = 1u; route <= 150u; ++route) {
        CaptiveDosGmParams params = {0u, (uint16_t)route, 2u, 0u};
        captive_gm_generate(work, params.ax, params.bx, params.cx, params.dx);
        assert(captive_gm_build_level_with_params(level, &params, NULL, NULL) == 0);
        uint16_t table = captive_gm_wget(work, 0x3584u);
        unsigned panels = 0u;
        for (unsigned i = 0; i < 8u; ++i) {
            uint16_t pos = captive_gm_wget(work, (uint16_t)(table + i * 4u));
            uint16_t record = captive_gm_wget(work, (uint16_t)(table + i * 4u + 2u));
            if (!pos && !record) continue;
            unsigned x = pos & 255u, y = pos >> 8u;
            unsigned index = ((record >> 12u) & 15u) | ((record & 1u) << 4u);
            assert(x < MAP_WIDTH && y < MAP_HEIGHT && index < 24u);
            MapCell *cell = &level->cells[y][x];
            assert(cell->captive_iris_index == index + 1u);
            assert(captive_iris_is_locked(cell->type));
            ++panels;
        }
        assert(captive_iris_mark_level(level) == panels);
    }
    free(level);
    free(work);
}

static void test_iris_supplied_sequences(void) {
    assert(captive_iris_pressed_count(CELL_FLOOR) == 0u);
    assert(captive_iris_pressed_count(CELL_IRIS_OPEN) == 4u);
    for (unsigned i = 0u; i <= 3u; ++i)
        assert(captive_iris_pressed_count((CellType)(CELL_IRIS_LOCKED_0 + i)) == i);
    for (unsigned mask = 1u; mask <= 14u; ++mask) {
        unsigned count = 0u;
        for (unsigned bit = 0u; bit < 4u; ++bit) count += (mask >> bit) & 1u;
        assert(captive_iris_pressed_count((CellType)(CELL_IRIS_INVALID_1 + mask - 1u)) == count);
    }
    uint8_t decoded[4];
    bool seen[256] = {false};
    for (unsigned index = 0; index < 24; ++index) {
        uint16_t record = (uint16_t)(((index & 15u) << 12u) | (index >> 4u));
        assert(captive_iris_sequence_from_record(record, decoded));
        MapCell restored = {0};
        uint16_t partial = record | (uint16_t)(decoded[0] << 2u) |
                           (uint16_t)(1u << (8u + decoded[0]));
        assert(captive_iris_restore_record(&restored, partial, false));
        assert(restored.type == CELL_IRIS_LOCKED_1 &&
               restored.captive_iris_index == index + 1u);
        for (unsigned i = 1; i < 4; ++i)
            assert(captive_iris_press(&restored, decoded[i]));
        assert(restored.type == CELL_IRIS_OPEN);
        unsigned key = decoded[0] | (decoded[1] << 2) |
                       (decoded[2] << 4) | (decoded[3] << 6);
        assert(!seen[key]);
        seen[key] = true;
    }
    assert(!captive_iris_sequence_from_record(0x8001u, decoded));
    assert(!captive_iris_sequence_from_record(0u, NULL));
    assert(captive_iris_sequence_from_record(0x8000u, decoded));
    assert(decoded[0] == 0 && decoded[1] == 2 &&
           decoded[2] == 1 && decoded[3] == 3);
    unsigned permutations = 0u;
    for (uint8_t a = 0; a < 4; ++a)
        for (uint8_t b = 0; b < 4; ++b)
            for (uint8_t c = 0; c < 4; ++c)
                for (uint8_t d = 0; d < 4; ++d) {
                    if (a == b || a == c || a == d || b == c || b == d || c == d)
                        continue;
                    uint8_t sequence[4] = {a, b, c, d};
                    MapCell cell = {.type = CELL_IRIS_LOCKED_0};
                    for (unsigned i = 0; i < 4; ++i)
                        assert(captive_iris_press_code(&cell, sequence[i], sequence));
                    assert(cell.type == CELL_IRIS_OPEN);
                    cell.type = CELL_IRIS_LOCKED_0;
                    /* Every cyclic shift is distinct but has the wrong order. */
                    for (unsigned i = 0; i < 3; ++i) {
                        assert(captive_iris_press_code(&cell, sequence[(i + 1) % 4], sequence));
                        assert(captive_iris_is_locked(cell.type));
                    }
                    assert(!captive_iris_press_code(&cell, sequence[0], sequence));
                    assert(cell.type == CELL_IRIS_LOCKED_0);
                    assert(captive_iris_press_code(&cell, sequence[1], sequence));
                    assert(!captive_iris_press_code(&cell, sequence[1], sequence));
                    assert(cell.type == CELL_IRIS_LOCKED_0);
                    ++permutations;
                }
    assert(permutations == 24u);
    MapCell cell = {.type = CELL_IRIS_LOCKED_1};
    const uint8_t invalid[4] = {0, 1, 1, 3};
    assert(!captive_iris_press_code(&cell, 0, invalid));
    assert(cell.type == CELL_IRIS_LOCKED_1);
}

static void test_iris_restore_all_partial_inputs(void) {
    /* A saved panel contains the combination, pressed corners in order,
     * and their mask. Exercise both correct and incorrect prefixes. */
    for (unsigned index = 0; index < 24u; ++index) {
        uint16_t record = (uint16_t)(((index & 15u) << 12u) | (index >> 4u));
        uint8_t sequence[4];
        assert(captive_iris_sequence_from_record(record, sequence));
        for (unsigned a = 0; a < 4u; ++a)
            for (unsigned b = 0; b < 4u; ++b)
                for (unsigned c = 0; c < 4u; ++c) {
                    unsigned corners[3] = {a, b, c};
                    MapCell live = {.type = CELL_IRIS_LOCKED_0};
                    uint16_t saved = record;
                    unsigned mask = 0u;
                    for (unsigned count = 0; count <= 3u; ++count) {
                        MapCell restored = {0};
                        assert(captive_iris_restore_record(&restored, saved, false));
                        assert(restored.type == live.type);
                        assert(restored.captive_iris_index == index + 1u);
                        if (count == 3u || (mask & (1u << corners[count]))) break;
                        unsigned corner = corners[count];
                        assert(captive_iris_press_code(&live, corner, sequence));
                        mask |= 1u << corner;
                        saved |= (uint16_t)(corner << (2u * (count + 1u)));
                        saved = (uint16_t)((saved & 0xF0FFu) | (mask << 8u));
                    }
                }
    }
}

static void test_generated_gm_door_requires_its_facing(void) {
    GameState *gs = calloc(1, sizeof(*gs));
    assert(gs != NULL);
    test_game_state_init_with_droids(gs, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission(gs, 1));

    static const int dx[4] = {0, 1, 0, -1};
    static const int dy[4] = {-1, 0, 1, 0};
    bool exercised = false;
    for (int y = 0; y < MAP_HEIGHT && !exercised; ++y) {
        for (int x = 0; x < MAP_WIDTH && !exercised; ++x) {
            const MapCell *door = &gs->levels[0].cells[y][x];
            if (door->type != CELL_DOOR || door->captive_code < 0x10u ||
                door->captive_code > 0x13u)
                continue;
            assert((uint8_t)door->gm_source_type == 0x22u);

            int dir = (4 - (door->captive_code & 0x03u)) & 3;
            int px = x - dx[dir];
            int py = y - dy[dir];
            if (px < 0 || px >= MAP_WIDTH || py < 0 || py >= MAP_HEIGHT ||
                gs->levels[0].cells[py][px].type != CELL_FLOOR)
                continue;

            /* Pick a wrong facing whose forward cell has no interaction
             * side-effects, so the assertion isolates this GM door. */
            bool safe_wrong_facing = false;
            for (int turn = 1; turn < 4; ++turn) {
                int wrong_dir = (dir + turn) & 3;
                int tx = px + dx[wrong_dir];
                int ty = py + dy[wrong_dir];
                if (tx < 0 || tx >= MAP_WIDTH || ty < 0 || ty >= MAP_HEIGHT)
                    continue;
                CellType target = gs->levels[0].cells[ty][tx].type;
                if (target == CELL_DOOR || target == CELL_DOOR_LOCKED ||
                    target == CELL_GENERATOR || target == CELL_TERMINAL)
                    continue;
                gs->party_x = px;
                gs->party_y = py;
                gs->party_dir = (Direction)wrong_dir;
                combat_interact(gs, NULL);
                assert(gs->levels[0].cells[y][x].type == CELL_DOOR);
                safe_wrong_facing = true;
                break;
            }
            if (!safe_wrong_facing) continue;

            gs->party_dir = (Direction)dir;
            assert(!game_state_move_party(gs, dx[dir], dy[dir]));
            combat_interact(gs, NULL);
            assert(gs->levels[0].cells[y][x].type == CELL_FLOOR);
            assert(game_state_move_party(gs, dx[dir], dy[dir]));
            assert(gs->party_x == x && gs->party_y == y);
            exercised = true;
        }
    }
    assert(exercised);

    /* A coarse FLOOR display type must not make a raw GM blocker traversable. */
    gs->party_x = 10;
    gs->party_y = 10;
    MapCell *blocked_floor = &gs->levels[0].cells[10][11];
    blocked_floor->type = CELL_FLOOR;
    blocked_floor->captive_code = 0x44;
    blocked_floor->gm_source_type = 0;
    blocked_floor->gm_selector = 0;
    assert(!game_state_move_party(gs, 1, 0));
    assert(gs->party_x == 10 && gs->party_y == 10);
    free(gs);
}

static void test_captive_mission_rejects_invalid_handoff_without_mutation(void) {
    GameState *gs = calloc(1, sizeof(*gs));
    GameState *before = malloc(sizeof(*before));
    assert(gs && before);
    game_state_init(gs, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_with_gm_params(gs, 1, 0, 0, 2, 0));
    *before = *gs;
    assert(!game_state_new_captive_mission_with_gm_params(gs, 0, 0, 0, 2, 0));
    assert(memcmp(gs, before, sizeof(*gs)) == 0);
    assert(!game_state_new_captive_mission_with_gm_params(gs, 11, 0, 0, 2, 0));
    assert(memcmp(gs, before, sizeof(*gs)) == 0);
    assert(!game_state_new_captive_mission_with_gm_params(NULL, 1, 0, 0, 2, 0));
    free(before);
    free(gs);
}

static void test_import_validated_captive_handoff(void) {
    const size_t memory_size = 0x100000U;
    uint8_t *memory = calloc(1, memory_size);
    GameState *gs = calloc(1, sizeof(*gs));
    assert(memory && gs);
    test_game_state_init_with_droids(gs, GAME_CAPTIVE, 1);

    /* This is the live CAPPO EXEC word set observed on Mission 0001's
     * accepted LAND route. AX is GM input, not the campaign mission. */
    CaptiveDosGmParams params = {0u, 0u, 2u, 0u};
    DungeonLevel generated;
    int entry_x = -1, entry_y = -1;
    assert(captive_gm_build_level_with_params(&generated, &params,
                                              &entry_x, &entry_y) == 0);
    assert(entry_x >= 0 && entry_x < MAP_WIDTH && entry_y == 0);

    const size_t base = (size_t)CAPTIVE_DOS_DGROUP_SEGMENT * 16U;
    memory[base + CAPTIVE_DOS_POSITION_X_OFFSET] = (uint8_t)entry_x;
    memory[base + CAPTIVE_DOS_POSITION_Y_OFFSET] = (uint8_t)entry_y;
    memory[base + CAPTIVE_DOS_FACING_OFFSET] = DIR_WEST;
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x)
            memory[base + CAPTIVE_DOS_MAP_OFFSET + y * MAP_WIDTH + x] =
                generated.cells[y][x].captive_code;
    memory[CAPTIVE_DOS_GM_AX_PHYSICAL_OFFSET] = (uint8_t)params.ax;
    memory[CAPTIVE_DOS_GM_AX_PHYSICAL_OFFSET + 1U] = (uint8_t)(params.ax >> 8);
    memory[CAPTIVE_DOS_GM_BX_PHYSICAL_OFFSET] = (uint8_t)params.bx;
    memory[CAPTIVE_DOS_GM_BX_PHYSICAL_OFFSET + 1U] = (uint8_t)(params.bx >> 8);
    memory[CAPTIVE_DOS_GM_CX_PHYSICAL_OFFSET] = (uint8_t)params.cx;
    memory[CAPTIVE_DOS_GM_CX_PHYSICAL_OFFSET + 1U] = (uint8_t)(params.cx >> 8);
    memory[CAPTIVE_DOS_GM_DX_PHYSICAL_OFFSET] = (uint8_t)params.dx;
    memory[CAPTIVE_DOS_GM_DX_PHYSICAL_OFFSET + 1U] = (uint8_t)(params.dx >> 8);

    CaptiveDosMapState decoded_map;
    CaptiveDosGmParams decoded_params;
    assert(captive_dos_map_decode(memory, memory_size,
                                  CAPTIVE_DOS_DGROUP_SEGMENT,
                                  &decoded_map));
    assert(captive_dos_gm_params_decode(memory, memory_size,
                                        &decoded_params));
    assert(captive_dos_dungeon_handoff_decode(memory, memory_size,
                                               &decoded_map,
                                               &decoded_params));
    assert(decoded_params.ax == params.ax && decoded_params.bx == params.bx &&
           decoded_params.cx == params.cx && decoded_params.dx == params.dx);
    gs->captive_runtime_active = 1u;
    gs->captive_runtime.navigation_dirty = 0xffu;
    gs->captive_saved_orbit_valid = 1u;
    gs->captive_setup_x = 12;
    assert(game_state_new_captive_dos_handoff(gs, memory, memory_size));
    assert(!gs->captive_runtime_active && !gs->captive_runtime.navigation_dirty);
    assert(!gs->captive_saved_orbit_valid && gs->captive_setup_x == -1);
    assert(gs->mode == STATE_GAME && gs->num_levels == 1 &&
           gs->current_level == 0);
    assert(gs->mission == 1 && gs->captive_gm_ax == 0 &&
           gs->captive_gm_bx == 0 && gs->captive_gm_cx == 2 &&
           gs->captive_gm_dx == 0);
    assert(gs->party_x == entry_x && gs->party_y == 0 &&
           gs->party_dir == DIR_EAST);
    assert(gs->levels[0].cells[0][entry_x].type == CELL_FLOOR &&
           gs->levels[0].cells[0][entry_x].captive_code ==
               generated.cells[0][entry_x].captive_code);

    /* DOS relocates CAPPO's data segment when loading the executable. */
    const uint16_t relocated_ds = 0x1663;
    const size_t relocated_base = (size_t)relocated_ds * 16u;
    memmove(memory + relocated_base, memory + base, 0x10000u);
    memory[base + CAPTIVE_DOS_MAP_OFFSET + entry_x] = 0x1f;
    assert(!game_state_new_captive_dos_handoff(gs, memory, memory_size));
    assert(game_state_new_captive_dos_handoff_at(
        gs, memory, memory_size, relocated_ds));
    assert(gs->party_x == entry_x && gs->party_y == 0 &&
           gs->captive_gm_cx == params.cx);
    memory[base + CAPTIVE_DOS_MAP_OFFSET + entry_x] =
        generated.cells[0][entry_x].captive_code;

    /* A rejected, incomplete marker must not partially replace the live map. */
    memory[base + CAPTIVE_DOS_MAP_OFFSET + entry_x] = 0x1f;
    assert(!game_state_new_captive_dos_handoff(gs, memory, memory_size));
    assert(gs->mission == 1 && gs->party_x == entry_x && gs->party_y == 0 &&
           gs->levels[0].cells[0][entry_x].captive_code ==
               generated.cells[0][entry_x].captive_code);

    /* LAND enters at GM's interior marker rather than the north boundary. */
    int landing_x = -1, landing_y = -1;
    assert(captive_gm_build_level_with_landing(
        &generated, &params, &landing_x, &landing_y) == 0);
    memory[relocated_base + CAPTIVE_DOS_POSITION_X_OFFSET] = (uint8_t)landing_x;
    memory[relocated_base + CAPTIVE_DOS_POSITION_Y_OFFSET] = (uint8_t)landing_y;
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x)
            memory[relocated_base + CAPTIVE_DOS_MAP_OFFSET + y * MAP_WIDTH + x] =
                generated.cells[y][x].captive_code;
    memory[relocated_base + CAPTIVE_DOS_MAP_OFFSET +
           landing_y * MAP_WIDTH + landing_x] |= 0x80u;
    assert(game_state_new_captive_dos_handoff_at(
        gs, memory, memory_size, relocated_ds));
    assert(gs->party_x == landing_x && gs->party_y == landing_y);
    size_t iris_record = relocated_base + CAPTIVE_DOS_IRIS_RECORD_OFFSET;
    memory[iris_record] = 22;
    memory[iris_record + 1u] = 21;
    memory[iris_record + 2u] = 0;
    memory[iris_record + 3u] = 0x80;
    assert(game_state_new_captive_dos_handoff_at(
        gs, memory, memory_size, relocated_ds));
    MapCell *iris = &gs->levels[0].cells[21][22];
    assert(iris->type == CELL_IRIS_LOCKED_0 && iris->captive_iris_index == 9u);
    assert(captive_iris_press(iris, 0) && captive_iris_press(iris, 2) &&
           captive_iris_press(iris, 1) && captive_iris_press(iris, 3));
    assert(iris->type == CELL_IRIS_OPEN);
    memory[relocated_base + CAPTIVE_DOS_MAP_OFFSET] ^= 1u;
    assert(!game_state_new_captive_dos_handoff_at(
        gs, memory, memory_size, relocated_ds));
    assert(gs->party_x == landing_x && gs->party_y == landing_y);

    free(gs);
    free(memory);
}

static void test_import_live_captive_dungeon_snapshot(void) {
    const size_t memory_size = 0x100000U;
    const uint16_t ds = 0x1663;
    const size_t base = (size_t)ds * 16U;
    uint8_t *memory = calloc(1, memory_size);
    GameState *gs = calloc(1, sizeof(*gs));
    assert(memory && gs);
    test_game_state_init_with_droids(gs, GAME_CAPTIVE, 1);
    memset(memory + base + CAPTIVE_DOS_MAP_OFFSET, 0x1E,
           CAPTIVE_DOS_MAP_SIZE);
    for (size_t y = 8; y < 24; ++y)
        memory[base + CAPTIVE_DOS_MAP_OFFSET + y * MAP_WIDTH + 16] = 0x80;
    for (size_t x = 16; x < 28; ++x) {
        memory[base + CAPTIVE_DOS_MAP_OFFSET + 16 * MAP_WIDTH + x] = 0x2C;
        memory[base + CAPTIVE_DOS_MAP_OFFSET + 17 * MAP_WIDTH + x] = 0x80;
    }
    memory[base + CAPTIVE_DOS_POSITION_X_OFFSET] = 20;
    memory[base + CAPTIVE_DOS_POSITION_Y_OFFSET] = 16;
    memory[base + CAPTIVE_DOS_FACING_OFFSET] = DIR_SOUTH;
    memory[base + CAPTIVE_DOS_MAP_OFFSET + 16 * MAP_WIDTH + 20] = 0xAC;
    /* Runtime state-3 results admit 0x20, mark 0x80 as blocked, and
     * preserve 0x1E as a nonnegative special step result. */
    memory[base + CAPTIVE_DOS_MAP_OFFSET + 16 * MAP_WIDTH + 21] = 0x20;
    memory[base + CAPTIVE_DOS_AUX_OFFSET + 16 * MAP_WIDTH + 21] = 0xA7u;

    gs->captive_runtime_active = 1u;
    gs->captive_runtime.navigation_dirty = 0xffu;
    gs->captive_navigation_snapshot.valid = 1u;
    gs->captive_saved_orbit_valid = 1u;
    assert(game_state_new_captive_dos_snapshot(gs, memory, memory_size, ds));
    assert(!gs->captive_runtime_active && !gs->captive_runtime.navigation_dirty);
    assert(!gs->captive_navigation_snapshot.valid && !gs->captive_saved_orbit_valid);
    assert(gs->mode == STATE_GAME && gs->mission == 1 && gs->num_levels == 1);
    assert(gs->party_x == 20 && gs->party_y == 16 &&
           gs->party_dir == DIR_SOUTH);
    assert(gs->captive_gm_ax == 0 && gs->captive_gm_bx == 0 &&
           gs->captive_gm_cx == 0 && gs->captive_gm_dx == 0);
    assert(gs->levels[0].cells[16][20].type == CELL_FLOOR &&
           gs->levels[0].cells[16][20].captive_code == 0xAC);
    assert(gs->levels[0].cells[16][21].type == CELL_FLOOR);
    assert(gs->levels[0].cells[16][21].captive_aux == 0xA7u);
    assert(gs->levels[0].cells[17][21].type == CELL_WALL);
    assert(gs->levels[0].cells[17][21].captive_code == 0x80);
    assert(gs->levels[0].cells[18][21].type == CELL_FLOOR);
    assert(gs->levels[0].cells[18][21].captive_code == 0x1E);
    /* A live sidestep can place the player on an occupied 26h cell. */
    memory[base + CAPTIVE_DOS_MAP_OFFSET + 16 * MAP_WIDTH + 20] = 0xA6;
    assert(game_state_new_captive_dos_snapshot(gs, memory, memory_size, ds));
    assert(gs->party_x == 20 && gs->party_y == 16 &&
           gs->levels[0].cells[16][20].type == CELL_FLOOR);
    memory[base + CAPTIVE_DOS_MAP_OFFSET + 16 * MAP_WIDTH + 20] = 0xAC;
    /* CAPPO stores horizontal headings in the opposite order to native. */
    static const Direction expected_facing[4] = {
        DIR_NORTH, DIR_WEST, DIR_SOUTH, DIR_EAST
    };
    for (unsigned raw = 0; raw < 4u; ++raw) {
        memory[base + CAPTIVE_DOS_FACING_OFFSET] = (uint8_t)raw;
        assert(game_state_new_captive_dos_snapshot(gs, memory, memory_size, ds));
        assert(gs->party_dir == expected_facing[raw]);
    }
    assert(game_state_move_party(gs, 1, 0));
    assert(gs->party_x == 21 && gs->party_y == 16);
    assert(gs->levels[0].cells[16][21].captive_aux == 0xA7u);
    assert(gs->levels[0].cells[16][22].captive_aux & 0x80u);
    gs->captive_runtime_active = 1u;
    gs->captive_runtime.navigation_dirty = 0xffu;
    assert(!game_state_new_captive_dos_snapshot(gs, memory, memory_size, 0xFFFF));
    assert(gs->party_x == 21 && gs->party_y == 16);
    assert(gs->captive_runtime_active && gs->captive_runtime.navigation_dirty == 0xffu);

    free(gs);
    free(memory);
}

static void test_import_live_snapshot_recovers_verified_gm_provenance(void) {
    const size_t memory_size = 0x100000U;
    const uint16_t ds = 0x1663;
    const size_t base = (size_t)ds * 16U;
    uint8_t *memory = calloc(1, memory_size);
    GameState *gs = calloc(1, sizeof(*gs));
    assert(memory && gs);
    test_game_state_init_with_droids(gs, GAME_CAPTIVE, 1);

    CaptiveDosGmParams params = {0u, 0u, 2u, 0u};
    DungeonLevel generated;
    assert(captive_gm_build_level_with_params(&generated, &params,
                                               NULL, NULL) == 0);
    size_t player_index = 18u * MAP_WIDTH + 23u;
    assert((generated.cells[18][23].captive_code & 0x7Fu) == 0x2Eu);
    for (size_t i = 0; i < CAPTIVE_DOS_MAP_SIZE; ++i)
        memory[base + CAPTIVE_DOS_MAP_OFFSET + i] =
            generated.cells[i / MAP_WIDTH][i % MAP_WIDTH].captive_code;

    /* CAPPO can change only the high status bit while retaining the exact GM
     * cell codes. Exercise that live-state difference without changing terrain. */
    size_t changed_markers = 0;
    for (size_t i = 0; i < CAPTIVE_DOS_MAP_SIZE && changed_markers < 29u; ++i) {
        uint8_t *cell = &memory[base + CAPTIVE_DOS_MAP_OFFSET + i];
        if (i != player_index && (*cell & 0x7Fu) == 0x1Eu) {
            *cell ^= 0x80u;
            ++changed_markers;
        }
    }
    assert(changed_markers == 29u);
    memory[base + CAPTIVE_DOS_POSITION_X_OFFSET] = 23u;
    memory[base + CAPTIVE_DOS_POSITION_Y_OFFSET] = 18u;
    memory[base + CAPTIVE_DOS_FACING_OFFSET] = DIR_SOUTH;
    memory[base + CAPTIVE_DOS_MAP_OFFSET + player_index] = 0xAEu;
    memory[CAPTIVE_DOS_GM_AX_PHYSICAL_OFFSET + 4u] = 2u;
    memory[base + CAPTIVE_DOS_AUX_OFFSET + player_index] = 0xD5u;

    assert(game_state_new_captive_dos_snapshot(gs, memory, memory_size, ds));
    assert(gs->captive_gm_ax == 0u && gs->captive_gm_bx == 0u &&
           gs->captive_gm_cx == 2u && gs->captive_gm_dx == 0u);
    const MapCell *runtime_cell = &gs->levels[0].cells[18][23];
    const MapCell *generated_cell = &generated.cells[18][23];
    assert(runtime_cell->captive_code == 0xAEu);
    assert(runtime_cell->gm_source_type == generated_cell->gm_source_type);
    assert(runtime_cell->gm_selector == generated_cell->gm_selector);
    assert(runtime_cell->captive_aux == 0xD5u);

    free(gs);
    free(memory);
}

static void test_move_cooldown_advances_by_game_tick(void) {
    GameState gs;
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    gs.move_cooldown = 2;
    game_state_tick_move_cooldown(&gs);
    assert(gs.move_cooldown == 1);
    game_state_tick_move_cooldown(&gs);
    assert(gs.move_cooldown == 0);
    game_state_tick_move_cooldown(&gs);
    assert(gs.move_cooldown == 0);
    game_state_tick_move_cooldown(NULL);
}

static void test_native_floor_marker_underlay(void) {
    static GameState gs;
    game_state_init(&gs, GAME_CAPTIVE, 1);
    gs.num_levels = 2;
    gs.current_level = 0;
    gs.party_x = gs.party_y = 4;
    gs.captive_runtime_active = 1u;
    MapCell *down = &gs.levels[0].cells[4][4];
    MapCell *up = &gs.levels[1].cells[6][5];
    down->type = CELL_STAIRS_DOWN;
    up->type = CELL_STAIRS_UP;
    down->gm_source_type = up->gm_source_type = UINT16_MAX;
    down->captive_code = up->captive_code = 0u;
    down->flags = up->flags = 0x80u;
    gs.captive_runtime.party_marker_underlay = false;
    assert(game_state_change_floor(&gs, 1));
    assert(!(down->flags & 0x80u) && (up->flags & 0x80u));
    assert(gs.captive_runtime.party_marker_underlay);
    assert(game_state_change_floor(&gs, -1));
    assert((down->flags & 0x80u) && (up->flags & 0x80u));
    assert(!gs.captive_runtime.party_marker_underlay);
}

static void test_native_party_marker_underlay(void) {
    static GameState gs;
    game_state_init(&gs, GAME_CAPTIVE, 1);
    gs.num_levels = 1;
    gs.current_level = 0;
    gs.party_x = 4;
    gs.party_y = 3;
    gs.captive_runtime_active = 1u;
    assert(captive_droid_connect_chip(&gs.droids[0], 0, "TEST"));
    gs.droids[0].energy = gs.droids[0].energy_max = 10;
    MapCell *a = &gs.levels[0].cells[3][4];
    MapCell *b = &gs.levels[0].cells[3][5];
    MapCell *c = &gs.levels[0].cells[3][6];
    a->gm_source_type = b->gm_source_type = c->gm_source_type = 0u;
    a->captive_code = 0x80u; /* Original marker has already moved away. */
    a->flags = 0x80u;
    b->captive_code = 0u;
    b->flags = 0x80u; /* A live marker absent from the original map. */
    c->flags = 0u;
    assert(game_state_relocate_party(&gs, 5, 3));
    assert(!(a->flags & 0x80u) && (b->flags & 0x80u));
    assert(game_state_relocate_party(&gs, 6, 3));
    assert((b->flags & 0x80u) && (c->flags & 0x80u));
    assert(game_state_relocate_party(&gs, 4, 3));
    assert(!(c->flags & 0x80u));
    /* A live runtime also owns markers on cells without GM provenance. */
    MapCell *unknown = &gs.levels[0].cells[3][5];
    unknown->gm_source_type = UINT16_MAX;
    unknown->type = CELL_FLOOR;
    unknown->captive_code = 0x20u;
    c->type = CELL_FLOOR;
    c->captive_code = 0x20u;
    unknown->flags |= 0x80u;
    assert(!game_state_can_move_party(&gs, 1, 0));
    assert(game_state_relocate_party(&gs, 5, 3));
    assert(gs.captive_runtime.party_marker_underlay);
    assert(game_state_relocate_party(&gs, 6, 3));
    assert((unknown->flags & 0x80u) && !gs.captive_runtime.party_marker_underlay);
    unknown->flags &= (uint8_t)~0x80u;
    assert(game_state_can_move_party(&gs, -1, 0));
    assert(game_state_move_party(&gs, -1, 0));
    assert(unknown->flags & 0x80u);
    assert(game_state_move_party(&gs, 1, 0));
    assert(!(unknown->flags & 0x80u));
}

static void test_captive_active_droid_without_mapped_health(void) {
    GameState gs;
    game_state_init(&gs, GAME_CAPTIVE, 1);
    Droid *d = &gs.droids[0];
    assert(!game_state_captive_droid_active(NULL));
    assert(!game_state_captive_droid_active(d));
    assert(captive_droid_connect_chip(d, 0, "BOSSE"));
    assert(game_state_captive_droid_active(d));
    d->hp_max = 100;
    d->hp = 0;
    assert(!game_state_captive_droid_active(d));
    d->hp = 1;
    assert(game_state_captive_droid_active(d));
}

static void test_captive_depleted_party_cannot_move(void) {
    GameState gs;
    game_state_init(&gs, GAME_CAPTIVE, 1);
    gs.num_levels = 1;
    gs.party_x = gs.party_y = 2;
    gs.levels[0].cells[2][3].type = CELL_FLOOR;
    gs.levels[0].cells[2][3].captive_code = 0;
    assert(game_state_can_move_party(&gs, 1, 0));
    assert(captive_droid_connect_chip(&gs.droids[0], 0, "BOSSE"));
    gs.droids[0].energy_max = 100;
    gs.droids[0].energy = 0;
    assert(!game_state_can_move_party(&gs, 1, 0));
    gs.droids[0].captive_components_valid = true;
    gs.droids[0].captive_energy_fraction = 1u;
    assert(game_state_captive_party_has_power(&gs));
    gs.droids[0].captive_components_valid = false;
    gs.droids[0].captive_energy_fraction = 0u;
    assert(!game_state_move_party(&gs, 1, 0));
    gs.droids[0].energy = 1;
    assert(game_state_can_move_party(&gs, 1, 0));
    gs.droids[0].energy = 0;
    assert(captive_droid_connect_chip(&gs.droids[1], 0, "ANNA"));
    gs.droids[1].energy_max = 100;
    gs.droids[1].energy = 1;
    assert(game_state_can_move_party(&gs, 1, 0));
    gs.droids[0].hp_max = gs.droids[1].hp_max = 100;
    assert(!game_state_can_move_party(&gs, 1, 0));
}

static void test_native_captive_requires_connected_droid(void) {
    GameState gs;
    game_state_init(&gs, GAME_CAPTIVE, 1);
    gs.num_levels = 1;
    gs.party_x = gs.party_y = 2;
    gs.levels[0].cells[2][3].type = CELL_FLOOR;
    gs.levels[0].cells[2][3].captive_code = 0x20u;
    assert(game_state_can_move_party(&gs, 1, 0));
    gs.captive_runtime_active = 1u;
    assert(!game_state_can_move_party(&gs, 1, 0));
    assert(!game_state_move_party(&gs, 1, 0));
    assert(captive_droid_connect_chip(&gs.droids[0], 0, "TEST"));
    gs.droids[0].energy_max = 0;
    gs.droids[0].energy = 0;
    assert(!game_state_captive_party_has_power(&gs));
    gs.droids[0].energy = 1; /* An invalid capacity cannot supply power. */
    assert(!game_state_captive_party_has_power(&gs));
    gs.droids[0].energy_max = 10;
    gs.droids[0].energy = 11;
    assert(!game_state_captive_party_has_power(&gs));
    gs.droids[0].energy = 0;
    assert(!game_state_can_move_party(&gs, 1, 0));
    gs.droids[0].energy = 1;
    assert(game_state_move_party(&gs, 1, 0));
    assert(gs.party_x == 3 && gs.party_y == 2);
}

static void test_captive_floor_pickup(void) {
    GameState gs;
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission(&gs, 1));
    MapCell *cell = &gs.levels[gs.current_level].cells[gs.party_y][gs.party_x];
    cell->item_id = ITEM_ID_PLANET_PROBE;
    gs.selected_droid = 4;
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_UNAVAILABLE);
    assert(cell->item_id == ITEM_ID_PLANET_PROBE);
    gs.selected_droid = 0;
    gs.droids[0].hp_max = 10;
    gs.droids[0].hp = 0;
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_UNAVAILABLE);
    gs.droids[0].hp = 10;
    memset(gs.droids[0].items, 1, sizeof(gs.droids[0].items));
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_FULL);
    assert(cell->item_id == ITEM_ID_PLANET_PROBE);
    gs.droids[0].items[9] = 0;
    gs.droids[0].captive_components_valid = true;
    gs.droids[0].captive_components[9][1] = 3;
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_FULL);
    assert(cell->item_id == ITEM_ID_PLANET_PROBE && gs.droids[0].captive_components[9][1] == 3);
    gs.droids[0].captive_components[9][1] = 0;
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_COLLECTED);
    assert(gs.droids[0].items[9] == ITEM_ID_PLANET_PROBE && !cell->item_id);
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_EMPTY);
    assert(game_state_captive_collect_floor_item(NULL) == CAPTIVE_PICKUP_UNAVAILABLE);
}

static void test_native_ticks_use_active_play_time(void) {
    GameState gs;
    GameNativeTickClock clock = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission(&gs, 1));
    game_state_update_native_ticks(&gs, &clock, 0);
    for (uint64_t ms = 10; ms <= 1000; ms += 10)
        game_state_update_native_ticks(&gs, &clock, ms);
    assert(gs.tick == 60u && clock.tick_millis == 0u);
    gs.mode = STATE_INVENTORY;
    game_state_update_native_ticks(&gs, &clock, 5000);
    gs.mode = STATE_GAME;
    game_state_update_native_ticks(&gs, &clock, 5017);
    assert(gs.tick == 60u); /* Resume anchors the host clock. */
    game_state_update_native_ticks(&gs, &clock, 5034);
    assert(gs.tick == 61u && clock.tick_millis == 20u);
    gs.paused = true;
    game_state_update_native_ticks(&gs, &clock, 6000);
    gs.paused = false;
    game_state_update_native_ticks(&gs, &clock, 16000);
    assert(gs.tick == 61u && clock.tick_millis == 20u);
    game_state_update_native_ticks(&gs, &clock, 16017);
    assert(gs.tick == 62u && clock.tick_millis == 40u);
    game_state_update_native_ticks(&gs, &clock, 20000);
    assert(gs.tick == 70u && clock.tick_millis == 40u);
    game_state_update_native_ticks(&gs, &clock, 1);
    assert(gs.tick == 70u && clock.tick_millis == 40u);
    game_state_update_native_ticks(&gs, &clock, 17u);
    assert(gs.tick == 71u && clock.tick_millis == 0u);
    /* A restored dungeon starts a fresh host clock with its saved fraction. */
    gs.captive_runtime_active = 1u;
    gs.captive_runtime.tick_fraction = 940u;
    clock = (GameNativeTickClock){0};
    game_state_update_native_ticks(&gs, &clock, 100u);
    assert(gs.tick == 71u && clock.tick_millis == 940u);
    game_state_update_native_ticks(&gs, &clock, 101u);
    assert(gs.tick == 72u && gs.captive_runtime.tick_fraction == 0u);
    /* A delayed frame cannot run nine ticks, even with a nearly full
     * restored fraction. The fraction survives the bounded advance. */
    gs.captive_runtime.tick_fraction = 999u;
    clock = (GameNativeTickClock){0};
    game_state_update_native_ticks(&gs, &clock, 200u);
    game_state_update_native_ticks(&gs, &clock, 334u);
    assert(gs.tick == 80u && clock.tick_millis == 999u &&
           gs.captive_runtime.tick_fraction == 999u);
    game_state_update_native_ticks(&gs, &clock, 335u);
    assert(gs.tick == 81u && gs.captive_runtime.tick_fraction == 59u);
}

static void test_native_sleep_ticks_follow_elapsed_time(void) {
    GameState gs;
    GameNativeTickClock clock = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission(&gs, 1));
    gs.captive_runtime_active = 1u;
    gs.captive_runtime.tick_fraction = 0u;
    uint32_t start = gs.tick;
    game_state_update_native_ticks_at_rate(&gs, &clock, 0u, 8u);
    for (uint64_t ms = 10u; ms <= 1000u; ms += 10u)
        game_state_update_native_ticks_at_rate(&gs, &clock, ms, 8u);
    assert(gs.tick - start == 480u && clock.tick_millis == 0u);
    gs.tick = start;
    gs.captive_runtime.tick_fraction = 0u;
    clock = (GameNativeTickClock){0};
    game_state_update_native_ticks_at_rate(&gs, &clock, 0u, 8u);
    for (uint64_t ms = 20u; ms <= 1000u; ms += 20u)
        game_state_update_native_ticks_at_rate(&gs, &clock, ms, 8u);
    assert(gs.tick - start == 480u && clock.tick_millis == 0u);
    /* A delayed frame is bounded, and resuming retains the fraction. */
    game_state_update_native_ticks_at_rate(&gs, &clock, 2000u, 8u);
    assert(gs.tick - start == 544u);
    clock.initialized = false;
    game_state_update_native_ticks(&gs, &clock, 3000u);
    assert(gs.tick - start == 544u);
    game_state_update_native_ticks(&gs, &clock, 3017u);
    assert(gs.tick - start == 545u && clock.tick_millis == 20u);
}

static void test_native_probe_map_keeps_dungeon_clock(void) {
    GameState gs;
    GameNativeTickClock clock = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission(&gs, 1));
    gs.captive_runtime_active = 1u;
    gs.captive_runtime.tick_fraction = 0u;
    uint32_t start = gs.tick;
    game_state_update_native_ticks(&gs, &clock, 0u);
    game_state_update_native_ticks(&gs, &clock, 10u);
    assert(gs.tick == start && gs.captive_runtime.tick_fraction == 600u);
    gs.mode = STATE_HOLAMAP;
    game_state_update_native_probe_ticks(&gs, &clock, 20u);
    assert(gs.tick == start + 1u && gs.captive_runtime.tick_fraction == 200u);
    gs.paused = true;
    game_state_update_native_probe_ticks(&gs, &clock, 1000u);
    gs.paused = false;
    game_state_update_native_probe_ticks(&gs, &clock, 2000u);
    assert(gs.tick == start + 1u && gs.captive_runtime.tick_fraction == 200u);
    gs.mode = STATE_INVENTORY;
    game_state_update_native_probe_ticks(&gs, &clock, 3000u);
    gs.mode = STATE_GAME;
    game_state_update_native_ticks(&gs, &clock, 4000u);
    game_state_update_native_ticks(&gs, &clock, 4014u);
    assert(gs.tick == start + 2u && gs.captive_runtime.tick_fraction == 40u);
    gs.mode = STATE_HOLAMAP;
    gs.captive_runtime_active = 0u;
    game_state_update_native_probe_ticks(&gs, &clock, 5000u);
    assert(gs.tick == start + 2u);
}

static void test_native_move_cooldown_uses_host_clock(void) {
    GameState gs;
    GameMoveCooldownClock clock = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission(&gs, 1));
    gs.move_cooldown = 2;
    game_state_update_native_move_cooldown(&gs, &clock, 1000u);
    game_state_update_native_move_cooldown(&gs, &clock, 1016u);
    assert(gs.move_cooldown == 2 && clock.tick_millis == 960u);
    game_state_update_native_move_cooldown(&gs, &clock, 1017u);
    assert(gs.move_cooldown == 1 && clock.tick_millis == 20u);
    game_state_update_native_move_cooldown(&gs, &clock, 1034u);
    assert(gs.move_cooldown == 0 && clock.tick_millis == 0u);

    /* A pause reanchors the clock without consuming cooldown. */
    gs.move_cooldown = 3;
    gs.mode = STATE_PAUSE;
    game_state_update_native_move_cooldown(&gs, &clock, 1100u);
    gs.mode = STATE_GAME;
    game_state_update_native_move_cooldown(&gs, &clock, 5000u);
    assert(gs.move_cooldown == 3 && clock.tick_millis == 0u);
    game_state_update_native_move_cooldown(&gs, &clock, 5034u);
    assert(gs.move_cooldown == 1 && clock.tick_millis == 40u);
    gs.paused = true;
    game_state_update_native_move_cooldown(&gs, &clock, 9000u);
    gs.paused = false;
    game_state_update_native_move_cooldown(&gs, &clock, 10000u);
    assert(gs.move_cooldown == 1 && clock.tick_millis == 40u);
    game_state_update_native_move_cooldown(&gs, &clock, 10017u);
    assert(gs.move_cooldown == 0);

    /* A fresh host clock resumes the saved partial cooldown tick. */
    gs.move_cooldown = 2u;
    gs.captive_move_fraction = 940u;
    clock = (GameMoveCooldownClock){0};
    game_state_update_native_move_cooldown(&gs, &clock, 11000u);
    assert(gs.move_cooldown == 2u && clock.tick_millis == 940u);
    game_state_update_native_move_cooldown(&gs, &clock, 11001u);
    assert(gs.move_cooldown == 1u && gs.captive_move_fraction == 0u);
    gs.move_cooldown = 0u;
    game_state_update_native_move_cooldown(&gs, &clock, 11002u);

    /* Low frame rates consume multiple ticks, matching high frame rates. */
    for (unsigned frame_ms = 5u; frame_ms <= 50u; frame_ms += 5u) {
        clock = (GameMoveCooldownClock){0};
        gs.move_cooldown = CAPTIVE_MOVE_COOLDOWN_MAX;
        game_state_update_native_move_cooldown(&gs, &clock, 0u);
        for (unsigned ms = frame_ms; ms <= 100u; ms += frame_ms)
            game_state_update_native_move_cooldown(&gs, &clock, ms);
        if (100u % frame_ms)
            game_state_update_native_move_cooldown(&gs, &clock, 100u);
        assert(gs.move_cooldown == CAPTIVE_MOVE_COOLDOWN_MAX - 6u);
    }
    clock = (GameMoveCooldownClock){0};
    gs.move_cooldown = 12u;
    game_state_update_native_move_cooldown(&gs, &clock, 0u);
    game_state_update_native_move_cooldown(&gs, &clock, 5000u);
    assert(gs.move_cooldown == 4u); /* Host stalls are bounded. */
    game_state_update_native_move_cooldown(&gs, &clock, 2u);
    assert(gs.move_cooldown == 4u && clock.tick_millis == 0u);
    game_state_update_native_move_cooldown(&gs, &clock, 19u);
    assert(gs.move_cooldown == 3u && clock.tick_millis == 20u);

    /* A clock-origin change must retain the partial movement tick. */
    game_state_update_native_move_cooldown(&gs, &clock, 30u);
    assert(gs.move_cooldown == 3u && clock.tick_millis == 680u);
    game_state_update_native_move_cooldown(&gs, &clock, 1u);
    assert(gs.move_cooldown == 3u && clock.tick_millis == 680u);
    game_state_update_native_move_cooldown(&gs, &clock, 7u);
    assert(gs.move_cooldown == 2u && clock.tick_millis == 40u);
}


static void test_placement_pause_drains_only_input_cooldown(void) {
    GameState gs;
    GameMoveCooldownClock clock = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission(&gs, 1));
    gs.mode = STATE_PAUSE;
    gs.paused = true;
    gs.move_cooldown = 3u;
    uint32_t tick = gs.tick;
    uint16_t fraction = gs.captive_runtime.tick_fraction;
    game_state_update_placement_move_cooldown(&gs, &clock, 1000u);
    game_state_update_placement_move_cooldown(&gs, &clock, 1034u);
    assert(gs.move_cooldown == 1u && gs.tick == tick &&
           gs.captive_runtime.tick_fraction == fraction && gs.paused);
    /* Reanchor on a modal or focus boundary. */
    clock = (GameMoveCooldownClock){0};
    game_state_update_placement_move_cooldown(&gs, &clock, 9000u);
    assert(gs.move_cooldown == 1u);
    game_state_update_placement_move_cooldown(&gs, &clock, 9017u);
    assert(gs.move_cooldown == 0u && gs.tick == tick && gs.paused);
    gs.move_cooldown = 2u;
    gs.mode = STATE_MENU;
    game_state_update_placement_move_cooldown(&gs, &clock, 9500u);
    assert(gs.move_cooldown == 2u && !clock.initialized);
}

static void test_puzzle_rejects_invalid_level(void) {
    PuzzleList puzzles;
    DungeonLevel level;
    puzzle_init(&puzzles);
    memset(&level, 0, sizeof(level));
    puzzle_generate(&puzzles, &level, -1, 1);
    assert(puzzles.num_puzzles == 0);
    puzzle_generate(&puzzles, &level, MAX_LEVELS, 1);
    assert(puzzles.num_puzzles == 0);
    puzzles.num_puzzles = -1;
    puzzle_generate(&puzzles, &level, 0, 1);
    assert(puzzles.num_puzzles == -1);
}

static void test_new_mission_rejects_null_state(void) {
    assert(!game_state_new_mission(NULL, 1));
    assert(!game_state_new_mission_seeded(NULL, 1, 0));
}

static void test_generated_missions_link_puzzles_to_locked_doors(void) {
    for (uint32_t seed = 0; seed < 32; seed++) {
        GameState gs;
        PuzzleList puzzles;
        test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
        assert(game_state_new_mission_seeded(&gs, 1, seed));

        /* Level zero is the exterior landing zone and intentionally has no
         * locked base door; Architect floors begin at level one. */
        for (int level = 1; level < gs.num_levels; level++) {
            int locked_doors = 0;
            for (int y = 0; y < MAP_HEIGHT; y++)
                for (int x = 0; x < MAP_WIDTH; x++)
                    locked_doors += gs.levels[level].cells[y][x].type ==
                                    CELL_DOOR_LOCKED;
            assert(locked_doors > 0);

            puzzle_init(&puzzles);
            puzzle_generate(&puzzles, &gs.levels[level], level, seed);
            bool linked = false;
            for (int i = 0; i < puzzles.num_puzzles; i++) {
                const Puzzle *p = &puzzles.puzzles[i];
                if (p->target_x < 0 || p->target_y < 0) continue;
                assert(p->target_x < MAP_WIDTH && p->target_y < MAP_HEIGHT);
                if (p->type == PUZZLE_LEVER || p->type == PUZZLE_TRIPLE_LEVER ||
                    p->type == PUZZLE_BARS || p->type == PUZZLE_BUTTON_COMBO ||
                    p->type == PUZZLE_HIDDEN_BUTTON) {
                    assert(gs.levels[level].cells[p->target_y][p->target_x].type ==
                           CELL_DOOR_LOCKED);
                    linked = true;
                }
            }
            assert(linked);
        }
    }
}

static bool captive_test_cell_reachable(const DungeonLevel *level,
                                        bool opened[MAP_HEIGHT][MAP_WIDTH],
                                        int x, int y) {
    return x >= 0 && x < MAP_WIDTH && y >= 0 && y < MAP_HEIGHT &&
           level->cells[y][x].type != CELL_WALL &&
           (level->cells[y][x].type != CELL_DOOR_LOCKED || opened[y][x]);
}

static void captive_test_reachability(const DungeonLevel *level,
                                      bool opened[MAP_HEIGHT][MAP_WIDTH],
                                      int start_x, int start_y,
                                      bool reachable[MAP_HEIGHT][MAP_WIDTH]) {
    int queue[MAP_HEIGHT * MAP_WIDTH];
    int head = 0, tail = 0;
    memset(reachable, 0, sizeof(bool) * MAP_HEIGHT * MAP_WIDTH);
    if (!captive_test_cell_reachable(level, opened, start_x, start_y)) return;
    reachable[start_y][start_x] = true;
    queue[tail++] = start_y * MAP_WIDTH + start_x;
    while (head < tail) {
        int pos = queue[head++];
        int x = pos % MAP_WIDTH;
        int y = pos / MAP_WIDTH;
        static const int dx[] = {0, 1, 0, -1};
        static const int dy[] = {-1, 0, 1, 0};
        for (int d = 0; d < 4; d++) {
            int nx = x + dx[d], ny = y + dy[d];
            if (!captive_test_cell_reachable(level, opened, nx, ny) ||
                reachable[ny][nx]) continue;
            reachable[ny][nx] = true;
            queue[tail++] = ny * MAP_WIDTH + nx;
        }
    }
}

static void test_generated_mission_progression_reaches_generators(void) {
    for (uint32_t seed = 0; seed < 256; seed++) {
        GameState gs;
        PuzzleList puzzles;
        test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
        assert(game_state_new_mission_seeded(&gs, 1, seed));
        puzzle_init(&puzzles);
        for (int level = 0; level < gs.num_levels; level++)
            puzzle_generate(&puzzles, &gs.levels[level], level, seed);

        for (int level = 0; level < gs.num_levels; level++) {
            bool opened[MAP_HEIGHT][MAP_WIDTH] = {{false}};
            bool reachable[MAP_HEIGHT][MAP_WIDTH];
            int start_x = gs.party_x;
            int start_y = gs.party_y;
            if (level > 0) {
                start_x = start_y = -1;
                for (int y = 0; y < MAP_HEIGHT && start_x < 0; y++)
                    for (int x = 0; x < MAP_WIDTH; x++)
                        if (gs.levels[level].cells[y][x].type == CELL_STAIRS_UP) {
                            start_x = x;
                            start_y = y;
                            break;
                        }
                assert(start_x >= 0 && start_y >= 0);
            }

            bool changed;
            do {
                changed = false;
                captive_test_reachability(&gs.levels[level], opened,
                                           start_x, start_y, reachable);
                for (int i = 0; i < puzzles.num_puzzles; i++) {
                    const Puzzle *p = &puzzles.puzzles[i];
                    if (p->level != level || p->target_x < 0 ||
                        p->target_y < 0 || !reachable[p->y][p->x]) continue;
                    if (gs.levels[level].cells[p->target_y][p->target_x].type ==
                            CELL_DOOR_LOCKED &&
                        !opened[p->target_y][p->target_x]) {
                        opened[p->target_y][p->target_x] = true;
                        changed = true;
                    }
                }
            } while (changed);

            captive_test_reachability(&gs.levels[level], opened,
                                      start_x, start_y, reachable);
            for (int y = 0; y < MAP_HEIGHT; y++)
                for (int x = 0; x < MAP_WIDTH; x++)
                    if (gs.levels[level].cells[y][x].type == CELL_GENERATOR)
                        assert(reachable[y][x]);
            for (int i = 0; i < puzzles.num_puzzles; i++)
                if (puzzles.puzzles[i].level == level)
                    assert(reachable[puzzles.puzzles[i].y][puzzles.puzzles[i].x]);
        }
    }
}

static void test_button_combo_solution_is_reachable(void) {
    GameState gs;
    PuzzleList puzzles = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.current_level = 0;

    Puzzle *combo = &puzzles.puzzles[0];
    *combo = (Puzzle){
        .type = PUZZLE_BUTTON_COMBO,
        .x = 4, .y = 4, .level = 0, .face = DIR_NORTH,
        .solution = (uint8_t)(1U << DIR_NORTH),
        .target_x = 5, .target_y = 5,
    };
    puzzles.num_puzzles = 1;
    gs.levels[0].cells[5][5].type = CELL_DOOR_LOCKED;

    assert(puzzle_interact(&puzzles, &gs, 4, 4, DIR_NORTH));
    assert(combo->state == combo->solution);
    assert(combo->solved);
    assert(gs.levels[0].cells[5][5].type == CELL_DOOR);
}

static void test_teleporter_never_enters_blocked_cell(void) {
    GameState gs;
    PuzzleList puzzles = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.current_level = 0;
    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    puzzles.puzzles[0] = (Puzzle){
        .type = PUZZLE_TELEPORTER_TRAP, .x = 3, .y = 3, .level = 0,
        .target_x = 8, .target_y = 8
    };
    puzzles.num_puzzles = 1;
    gs.levels[0].cells[8][8].type = CELL_WALL;
    gs.party_x = 3;
    gs.party_y = 3;
    assert(puzzle_interact(&puzzles, &gs, 3, 3, DIR_NORTH));
    assert(gs.party_x == 3 && gs.party_y == 3);
    puzzle_check_step(&puzzles, &gs, 3, 3);
    assert(gs.party_x == 3 && gs.party_y == 3);

    gs.levels[0].cells[8][8].type = CELL_FLOOR;
    assert(puzzle_interact(&puzzles, &gs, 3, 3, DIR_NORTH));
    assert(gs.party_x == 8 && gs.party_y == 8);
}

static void test_generated_teleporters_target_floor(void) {
    GameState gs;
    PuzzleList puzzles = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 3);
    assert(gs.num_levels >= 2);
    int lvl = gs.num_levels - 1;
    puzzle_generate(&puzzles, &gs.levels[lvl], lvl, 0x12345678);
    for (int i = 0; i < puzzles.num_puzzles; i++) {
        const Puzzle *p = &puzzles.puzzles[i];
        if (p->type != PUZZLE_TELEPORTER_TRAP) continue;
        assert(p->target_x >= 0 && p->target_x < MAP_WIDTH);
        assert(p->target_y >= 0 && p->target_y < MAP_HEIGHT);
        assert(gs.levels[lvl].cells[p->target_y][p->target_x].type == CELL_FLOOR);
    }
}

static void test_generated_power_socket_has_no_stale_target(void) {
    DungeonLevel level;
    PuzzleList puzzles;
    memset(&level, 0, sizeof(level));
    memset(&puzzles, 0xA5, sizeof(puzzles));
    puzzles.num_puzzles = 0;
    for (int y = 1; y < MAP_HEIGHT - 1; y++)
        for (int x = 1; x < MAP_WIDTH - 1; x++)
            level.cells[y][x].type = CELL_FLOOR;
    for (int x = 0; x < MAP_WIDTH; x++) {
        level.cells[0][x].type = CELL_WALL;
        level.cells[MAP_HEIGHT - 1][x].type = CELL_WALL;
    }
    for (int y = 0; y < MAP_HEIGHT; y++) {
        level.cells[y][0].type = CELL_WALL;
        level.cells[y][MAP_WIDTH - 1].type = CELL_WALL;
    }
    for (int x = 8; x < MAP_WIDTH - 2; x += 8)
        for (int y = 2; y < MAP_HEIGHT - 2; y++)
            level.cells[y][x].type = CELL_WALL;

    bool found_socket = false;
    for (uint32_t seed = 1; seed <= 128 && !found_socket; seed++) {
        puzzles.num_puzzles = 0;
        puzzle_generate(&puzzles, &level, 2, seed);
        for (int i = 0; i < puzzles.num_puzzles; i++) {
            const Puzzle *p = &puzzles.puzzles[i];
            if (p->type == PUZZLE_POWER_SOCKET) {
                found_socket = true;
                assert(p->target_x == -1 && p->target_y == -1);
            }
        }
    }
    assert(found_socket);
}

static void test_generated_electric_traps_face_walls(void) {
    bool found_electric = false;
    for (uint32_t seed = 1; seed <= 128 && !found_electric; seed++) {
        DungeonLevel level;
        PuzzleList puzzles;
        memset(&level, 0, sizeof(level));
        memset(&puzzles, 0, sizeof(puzzles));
        for (int y = 1; y < MAP_HEIGHT - 1; y++)
            for (int x = 1; x < MAP_WIDTH - 1; x++)
                level.cells[y][x].type = CELL_FLOOR;
        for (int x = 0; x < MAP_WIDTH; x++) {
            level.cells[0][x].type = CELL_WALL;
            level.cells[MAP_HEIGHT - 1][x].type = CELL_WALL;
        }
        for (int y = 0; y < MAP_HEIGHT; y++) {
            level.cells[y][0].type = CELL_WALL;
            level.cells[y][MAP_WIDTH - 1].type = CELL_WALL;
        }

        for (int x = 6; x < MAP_WIDTH - 2; x += 6)
            for (int y = 2; y < MAP_HEIGHT - 2; y++)
                level.cells[y][x].type = CELL_WALL;

        puzzle_generate(&puzzles, &level, 0, seed);
        for (int i = 0; i < puzzles.num_puzzles; i++) {
            const Puzzle *p = &puzzles.puzzles[i];
            if (p->type != PUZZLE_WALL_ELECTRIC) continue;
            assert(p->face >= DIR_NORTH && p->face <= DIR_WEST);
            static const int dx[] = {0, 1, 0, -1};
            static const int dy[] = {-1, 0, 1, 0};
            assert(level.cells[p->y + dy[p->face]][p->x + dx[p->face]].type == CELL_WALL);
            found_electric = true;
        }
    }
    assert(found_electric);
}

static void test_fallback_door_control_remains_visible(void) {
    DungeonLevel level;
    PuzzleList puzzles;
    memset(&level, 0, sizeof(level));
    memset(&puzzles, 0, sizeof(puzzles));

    /* A completely open map has no reachable floor cell next to a wall, so
     * puzzle_generate() must use its last-resort linked-door control. */
    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            level.cells[y][x].type = CELL_FLOOR;
    level.cells[10][10].type = CELL_DOOR_LOCKED;

    puzzle_generate(&puzzles, &level, 0, 17);
    bool found = false;
    for (int i = 0; i < puzzles.num_puzzles; i++) {
        const Puzzle *p = &puzzles.puzzles[i];
        if (p->type != PUZZLE_LEVER || p->target_x != 10 ||
            p->target_y != 10) continue;
        assert(p->face == DIR_NORTH);
        assert(level.cells[p->y - 1][p->x].type == CELL_FLOOR);
        assert(level.cells[p->y][p->x].ornament[DIR_NORTH] == ORNAMENT_PANEL);
        found = true;
        break;
    }
    assert(found);
}

static void test_generated_buttons_face_walls(void) {
    static const int dx[] = {0, 1, 0, -1};
    static const int dy[] = {-1, 0, 1, 0};
    bool found_button = false;
    for (uint32_t seed = 1; seed <= 128; seed++) {
        DungeonLevel level;
        PuzzleList puzzles;
        memset(&level, 0, sizeof(level));
        memset(&puzzles, 0, sizeof(puzzles));
        for (int y = 1; y < MAP_HEIGHT - 1; y++)
            for (int x = 1; x < MAP_WIDTH - 1; x++)
                level.cells[y][x].type = CELL_FLOOR;
        for (int x = 0; x < MAP_WIDTH; x++) {
            level.cells[0][x].type = CELL_WALL;
            level.cells[MAP_HEIGHT - 1][x].type = CELL_WALL;
        }
        for (int y = 0; y < MAP_HEIGHT; y++) {
            level.cells[y][0].type = CELL_WALL;
            level.cells[y][MAP_WIDTH - 1].type = CELL_WALL;
        }
        for (int y = 3; y < MAP_HEIGHT - 3; y += 4) {
            level.cells[y][8].type = CELL_WALL;
            level.cells[y][10].type = CELL_DOOR_LOCKED;
        }

        puzzle_generate(&puzzles, &level, 0, seed);
        for (int i = 0; i < puzzles.num_puzzles; i++) {
            const Puzzle *p = &puzzles.puzzles[i];
            if (p->type != PUZZLE_BUTTON) continue;
            assert(p->face >= DIR_NORTH && p->face <= DIR_WEST);
            assert(level.cells[p->y + dy[p->face]][p->x + dx[p->face]].type == CELL_WALL);
            found_button = true;
        }
    }
    assert(found_button);
}

static void test_generated_puzzles_do_not_overlap(void) {
    for (uint32_t seed = 1; seed <= 64; seed++) {
        DungeonLevel level;
        PuzzleList puzzles;
        memset(&level, 0, sizeof(level));
        memset(&puzzles, 0, sizeof(puzzles));
        for (int y = 1; y < MAP_HEIGHT - 1; y++)
            for (int x = 1; x < MAP_WIDTH - 1; x++)
                level.cells[y][x].type = CELL_FLOOR;
        for (int x = 0; x < MAP_WIDTH; x++) {
            level.cells[0][x].type = CELL_WALL;
            level.cells[MAP_HEIGHT - 1][x].type = CELL_WALL;
        }
        for (int y = 0; y < MAP_HEIGHT; y++) {
            level.cells[y][0].type = CELL_WALL;
            level.cells[y][MAP_WIDTH - 1].type = CELL_WALL;
        }
        puzzle_generate(&puzzles, &level, 5, seed);
        for (int i = 0; i < puzzles.num_puzzles; i++)
            for (int j = i + 1; j < puzzles.num_puzzles; j++)
                assert(puzzles.puzzles[i].level != puzzles.puzzles[j].level ||
                       puzzles.puzzles[i].x != puzzles.puzzles[j].x ||
                       puzzles.puzzles[i].y != puzzles.puzzles[j].y);
    }
}

static void test_lethal_puzzle_hazards_enter_game_over(void) {
    GameState gs;
    PuzzleList puzzles = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.selected_droid = 0;
    gs.droids[0].hp = 1;
    for (int i = 1; i < 4; i++) gs.droids[i].hp = 0;

    puzzles.puzzles[0] = (Puzzle){
        .type = PUZZLE_FLOOR_TRAP, .x = 2, .y = 2,
        .level = gs.current_level, .face = DIR_NORTH, .state = 10
    };
    puzzles.num_puzzles = 1;
    assert(puzzle_interact(&puzzles, &gs, 2, 2, DIR_NORTH));
    assert(gs.droids[0].hp == 0);
    assert(gs.mode == STATE_GAMEOVER);

    gs.mode = STATE_GAME;
    gs.droids[0].hp = 1;
    puzzles.puzzles[0] = (Puzzle){
        .type = PUZZLE_FLOOR_TRAP, .x = 3, .y = 3,
        .level = gs.current_level, .state = 10
    };
    puzzle_check_step(&puzzles, &gs, 3, 3);
    assert(gs.droids[0].hp == 0);
    assert(gs.mode == STATE_GAMEOVER);

    gs.mode = STATE_GAME;
    for (int i = 0; i < 4; i++) gs.droids[i].hp = 1;
    puzzles.puzzles[0] = (Puzzle){
        .type = PUZZLE_WALL_ELECTRIC, .x = 4, .y = 4,
        .level = gs.current_level, .face = DIR_NORTH
    };
    assert(puzzle_interact(&puzzles, &gs, 4, 4, DIR_NORTH));
    assert(gs.mode == STATE_GAMEOVER);
}

static void test_puzzle_hazards_respect_shields(void) {
    GameState gs;
    PuzzleList puzzles = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.selected_droid = 0;
    gs.droids[0].hp = 100;
    gs.droids[0].shield = 58;
    gs.droids[0].shield_hp = 10;

    puzzles.puzzles[0] = (Puzzle){
        .type = PUZZLE_FLOOR_TRAP, .x = 2, .y = 2,
        .level = gs.current_level, .state = 7
    };
    puzzles.num_puzzles = 1;
    assert(puzzle_interact(&puzzles, &gs, 2, 2, DIR_NORTH));
    assert(gs.droids[0].hp == 100);
    assert(gs.droids[0].shield_hp == 3);

    gs.droids[1].hp = 100;
    gs.droids[1].shield = 59;
    gs.droids[1].shield_hp = 10;
    puzzles.puzzles[0] = (Puzzle){
        .type = PUZZLE_WALL_ELECTRIC, .x = 3, .y = 3,
        .level = gs.current_level, .face = DIR_NORTH
    };
    assert(puzzle_interact(&puzzles, &gs, 3, 3, DIR_NORTH));
    assert(gs.droids[0].hp == 95);
    assert(gs.droids[0].shield_hp == 0);
    assert(gs.droids[1].hp == 100);
    assert(gs.droids[1].shield_hp == 2);
}

static void test_generated_triple_levers_use_all_eight_states(void) {
    bool found_extended_solution = false;
    for (uint32_t seed = 1; seed <= 128 && !found_extended_solution; seed++) {
        DungeonLevel level;
        PuzzleList puzzles;
        memset(&level, 0, sizeof(level));
        memset(&puzzles, 0, sizeof(puzzles));
        for (int y = 1; y < MAP_HEIGHT - 1; y++)
            for (int x = 1; x < MAP_WIDTH - 1; x++)
                level.cells[y][x].type = CELL_FLOOR;
        for (int x = 3; x < MAP_WIDTH - 1; x += 4)
            for (int y = 1; y < MAP_HEIGHT - 1; y++)
                level.cells[y][x].type = CELL_WALL;

        puzzle_generate(&puzzles, &level, 0, seed);
        for (int i = 0; i < puzzles.num_puzzles; i++) {
            if (puzzles.puzzles[i].type == PUZZLE_TRIPLE_LEVER &&
                puzzles.puzzles[i].solution > 1U) {
                found_extended_solution = true;
                break;
            }
        }
    }
    assert(found_extended_solution);
}

static void test_combat_spawn_never_overlaps_active_creatures(void) {
    GameState gs;
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    for (uint32_t seed = 0; seed < 256; seed++) {
        CreatureList creatures;
        combat_init(&creatures);
        combat_spawn_for_level(&creatures, &gs.levels[0], 0, seed);
        for (int i = 0; i < creatures.num_creatures; i++) {
            const Creature *a = &creatures.creatures[i];
            if (!a->active) continue;
            for (int j = i + 1; j < creatures.num_creatures; j++) {
                const Creature *b = &creatures.creatures[j];
                assert(!b->active || a->level != b->level ||
                       a->x != b->x || a->y != b->y);
            }
        }
    }
}

static void test_combat_spawn_density_advances_by_two_groups_per_level(void) {
    DungeonLevel level;
    memset(&level, 0, sizeof(level));
    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            level.cells[y][x].type = CELL_FLOOR;

    int level_zero_total = 0;
    int level_one_total = 0;
    for (uint32_t seed = 0; seed < 128; seed++) {
        CreatureList low;
        CreatureList high;
        combat_init(&low);
        combat_init(&high);
        combat_spawn_for_level(&low, &level, 0, seed);
        combat_spawn_for_level(&high, &level, 1, seed);
        level_zero_total += low.num_creatures;
        level_one_total += high.num_creatures;
    }
    assert(level_one_total > level_zero_total);
}

static void test_combat_spawn_avoids_party_cell(void) {
    GameState gs;
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;

    for (uint32_t seed = 0; seed < 512; seed++) {
        CreatureList creatures;
        combat_init(&creatures);
        combat_spawn_for_level_avoiding_party(&creatures, &gs.levels[0], 0,
                                              seed, &gs);
        assert(!combat_cell_occupied(&creatures, gs.current_level,
                                     gs.party_x, gs.party_y));
    }
}

static void move_to_stair(GameState *gs, CellType stair) {
    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            if (gs->levels[gs->current_level].cells[y][x].type == stair) {
                gs->party_x = x;
                gs->party_y = y;
                return;
            }
    assert(!"expected stair is missing");
}

static void test_combat_respects_closed_doors(void) {
    static GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    gs.base_id = 3;
    game_state_new_mission(&gs, 17);
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    gs.droids[0].weapons[0] = 18;
    gs.droids[0].weapon_damage = 0x0505;

    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 30, .hp_max = 30,
        .defense = 0, .range = 4, .x = 3, .y = 1,
        .level = 0, .active = true,
    };
    assert(combat_droid_attack(&gs, &creatures, 0));

    creatures.creatures[0].hp = 30;
    gs.levels[0].cells[1][2].type = CELL_DOOR;
    assert(!combat_droid_attack(&gs, &creatures, 0));

    int hp_before = gs.droids[0].hp;
    creatures.creatures[0].alerted = true;
    creatures.creatures[0].cooldown = 0;
    combat_tick(&creatures, &gs);
    assert(gs.droids[0].hp == hp_before);
}

static void test_combat_line_of_sight_respects_blocked_corners(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_SOUTH;
    gs.droids[0].weapons[0] = 18;
    gs.droids[0].weapon_damage = 0x0505;
    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;
    gs.levels[0].cells[1][2].type = CELL_WALL;
    gs.levels[0].cells[2][1].type = CELL_WALL;

    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 30, .hp_max = 30,
        .x = 2, .y = 2, .level = 0, .active = true,
    };
    assert(!combat_droid_attack(&gs, &creatures, 0));
    assert(creatures.creatures[0].hp == 30);
    assert(gs.droids[0].energy == gs.droids[0].energy_max);
}

static void test_combat_creatures_cannot_enter_party_tile(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 20, .hp_max = 20,
        .range = 0, .x = 2, .y = 1, .level = 0,
        .active = true, .alerted = true,
    };
    assert(combat_cell_occupied(&creatures, 0, 2, 1));
    assert(!combat_cell_occupied(&creatures, 1, 2, 1));
    combat_tick(&creatures, &gs);
    assert(creatures.creatures[0].x == 2 && creatures.creatures[0].y == 1);
}

static void test_combat_creatures_move_cardinally(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 20, .hp_max = 20,
        .range = 0, .x = 3, .y = 3, .level = 0,
        .active = true, .alerted = true,
    };
    combat_tick(&creatures, &gs);
    assert(creatures.creatures[0].x == 2 && creatures.creatures[0].y == 3);
}

static void test_combat_creature_collision_ignores_other_levels(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    creatures.num_creatures = 2;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 20, .hp_max = 20,
        .range = 0, .x = 3, .y = 3, .level = 0,
        .active = true, .alerted = true,
    };
    creatures.creatures[1] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 20, .hp_max = 20,
        .x = 2, .y = 3, .level = 1, .active = true,
    };
    combat_tick(&creatures, &gs);
    assert(creatures.creatures[0].x == 2 && creatures.creatures[0].y == 3);
}

static void test_combat_respawn_timer_runs_on_other_levels(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.levels[1].cells[3][3].type = CELL_FLOOR;
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 0, .hp_max = 20,
        .x = 3, .y = 3, .level = 1, .active = false,
        .respawn_timer = 1,
    };

    combat_tick(&creatures, &gs);
    assert(creatures.creatures[0].active);
    assert(creatures.creatures[0].hp == 20);
    assert(creatures.creatures[0].respawn_timer == 0);
}

static void test_combat_respawn_waits_for_party_cell(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_mission(&gs, 1));
    gs.current_level = 1;
    gs.party_x = 3;
    gs.party_y = 3;
    gs.levels[1].cells[3][3].type = CELL_FLOOR;
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 0, .hp_max = 20,
        .x = 3, .y = 3, .level = 1, .active = false,
        .respawn_timer = 1,
    };

    combat_tick(&creatures, &gs);
    assert(!creatures.creatures[0].active);
    assert(creatures.creatures[0].respawn_timer == 1);

    gs.party_x = 1;
    gs.party_y = 1;
    combat_tick(&creatures, &gs);
    assert(creatures.creatures[0].active);
    assert(creatures.creatures[0].hp == 20);
    assert(creatures.creatures[0].respawn_timer == 0);
}

static void test_combat_gold_reward_saturates(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    gs.gold = INT_MAX;
    gs.droids[0].weapons[0] = 13;
    gs.droids[0].weapon_damage = 0xFFFF;

    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 1, .hp_max = 30,
        .x = 2, .y = 1, .active = true,
    };
    assert(combat_droid_attack(&gs, &creatures, 0));
    assert(gs.gold == INT_MAX);
}

static void test_captive_combat_scaled_damage(void) {
    assert(captive_combat_scratch_offset(0u, 0u) == 0u);
    assert(captive_combat_scratch_offset(0u, 65u) == 1040u);
    assert(captive_combat_scratch_offset(65u, 65u) == 0u);
    uint8_t raw_slots[CAPTIVE_COMBAT_SLOT_COUNT][4] = {{0}};
    uint8_t scales[64] = {0}, scratch[16] = {0}, target_steps[10] = {0};
    uint16_t random = 123u;
    CaptiveComponentTarget target;
    assert(!captive_combat_component_target(raw_slots, scales, target_steps, 10u,
        'A', 4u, 100u, &random, scratch, &target));
    assert(random == 123u && scratch[0] == 0u);
    scales[2] = 2u;
    for (unsigned i = 0u; i < CAPTIVE_COMBAT_SLOT_COUNT; ++i) {
        raw_slots[i][1] = 1u;
        raw_slots[i][3] = 10u;
    }
    assert(captive_combat_component_target(raw_slots, scales, target_steps, 10u,
        'A', 4u, 100u, &random, scratch, &target));
    assert(target.slot < CAPTIVE_COMBAT_SLOT_COUNT && random != 123u && scratch[0] == 0u);
    uint16_t bp, cx, dx;
    captive_combat_component_prepare(0x1234u, 100u, 0x9934u,
        4u, 5u, 6u, 8u, 4u, &bp, &cx, &dx);
    assert(bp == 20u && cx == 0x12u && dx == 0x0834u);
    captive_combat_component_prepare(0x1234u, 100u, 0x9934u,
        6u, 5u, 6u, 8u, 4u, &bp, &cx, &dx);
    assert(bp == 200u && cx == 0x12u && dx == 0x0034u);
    captive_combat_component_prepare(0u, 100u, 0u,
        0u, 0u, 0u, 0u, 0u, &bp, &cx, &dx);
    assert(bp == 100u);
    assert(captive_combat_scaled_damage(0u) == 0u);
    assert(captive_combat_scaled_damage(0x2104u) == 1056u);
    /* The last shift may set the sign bit without taking the overflow path. */
    assert(captive_combat_scaled_damage(0x11f1u) == 0x8008u);
    assert(captive_combat_scaled_damage(0xffffu) == 0xfffdu);
    assert(captive_combat_party_strength(0xffffu, 4u) == 0xffffu);
    assert(captive_combat_party_strength(0x2104u, 4u) == 265u);
    assert(captive_combat_party_strength(0x2104u, 0u) == 0u);
    assert(captive_combat_damage_slot(0xe5u, 11u, 0u, 148u, 20u) == 0xe5u);
    assert(captive_combat_damage_slot(0xe5u, 11u, 1u, 148u, 20u) == 0xe0u);
    assert(captive_combat_damage_slot(0xc0u, 20u, 1u, 255u, 3u) == 0xffu);
    assert(captive_combat_damage_slot(0xc0u, 21u, 1u, 255u, 3u) == 252u);
    assert(captive_combat_damage_slot(0xc0u, 10u, 1u, 255u, 65535u) == 0u);
    uint16_t cached[CAPTIVE_COMBAT_SLOT_COUNT] = {0};
    const uint8_t steps[CAPTIVE_COMBAT_SLOT_COUNT] = {1, 0, 255, 255};
    cached[1] = 12u;
    assert(captive_combat_select_slot(cached, steps, 10u, 3u) == 1u);
    cached[1] = 0u;
    assert(captive_combat_select_slot(cached, steps, 10u, 3u) == 1u);
    assert(captive_combat_select_slot(cached, steps, 1u, 3u) == UINT8_MAX);
    assert(captive_combat_select_slot(cached, steps, 10u, 10u) == UINT8_MAX);
    const uint8_t cycle[CAPTIVE_COMBAT_SLOT_COUNT] = {1, 255};
    assert(captive_combat_select_slot(cached, cycle, 10u, 0u) == UINT8_MAX);
}

static void test_native_combat_runs_on_committed_ticks(void) {
    GameState gs;
    CreatureList actors = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_mission(&gs, 1));
    gs.captive_runtime_active = 1u;
    gs.mode = STATE_GAME;
    gs.paused = false;
    gs.party_x = 10;
    gs.party_y = 10;
    gs.current_level = 0;
    gs.difficulty = 1;
    gs.captive_runtime.combat_random = 123u;
    gs.levels[0].cells[10][10].type = CELL_FLOOR;
    gs.levels[0].cells[10][11].type = CELL_FLOOR;
    for (int i = 1; i < 4; ++i) gs.droids[i].hp = 0;
    actors.num_creatures = 1;
    actors.creatures[0] = (Creature){ .type = CREATURE_ALIEN1,
        .hp = 20, .hp_max = 20, .damage_min = 4, .damage_max = 4,
        .range = 1, .x = 11, .y = 10, .active = true,
        .captive_group_offset = 1u };
    int hp = gs.droids[0].hp;
    gs.tick = 9u;
    assert(!combat_native_tick(&actors, &gs));
    assert(gs.droids[0].hp == hp && gs.captive_runtime.combat_random == 123u);
    gs.tick = 10u;
    gs.paused = true;
    assert(!combat_native_tick(&actors, &gs));
    gs.paused = false;
    assert(combat_native_tick(&actors, &gs));
    assert(actors.attack_occurred && gs.droids[0].hp < hp);
    assert(actors.creatures[0].x == 11 && actors.creatures[0].y == 10);
    assert(gs.captive_runtime.combat_random != 123u);
}

static unsigned test_passage_redraws;
static bool test_passage_redraw(GameState *gs, uint8_t source, uint8_t selector) {
    assert(source == 12u && selector == 34u);
    ++test_passage_redraws;
    gs->levels[0].cells[gs->party_y][gs->party_x].captive_code -= 2u;
    return true;
}

static bool test_drop_tables(const GameState *gs, uint8_t quadrant[16], uint16_t directions[8]) {
    (void)gs;
    memset(quadrant, 0, 16u);
    memset(directions, 0, 8u * sizeof(*directions));
    quadrant[5] = 3u;
    quadrant[4] = 2u;
    directions[1] = 1u;
    return true;
}

static void test_native_carried_disable_drop(void) {
    size_t size = 0xe3f0u + 0x9c73u;
    uint8_t *module = calloc(size, 1u);
    assert(module && combat_captive_configure_components(module, size));
    free(module);
    static GameState gs;
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission(&gs, 1));
    gs.captive_runtime_active = true;
    gs.party_x = gs.party_y = 10;
    gs.selected_droid = 1;
    MapCell *cell = &gs.levels[0].cells[10][10];
    cell->type = CELL_FLOOR;
    cell->captive_code = 0x20u;
    cell->item_id = 0u;
    Droid *disabled = &gs.droids[0], *receiver = &gs.droids[1];
    memset(disabled->items, 0, sizeof(disabled->items));
    disabled->captive_components_valid = true;
    disabled->captive_disabled = true;
    disabled->captive_drop_resolved = false;
    memset(disabled->items, 0, sizeof(disabled->items));
    memset(receiver->items, 0, sizeof(receiver->items));
    disabled->items[1] = ITEM_ID_PLANET_PROBE;
    disabled->items[3] = ITEM_ID_PROBE_CLIPBOARD_1;
    disabled->captive_components[9][1] = 1u;
    receiver->captive_components_valid = true;
    receiver->captive_disabled = false;
    receiver->chip_installed = true;
    combat_captive_resolve_disabled(&gs);
    assert(!disabled->items[1] && !disabled->items[3] && !disabled->captive_components[9][1]);
    assert(gs.captive_floor_component_count == 3u);
    assert(gs.captive_floor_components[0].raw[1] == 91u);
    assert(gs.captive_floor_components[1].raw[1] == 93u);
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_COLLECTED);
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_COLLECTED);
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_COLLECTED);
    bool clipboard = false, probe = false;
    for (unsigned i = 0; i < 10u; ++i) {
        clipboard |= receiver->items[i] == ITEM_ID_PROBE_CLIPBOARD_1;
        probe |= receiver->items[i] == ITEM_ID_PLANET_PROBE;
    }
    assert(probe && clipboard && !gs.captive_floor_component_count && cell->captive_code == 0x20u);
    /* A catalogue item with extra packed data must survive pickup and another
     * disable without being converted to a lossy UI ID. */
    const uint8_t packed_item[4] = {0x21u, 91u, 0x52u, 0x88u};
    disabled->captive_drop_resolved = false;
    memcpy(disabled->captive_components[2], packed_item, 4u);
    combat_captive_resolve_disabled(&gs);
    assert(!disabled->captive_components[2][1] && gs.captive_floor_component_count == 1u);
    assert(memcmp(gs.captive_floor_components[0].raw, packed_item, 4u) == 0);
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_COLLECTED);
    bool packed_found = false;
    for (unsigned i = 0u; i < 10u; ++i)
        packed_found |= memcmp(receiver->captive_components[i], packed_item, 4u) == 0;
    assert(packed_found && !gs.captive_floor_component_count);
    /* A blocked placement retains both the carried and installed records. */
    disabled->captive_drop_resolved = false;
    disabled->items[2] = ITEM_ID_DROID_CHIP;
    disabled->captive_components[9][1] = 1u;
    gs.captive_gm_cx = 0u;
    cell->captive_code = 0x2cu;
    combat_captive_resolve_disabled(&gs);
    assert(disabled->items[2] == ITEM_ID_DROID_CHIP && disabled->captive_components[9][1]);
    assert(!gs.captive_floor_component_count);
    /* Fill the complete carried bank, leaving an additional record on the floor. */
    memset(receiver->items, 0, sizeof(receiver->items));
    memset(receiver->captive_components, 0, sizeof(receiver->captive_components));
    memset(receiver->captive_carried_extra, 0, sizeof(receiver->captive_carried_extra));
    cell->captive_code = 0x20u;
    for (unsigned i = 0u; i < 24u; ++i)
        gs.captive_floor_components[i] = (CaptiveFloorComponent){10u, 10u,
            {1u, 91u, (uint8_t)(i + 1u), 42u}, false};
    gs.captive_floor_component_count = 24u;
    for (unsigned i = 0u; i < CAPTIVE_CARRIED_SLOT_COUNT; ++i)
        assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_COLLECTED);
    assert(droid_captive_carried_count(receiver) == CAPTIVE_CARRIED_SLOT_COUNT);
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_FULL);
    receiver->captive_disabled = true;
    receiver->captive_drop_resolved = false;
    combat_captive_resolve_disabled(&gs);
    assert(gs.captive_floor_component_count == 24u && !droid_captive_carried_count(receiver));
    assert(!combat_captive_configure_components(NULL, 0u));
}

static void test_native_component_floor_transfer(void) {
    size_t module_size = 0xe3f0u + 0x9c73u;
    uint8_t *module = calloc(module_size, 1u);
    assert(module);
    for (unsigned i = 0; i < 16u; ++i) {
        module[0xe3f0u + 0x9ba8u + i * 4u + 2u] = 20u;
        module[0xe3f0u + 0x9ba8u + i * 4u + 3u] = 20u;
    }
    module[0xe3f0u + 0x9c71u] = 12u;
    module[0xe3f0u + 0x9c72u] = 34u;
    assert(combat_captive_configure_components(module, module_size));
    combat_captive_set_passage_redraw(test_passage_redraw);
    free(module);
    static GameState gs;
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission(&gs, 1));
    gs.captive_runtime_active = 1u;
    gs.party_x = gs.party_y = 10;
    gs.selected_droid = 1;
    MapCell *cell = &gs.levels[0].cells[10][10];
    cell->type = CELL_FLOOR;
    cell->captive_code = 0x20u;
    cell->item_id = 0u;
    Droid *disabled = &gs.droids[0], *receiver = &gs.droids[1];
    memset(disabled->items, 0, sizeof(disabled->items));
    disabled->captive_components_valid = true;
    disabled->captive_disabled = true;
    disabled->captive_drop_resolved = false;
    memset(disabled->captive_components, 0, sizeof(disabled->captive_components));
    disabled->captive_components[9][1] = 3u;
    disabled->captive_components[9][3] = 42u;
    receiver->captive_components_valid = true;
    receiver->captive_disabled = false;
    receiver->chip_installed = true;
    receiver->hp_max = receiver->hp = 10;
    memset(receiver->items, 0, sizeof(receiver->items));
    memset(receiver->captive_components, 0, sizeof(receiver->captive_components));
    combat_captive_resolve_disabled(&gs);
    assert(disabled->captive_drop_resolved && !disabled->captive_components[9][1]);
    assert(gs.captive_floor_component_count == 1u && cell->captive_code == 0x21u);
    assert(game_state_captive_has_floor_component(&gs));
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_COLLECTED);
    assert(receiver->captive_components[0][1] == 3u &&
           receiver->captive_components[0][3] == 42u);
    assert(!gs.captive_floor_component_count && cell->captive_code == 0x20u);
    /* Picking up an energy record into an empty component slot must
     * immediately make its packed energy available to the droid. */
    gs.captive_floor_component_count = 1u;
    gs.captive_floor_components[0] = (CaptiveFloorComponent){10u, 10u, {0u, 11u, 0u, 0xc0u}, false};
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_COLLECTED);
    assert(receiver->energy == 120 && receiver->energy_max == 5120);
    memset(receiver->captive_components[1], 0, 4u);
    receiver->energy = 10;
    receiver->chip_installed = false;
    receiver->energy = 10;
    assert(combat_captive_drop_inventory_component(&gs, 1u, 0u));
    assert(!receiver->captive_components[0][1] && gs.captive_floor_component_count == 1u);
    receiver->chip_installed = true;
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_COLLECTED);
    assert(receiver->captive_components[0][1] == 3u &&
           receiver->captive_components[0][3] == 42u && !gs.captive_floor_component_count);
    disabled->captive_drop_resolved = false;
    disabled->captive_components[9][1] = 4u;
    cell->captive_code = 0x1bu;
    combat_captive_resolve_disabled(&gs);
    assert(disabled->captive_components[9][1] == 4u && !gs.captive_floor_component_count);
    gs.captive_step_records.valid = 1u;
    gs.captive_step_records.code_1b[2] = (CaptiveStepRecord){0x0a0au, 7u, 0u};
    disabled->captive_drop_resolved = false;
    combat_captive_resolve_disabled(&gs);
    assert(!disabled->captive_components[9][1] && gs.captive_floor_component_count == 1u);
    assert(cell->captive_code == 0x1bu);
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_COLLECTED);
    disabled->captive_components[9][1] = 4u;
    cell->captive_code = 0x20u;
    combat_captive_resolve_disabled(&gs);
    assert(disabled->captive_components[9][1] == 4u && !gs.captive_floor_component_count);
    disabled->captive_drop_resolved = false;
    cell->captive_code = 0x14u;
    combat_captive_resolve_disabled(&gs);
    assert(gs.captive_floor_component_count == 1u && cell->captive_code == 0x14u);
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_COLLECTED);
    assert(cell->captive_code == 0x14u);
    for (unsigned code = 0x2cu; code <= 0x2eu; code += 2u) {
        disabled->captive_drop_resolved = false;
        disabled->captive_components[9][1] = 4u;
        cell->captive_code = (uint8_t)(code | 0x80u);
        gs.captive_gm_cx = 0u;
        combat_captive_resolve_disabled(&gs);
        assert(disabled->captive_components[9][1] == 4u && !gs.captive_floor_component_count);
        disabled->captive_drop_resolved = false;
        gs.captive_gm_cx = 2u;
        combat_captive_resolve_disabled(&gs);
        assert(!disabled->captive_components[9][1] && gs.captive_floor_component_count == 1u);
        assert(cell->captive_code == (code | 0x80u));
        assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_COLLECTED);
    }
    disabled->captive_drop_resolved = false;
    disabled->captive_components[9][1] = 5u;
    cell->captive_code = 0x1eu;
    combat_captive_resolve_disabled(&gs);
    assert(gs.captive_floor_component_count == 1u && cell->captive_code == 0x1fu);
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_COLLECTED);
    assert(cell->captive_code == 0x1eu);
    disabled->captive_drop_resolved = false;
    disabled->captive_components[9][1] = 5u;
    cell->captive_code = 0x34u;
    combat_captive_resolve_disabled(&gs);
    Droid *second = &gs.droids[2];
    memset(second->items, 0, sizeof(second->items));
    second->captive_components_valid = second->captive_disabled = true;
    second->captive_drop_resolved = false;
    memset(second->captive_components, 0, sizeof(second->captive_components));
    second->captive_components[9][1] = 6u;
    combat_captive_resolve_disabled(&gs);
    assert(gs.captive_floor_component_count == 2u && cell->captive_code == 0x35u);
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_COLLECTED);
    assert(cell->captive_code == 0x35u);
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_COLLECTED);
    assert(cell->captive_code == 0x34u);
    disabled->captive_drop_resolved = false;
    disabled->captive_components[9][1] = 5u;
    disabled->captive_components[8][1] = 6u;
    cell->captive_code = 0x22u;
    test_passage_redraws = 0u;
    combat_captive_resolve_disabled(&gs);
    assert(test_passage_redraws == 1u && !disabled->captive_components[9][1]);
    assert(gs.captive_floor_component_count == 1u && cell->captive_code == 0x21u);
    assert(gs.captive_floor_components[0].raw[1] == 6u);
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_COLLECTED);
    combat_captive_set_drop_tables(test_drop_tables);
    gs.party_x = 16;
    gs.levels[0].cells[10][16].captive_code = 0x30u;
    gs.levels[0].cells[10][15].captive_code = 0x20u;
    disabled->captive_drop_resolved = false;
    disabled->captive_components[9][1] = 5u;
    combat_captive_resolve_disabled(&gs);
    assert(gs.captive_floor_component_count == 1u && gs.captive_floor_components[0].x == 15u &&
           gs.captive_floor_components[0].y == 10u);
    assert(gs.levels[0].cells[10][15].captive_code == 0x21u);
    assert(!game_state_captive_has_floor_component(&gs));
    gs.party_x = 15;
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_COLLECTED);
    assert(gs.levels[0].cells[10][15].captive_code == 0x20u);
    /* A forced transfer drops one component without disabling the droid.
     * A rejected placement keeps the prepared record. */
    memset(gs.droids, 0, sizeof(gs.droids));
    gs.party_x = gs.party_y = 10;
    gs.selected_droid = 0;
    cell->captive_code = 0x20u;
    Droid *active = &gs.droids[0];
    active->captive_components_valid = active->chip_installed = true;
    active->energy = 100;
    active->captive_pending_drop_mask = 1u << 9u;
    active->captive_pending_drop_prepared[9][1] = 5u;
    combat_captive_resolve_disabled(&gs);
    assert(!active->captive_disabled && !active->captive_pending_drop_mask);
    assert(gs.captive_floor_component_count == 1u && gs.captive_floor_components[0].raw[1] == 5u);
    assert(game_state_captive_collect_floor_item(&gs) == CAPTIVE_PICKUP_COLLECTED);
    gs.captive_floor_component_count = CAPTIVE_FLOOR_COMPONENT_GENERAL_CAPACITY;
    active->captive_pending_drop_mask = 1u << 9u;
    combat_captive_resolve_disabled(&gs);
    assert(!active->captive_disabled && active->captive_components[9][1] == 5u);
    gs.captive_floor_component_count = 0u;
    cell->captive_code = 0x20u;
    active->captive_pending_drop_mask = 1u << 1u;
    active->captive_pending_drop_prepared[1][1] = 11u;
    combat_captive_resolve_disabled(&gs);
    assert(active->captive_disabled && active->captive_disable_energy == (100u << 8u));
    combat_captive_set_drop_tables(NULL);
    combat_captive_set_passage_redraw(NULL);
    assert(!combat_captive_configure_components(NULL, 0u));
}

static void test_native_component_damage(void) {
    size_t size = 0x20000u;
    uint8_t *module = calloc(size, 1u);
    assert(module);
    for (unsigned i = 0; i < 16u; ++i) {
        module[0xe3f0u + 0x9ba8u + i * 4u + 2u] = 20u;
        module[0xe3f0u + 0x9ba8u + i * 4u + 3u] = 20u;
    }
    module[0xe3f0u + 0x9b22u] = 2u;
    module[0xe3f0u + 0x9e60u] = 1u;
    module[0xe3f0u + 0xa0e0u] = 10u;
    assert(combat_captive_configure_components(module, size));
    combat_captive_set_death_module(module, size);
    {
        static GameState timing;
        game_state_init(&timing, GAME_CAPTIVE, 1);
        timing.captive_runtime_active = 1u;
        for (unsigned d = 0u; d < 4u; ++d) {
            Droid *r = &timing.droids[d];
            memset(r, 0, sizeof(*r));
            r->captive_components_valid = true;
            r->energy = 10;
            for (unsigned slot = 1u; slot < 10u; slot += 3u) {
                r->captive_components[slot][1] = 1u;
                r->captive_components[slot][3] = 10u;
            }
            r->captive_components[4][1] = r->captive_components[8][1] = 1u;
            r->captive_components[4][3] = r->captive_components[8][3] = 10u;
        }
        unsigned delay = 0u;
        assert(combat_captive_movement_delay(&timing, &delay) && delay == 1u);
        timing.droids[0].captive_components[4][1] = 0u;
        timing.droids[0].captive_components[8][1] = 0u;
        assert(combat_captive_movement_delay(&timing, &delay) && delay == 20u);
        timing.droids[0].items[0] = ITEM_ID_DROID_CHIP;
        assert(combat_captive_movement_delay(&timing, &delay) && delay == 20u);
        timing.droids[0].items[0] = 255u;
        assert(!combat_captive_movement_delay(&timing, &delay));
    }
    static GameState gs;
    CreatureList actors = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_mission(&gs, 1));
    gs.captive_runtime_active = 1u;
    gs.mode = STATE_GAME;
    gs.paused = false;
    gs.party_x = gs.party_y = 10;
    gs.current_level = 0;
    gs.difficulty = 1;
    gs.droids[0].hp = gs.droids[0].hp_max = 0;
    gs.droids[0].chip_installed = true;
    gs.droids[0].items[0] = 0u; /* The connected chip has left the carried slots. */
    gs.droids[0].captive_components_valid = true;
    {
        Droid moving = gs.droids[0];
        moving.energy = 10;
        moving.captive_energy_fraction = 77u;
        moving.captive_components[1][1] = 1u;
        moving.captive_components[1][3] = 10u;
        moving.captive_components[4][1] = moving.captive_components[5][1] = 1u;
        moving.captive_components[4][3] = moving.captive_components[5][3] = 10u;
        assert(combat_captive_move_energy(&moving));
        assert(moving.energy == 9 && moving.captive_energy_fraction == 173u);
        assert(!moving.captive_disabled);
    }
    for (unsigned i = 0; i < 10u; ++i) {
        gs.droids[0].captive_components[i][1] = 1u;
        gs.droids[0].captive_components[i][3] = 255u;
    }
    assert(combat_captive_damage_component(&gs.droids[0], 0u, 10u));
    assert(gs.droids[0].captive_components[0][3] == 245u);
    {
        Droid droid = gs.droids[0];
        strcpy(droid.name, "ABC");
        droid.energy = 100;
        droid.xp = 0u;
        droid.character_values[1] = 4u;
        uint16_t random = 123u;
        const uint8_t scratch[16] = {0};
        assert(combat_captive_apply_component_hit(&droid, 32u, &random, scratch));
        assert(droid.xp == 1u && random != 123u);
        {
            uint8_t *hit_module = calloc(0x20000u, 1u);
            assert(hit_module);
            CaptivePlacementParty party = {.facing = 0u, .order = {0, 1, 2, 3},
                                            .inactive_mask = 0x0eu};
            CaptiveDungeonRuntime runtime = {0};
            runtime.combat_random = 123u;
            CaptiveDeathRewards rewards = {0};
            CaptivePlacementPartyHit hit = {.module = hit_module, .module_size = 0x20000u,
                                              .runtime = &runtime, .party = &party};
            hit.droids[0] = droid;
            rewards.party[0].xp = 12u;
            assert(captive_placement_party_hit(&hit, 0u, 0x0404u, 0u, 0u, &rewards));
            assert(hit.droids[0].xp == rewards.party[0].xp && rewards.party[0].xp > 12u);
            assert(runtime.combat_random != 123u);
            free(hit_module);
        }
        Droid previous = droid;
        uint16_t previous_random = random;
        droid.name[2] = 'n';
        assert(combat_captive_apply_component_hit(&droid, 32u, &random, scratch));
        droid = previous;
        random = previous_random;
        droid.name[0] = 0;
        assert(!combat_captive_apply_component_hit(&droid, 32u, &random, scratch));
        assert(random == previous_random &&
               !memcmp(droid.captive_components, previous.captive_components,
                       sizeof(droid.captive_components)) && droid.xp == previous.xp);
        bool disabled = false;
        const uint8_t disable_scratch[16] = {0u, 0u, 0u, 0u, 1u, 1u, 1u, 1u,
                                              1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u};
        bool forced_hit = false;
        for (unsigned seed = 0u; seed < 1000u && !forced_hit; ++seed) {
            droid = previous;
            droid.name[2] = 'h';
            random = (uint16_t)seed;
            bool pending = false;
            assert(combat_captive_apply_component_hit_pending(&droid, 3201u, &random,
                                                               disable_scratch, &pending));
            if (!pending) {
                assert(droid.captive_pending_drop_mask != 0u);
                forced_hit = true;
            }
        }
        assert(forced_hit);
        droid = previous;
        previous.captive_components[1][3] = 1u;
        for (unsigned seed = 0u; seed < 1000u && !disabled; ++seed) {
            droid = previous;
            random = (uint16_t)seed;
            if (combat_captive_apply_component_hit(&droid, 3201u, &random, disable_scratch) &&
                droid.captive_disabled) {
                assert(droid.energy == 0 && droid.captive_disable_energy == (100u << 8u));
                disabled = true;
            }
        }
        assert(disabled);
    }
    gs.levels[0].cells[10][10].type = CELL_FLOOR;
    gs.levels[0].cells[10][11].type = CELL_FLOOR;
    actors.num_creatures = 1;
    actors.creatures[0] = (Creature){.type = CREATURE_ALIEN1,
        .hp = 20, .hp_max = 20, .damage_min = 4, .damage_max = 4,
        .range = 1, .x = 11, .y = 10, .active = true, .captive_group_offset = 1u};
    strcpy(gs.droids[0].name, "ABC");
    gs.droids[0].character_values[1] = 4u;
    combat_tick(&actors, &gs);
    assert(actors.attack_occurred);
    unsigned sum = 0;
    for (unsigned i = 0; i < 10u; ++i) sum += gs.droids[0].captive_components[i][3];
    assert(gs.droids[0].xp > 0u);
    unsigned before_poison = sum;
    actors.num_creatures = 0;
    uint32_t poison_xp = gs.droids[0].xp;
    gs.droids[0].status = STATUS_POISON | STATUS_STUN;
    gs.droids[0].poison_timer = 1u;
    gs.droids[0].stun_timer = 1u;
    combat_tick(&actors, &gs);
    assert(before_poison > 0u);
    assert(gs.droids[0].xp > poison_xp);
    assert(!gs.droids[0].status && !gs.droids[0].poison_timer &&
           !gs.droids[0].stun_timer);
    gs.droids[0].captive_components[9][1] = 11u;
    gs.droids[0].energy = 100;
    gs.droids[0].captive_energy_fraction = 77u;
    gs.droids[0].weapons[0] = 13u;
    gs.droids[0].weapon_damage = 0x2104u;
    gs.party_dir = DIR_EAST;
    actors.num_creatures = 1;
    actors.creatures[0] = (Creature){.type = CREATURE_ALIEN1,
        .hp = 3000, .hp_max = 3000, .x = 11, .y = 10, .active = true};
    assert(combat_droid_attack(&gs, &actors, 0));
    assert(gs.droids[0].energy == 97 && gs.droids[0].captive_energy_fraction == 77u);
    uint8_t *raw = gs.droids[0].captive_components[9];
    unsigned factor = ((((unsigned)raw[2] << 8u) | raw[3]) >> 6u) & 127u;
    assert(factor == (((97u << 8u | 77u) >> 9u) / 20u));
    uint8_t prepared[4];
    memcpy(prepared, raw, sizeof(prepared));
    uint8_t scales[64] = {0};
    for (unsigned i = 0; i < 16u; ++i) {
        scales[i * 4u + 2u] = 20u;
        scales[i * 4u + 3u] = 20u;
    }
    assert(captive_combat_prepare_transfer(prepared, scales, (97u << 8u) | 77u));
    gs.droids[0].captive_components[1][3] = 1u;
    assert(combat_captive_damage_component(&gs.droids[0], 1u, 1u));
    assert(gs.droids[0].captive_disabled && !game_state_captive_droid_active(&gs.droids[0]));
    assert(gs.droids[0].energy == 0 && !gs.droids[0].captive_energy_fraction);
    Droid drained = gs.droids[0];
    drained.captive_disabled = false;
    drained.captive_components[1][3] = 255u;
    drained.energy = 0;
    drained.captive_energy_fraction = 0;
    drained.captive_components[9][1] = 11u;
    combat_captive_store_energy(&drained);
    assert(!drained.captive_disabled);
    assert((((unsigned)drained.captive_components[9][2] << 8u |
             drained.captive_components[9][3]) & 0x1fc0u) == 0u);
    combat_captive_sync_energy(&drained);
    assert(drained.captive_disabled);
    gs.levels[0].cells[10][10].type = CELL_FLOOR;
    gs.levels[0].cells[10][10].captive_code = 0x20u;
    combat_captive_resolve_disabled(&gs);
    assert(gs.captive_floor_component_count == 10u);
    assert(memcmp(prepared, gs.captive_floor_components[0].raw, 4u) == 0);
    assert(!raw[1]);
    combat_captive_set_death_module(NULL, 0u);
    free(module);
    assert(!combat_captive_configure_components(NULL, 0u));
}

static void test_captive_party_defeat_uses_native_droid_state(void) {
    GameState gs = {0};
    assert(!game_state_captive_party_defeated(&gs));
    gs.droids[0].hp_max = 100;
    gs.droids[0].hp = 0;
    gs.droids[1].chip_installed = true;
    gs.droids[1].captive_components_valid = true;
    assert(game_state_captive_party_defeated(&gs) == false);
    gs.droids[1].captive_disabled = true;
    assert(game_state_captive_party_defeated(&gs));
    gs.droids[0].hp = 10;
    gs.droids[0].captive_components_valid = true;
    gs.droids[0].captive_disabled = true;
    assert(game_state_captive_party_defeated(&gs));
    gs.droids[0].captive_disabled = false;
    assert(!game_state_captive_party_defeated(&gs));
    memset(&gs, 0, sizeof(gs));
    for (unsigned i = 0; i < 4; ++i) {
        gs.droids[i].captive_components_valid = true;
        gs.droids[i].captive_disabled = true;
    }
    assert(game_state_captive_party_defeated(&gs));
}

static void test_captive_combat_random_is_dungeon_owned(void) {
    GameState *first = calloc(1u, sizeof(*first));
    GameState *second = calloc(1u, sizeof(*second));
    assert(first && second);
    test_game_state_init_with_droids(first, GAME_CAPTIVE, 1);
    assert(game_state_new_mission(first, 1));
    first->captive_runtime_active = 1u;
    first->captive_runtime.combat_random = 0x7261u;
    first->party_x = first->party_y = 10;
    first->current_level = 0;
    first->levels[0].cells[10][10].type = CELL_FLOOR;
    first->levels[0].cells[10][11].type = CELL_FLOOR;
    *second = *first;
    CreatureList a = {0};
    a.num_creatures = 1;
    a.creatures[0] = (Creature){.type = CREATURE_ALIEN1, .hp = 10, .hp_max = 10,
        .damage_min = 4, .damage_max = 12, .range = 2, .speed = 2,
        .x = 11, .y = 10, .active = true};
    CreatureList b = a;
    combat_tick(&a, first);
    combat_tick(&b, second);
    assert(first->captive_runtime.combat_random != 0x7261u);
    assert(first->captive_runtime.combat_random == second->captive_runtime.combat_random);
    assert(!memcmp(first->droids, second->droids, sizeof(first->droids)));
    free(first);
    free(second);
}

static void test_combat_saturated_weapon_damage_stays_positive(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_mission(&gs, 1));
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    gs.droids[0].weapons[0] = 13;
    /* 0xFFFF overflows the repeated CAPPO left-shift and must saturate at
     * the positive 0xFFFD word, not become signed -3. */
    gs.droids[0].weapon_damage = UINT16_MAX;

    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 100, .hp_max = 100,
        .x = 2, .y = 1, .level = 0, .active = true,
    };
    assert(combat_droid_attack(&gs, &creatures, 0));
    assert(!creatures.creatures[0].active);
    assert(creatures.creatures[0].hp == 0);
}

static void test_native_connected_droid_can_fire_without_health_mapping(void) {
    GameState gs;
    CreatureList actors = {0};
    game_state_init(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_mission(&gs, 1));
    gs.captive_runtime_active = 1u;
    gs.party_x = gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    gs.current_level = 0;
    gs.levels[0].cells[1][1].type = CELL_FLOOR;
    gs.levels[0].cells[1][2].type = CELL_FLOOR;
    Droid *d = &gs.droids[0];
    d->energy = d->energy_max = 100;
    d->weapons[0] = 13;
    d->weapon_damage = 0xffffu;
    actors.num_creatures = 1;
    actors.creatures[0] = (Creature){ .type = CREATURE_ALIEN1, .hp = 1,
        .hp_max = 1, .x = 2, .y = 1, .active = true };
    assert(!combat_droid_attack(&gs, &actors, 0));
    assert(captive_droid_connect_chip(d, 0u, "TEST"));
    d->xp = 1023u;
    d->character_values[2] = 1u;
    assert(combat_droid_attack(&gs, &actors, 0));
    assert(!actors.creatures[0].active && actors.level_up_occurred);
    assert(d->energy == d->energy_max && d->energy_max == 105);
    assert(d->hp == 0 && d->hp_max == 0);
    d->hp_max = 100;
    actors.creatures[0].active = true;
    actors.creatures[0].hp = 1;
    assert(!combat_droid_attack(&gs, &actors, 0));
}

static void test_combat_zero_wisdom_awards_no_xp(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_mission(&gs, 1));
    gs.droids[0].character_values[2] = 0;
    gs.droids[0].xp = 1023;
    gs.droids[1].character_values[2] = 1;
    gs.droids[1].xp = 100;
    Creature *target = &creatures.creatures[0];
    *target = (Creature){ .type = CREATURE_ALIEN1, .hp = 0,
        .hp_max = 30, .speed = 5, .active = true };
    combat_register_kill(&gs, &creatures, target);
    assert(gs.droids[0].xp == 1023);
    assert(gs.droids[1].xp == 196);
}

static void test_combat_level_up_uses_pre_attack_xp(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    gs.droids[0].xp = 900;
    gs.droids[0].character_values[2] = 1;
    gs.droids[1].xp = 100;
    gs.droids[1].character_values[2] = 2;
    gs.droids[0].weapons[0] = 13;
    gs.droids[0].weapon_damage = 0xFFFF;

    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 1, .hp_max = 32760, .speed = 30,
        .x = 2, .y = 1, .active = true,
    };
    assert(combat_droid_attack(&gs, &creatures, 0));
    assert(gs.droids[0].xp == 1296);
    assert(gs.droids[1].xp == 892);
    assert(gs.droids[0].hp_max == 110);
}

static void test_shared_xp_award_levels_without_actor_list(void) {
    GameState gs;
    CreatureList actors = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    Droid *d = &gs.droids[0];
    d->xp = 1023;
    d->hp_max = 100;
    d->hp = 20;
    d->energy_max = 50;
    combat_apply_kill_xp(&gs, NULL, d, 1024);
    assert(d->xp == 1024 && d->hp_max == 110 && d->hp == 110);
    assert(d->energy_max == 55 && d->energy == 55);
    combat_apply_kill_xp(&gs, &actors, d, 2048);
    assert(d->hp_max == 120 && actors.level_up_occurred);
    combat_apply_kill_xp(&gs, &actors, d, 2049);
    assert(d->xp == 2049 && d->hp_max == 120);
}

static void test_combat_attack_events_are_per_attack(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_mission(&gs, 1));
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    gs.droids[0].weapons[0] = 13;
    gs.droids[0].weapon_damage = 0x0505;
    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 1, .hp_max = 1,
        .x = 2, .y = 1, .level = 0, .active = true,
    };
    assert(combat_droid_attack(&gs, &creatures, 0));
    assert(creatures.creature_killed);

    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 300, .hp_max = 300,
        .x = 2, .y = 1, .level = 0, .active = true,
    };
    assert(combat_droid_attack(&gs, &creatures, 0));
    assert(!creatures.creature_killed);
    assert(!creatures.level_up_occurred);
}

static void test_combat_uses_ranged_hand_when_melee_is_first(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    gs.droids[0].weapons[0] = 13; /* melee */
    gs.droids[0].weapons[1] = 18; /* handgun */
    gs.droids[0].weapon_damage = 0x0505;

    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 30, .hp_max = 30,
        .x = 3, .y = 1, .level = 0, .active = true,
    };
    assert(combat_droid_attack(&gs, &creatures, 0));
}

static void test_combat_uses_damage_of_weapon_that_reaches_target(void) {
    GameState gs;
    CreatureList creatures = {0};
    ItemDatabase db;
    item_db_init(&db);
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_mission(&gs, 1));
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    gs.droids[0].weapons[0] = 13; /* melee: range 1 */
    gs.droids[0].weapons[1] = 18; /* handgun: range 6 */

    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    const Item *handgun = item_db_get(&db, 18);
    assert(handgun != NULL);
    int expected = handgun->damage_min * handgun->damage_max * 8;
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 32760, .hp_max = 32760,
        .x = 7, .y = 1, .level = 0, .active = true,
    };
    assert(combat_droid_attack_with_items(&gs, &creatures, 0, &db));
    assert(creatures.creatures[0].hp == 32760 - expected);
}

static void test_combat_uses_packed_catalogue_weapon(void) {
    GameState gs;
    CreatureList creatures = {0};
    ItemDatabase db;
    item_db_init(&db);
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_mission(&gs, 1));
    gs.captive_runtime_active = true;
    gs.current_level = 0;
    gs.party_x = gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    Droid *d = &gs.droids[0];
    memset(d->weapons, 0, sizeof(d->weapons));
    memset(d->items, 0, sizeof(d->items));
    memset(d->captive_components, 0, sizeof(d->captive_components));
    d->captive_components_valid = true;
    d->captive_disabled = false;
    d->chip_installed = true;
    d->hp = d->hp_max = 100;
    d->energy = 100;
    const uint8_t pistol[4] = {0u, 36u, 0x20u, 0xffu};
    memcpy(d->captive_components[4], pistol, 4u);
    assert(combat_droid_can_fire(&gs, 0, &db));
    assert(!combat_droid_can_fire(&gs, -1, &db));
    d->stun_timer = 1;
    assert(!combat_droid_can_fire(&gs, 0, &db));
    d->stun_timer = 0;
    d->energy = 2;
    assert(!combat_droid_can_fire(&gs, 0, &db));
    d->energy = 100;
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){.type = CREATURE_ALIEN1,
        .hp = 32760, .hp_max = 32760, .x = 7, .y = 1, .level = 0, .active = true};
    const Item *item = item_db_get(&db, 18u);
    assert(item);
    creatures.creatures[0].x = 2;
    creatures.creatures[0].y = 2;
    assert(!combat_droid_attack_with_items(&gs, &creatures, 0, &db));
    assert(d->energy == 100 && creatures.creatures[0].hp == 32760);
    creatures.creatures[1] = creatures.creatures[0];
    creatures.num_creatures = 2;
    creatures.creatures[0].x = 7;
    creatures.creatures[0].y = 1;
    assert(combat_droid_attack_with_items(&gs, &creatures, 0, &db));
    assert(creatures.creatures[1].hp == 32760);
    creatures.num_creatures = 1;
    assert(creatures.creatures[0].hp == 32760 - item->damage_min * item->damage_max * 8);
    assert(d->energy == 97 && !memcmp(d->captive_components[4], pistol, 4u));
    d->captive_components[4][1] = 30u;
    assert(!combat_droid_can_fire(&gs, 0, &db));
    assert(!combat_droid_attack_with_items(&gs, &creatures, 0, &db));
    assert(d->energy == 97);
    memset(d->captive_components[4], 0, 4u);
    memcpy(d->captive_carried_extra[22], pistol, 4u);
    assert(combat_droid_can_fire(&gs, 0, &db));
    creatures.creatures[0].hp = 32760;
    assert(combat_droid_attack_with_items(&gs, &creatures, 0, &db));
    assert(creatures.creatures[0].hp == 32760 - item->damage_min * item->damage_max * 8);
    assert(d->energy == 94 && !memcmp(d->captive_carried_extra[22], pistol, 4u));
    const int forward_x[4] = {0, 1, 0, -1}, forward_y[4] = {-1, 0, 1, 0};
    gs.party_x = gs.party_y = 10;
    for (int dir = DIR_NORTH; dir <= DIR_WEST; ++dir) {
        gs.party_dir = dir;
        d->energy = 100;
        creatures.num_creatures = 2;
        creatures.creatures[0].hp = 32760;
        creatures.creatures[0].x = 10 + 3 * forward_x[dir];
        creatures.creatures[0].y = 10 + 3 * forward_y[dir];
        creatures.creatures[1] = creatures.creatures[0];
        creatures.creatures[1].x = 10 + forward_x[dir] + forward_y[dir];
        creatures.creatures[1].y = 10 + forward_y[dir] + forward_x[dir];
        assert(combat_droid_attack_with_items(&gs, &creatures, 0, &db));
        assert(creatures.creatures[0].hp == 32760 - item->damage_min * item->damage_max * 8);
        assert(creatures.creatures[1].hp == 32760 && d->energy == 97);
    }
}

static void test_combat_does_not_spend_energy_for_invalid_item_database(void) {
    GameState gs;
    CreatureList creatures = {0};
    ItemDatabase db = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_mission(&gs, 1));
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;

    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 30, .hp_max = 30,
        .x = 2, .y = 1, .level = 0, .active = true,
    };
    int energy_before = gs.droids[0].energy;
    assert(!combat_droid_can_fire(&gs, 0, &db));
    assert(!combat_droid_attack_with_items(&gs, &creatures, 0, &db));
    assert(gs.droids[0].energy == energy_before);
    assert(creatures.creatures[0].hp == 30);
}

static void test_combat_rejects_weapon_id_with_wrong_item_category(void) {
    GameState gs;
    CreatureList creatures = {0};
    ItemDatabase db;
    item_db_init(&db);
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_mission(&gs, 1));
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    gs.droids[0].weapons[0] = 18;
    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;
    for (int i = 0; i < db.num_defs; i++) {
        if (db.defs[i].id == 18) {
            db.defs[i].category = ITEM_ARMOR_HEAD;
            break;
        }
    }
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 30, .hp_max = 30,
        .x = 2, .y = 1, .level = 0, .active = true,
    };
    int energy_before = gs.droids[0].energy;
    assert(!combat_droid_attack_with_items(&gs, &creatures, 0, &db));
    assert(gs.droids[0].energy == energy_before);
    assert(creatures.creatures[0].hp == 30);
}

static void test_grenade_is_not_consumed_without_item_data(void) {
    GameState gs;
    CreatureList creatures = {0};
    ItemDatabase db = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_mission(&gs, 1));
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    gs.droids[0].items[0] = 60;

    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 30, .hp_max = 30,
        .x = 3, .y = 1, .level = 0, .active = true,
    };
    assert(!combat_throw_grenade(&gs, &creatures, &db));
    assert(gs.droids[0].items[0] == 60);
    assert(creatures.creatures[0].hp == 30);
}

static void test_grenade_rejects_id_with_wrong_item_category(void) {
    GameState gs;
    CreatureList creatures = {0};
    ItemDatabase db;
    item_db_init(&db);
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_mission(&gs, 1));
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    gs.droids[0].items[0] = 60;
    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;
    for (int i = 0; i < db.num_defs; i++) {
        if (db.defs[i].id == 60) {
            db.defs[i].category = ITEM_EXPLOSIVE;
            break;
        }
    }
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 30, .hp_max = 30,
        .x = 3, .y = 1, .level = 0, .active = true,
    };
    assert(!combat_throw_grenade(&gs, &creatures, &db));
    assert(gs.droids[0].items[0] == 60);
    assert(creatures.creatures[0].hp == 30);
}

static void test_combat_respects_spray_weapon_range(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_mission(&gs, 1));
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    gs.droids[0].weapons[0] = 33; /* spray weapon: range 45 */
    gs.droids[0].weapons[1] = 0;
    gs.droids[0].weapon_damage = 0x0505;

    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 30, .hp_max = 30,
        .x = 47, .y = 1, .level = 0, .active = true,
    };
    assert(!combat_droid_attack(&gs, &creatures, 0));
    assert(creatures.creatures[0].hp == 30);
    assert(gs.droids[0].energy == gs.droids[0].energy_max);
}

static void test_combat_uses_original_ranged_weapon_ranges(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_mission(&gs, 1));
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    gs.droids[0].weapons[0] = 21; /* rifle: range 15 */
    gs.droids[0].weapon_damage = 0x0505;

    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 30, .hp_max = 30,
        .x = 15, .y = 1, .level = 0, .active = true,
    };
    assert(combat_droid_attack(&gs, &creatures, 0));
}

static void test_combat_spray_splash_awards_kill_progression(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_mission(&gs, 1));
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    gs.droids[0].weapons[0] = 33; /* spray weapon */
    gs.droids[0].weapon_damage = 0x0505;
    for (int i = 0; i < 4; ++i)
        gs.droids[i].character_values[2] = 1;
    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    creatures.num_creatures = 2;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 1, .hp_max = 30,
        .x = 2, .y = 1, .level = 0, .active = true,
    };
    creatures.creatures[1] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 50, .hp_max = 50,
        .x = 2, .y = 2, .level = 0, .active = true,
    };
    uint32_t xp_before = gs.droids[0].xp;
    assert(combat_droid_attack(&gs, &creatures, 0));
    assert(!creatures.creatures[0].active);
    assert(!creatures.creatures[1].active);
    assert(creatures.creature_killed);
    assert(gs.droids[0].xp > xp_before);
    assert(gs.score > 0);
}

static void test_combat_alternate_kill_path_awards_progression(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_mission(&gs, 1));
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    for (int i = 0; i < 4; ++i)
        gs.droids[i].character_values[2] = 1;

    Creature *target = &creatures.creatures[0];
    *target = (Creature){
        .type = CREATURE_ALIEN1, .hp = 0, .hp_max = 30, .speed = 5,
        .x = 2, .y = 1, .level = 0, .active = true,
    };
    creatures.num_creatures = 1;
    uint32_t xp_before = gs.droids[0].xp;
    combat_register_kill(&gs, &creatures, target);

    assert(!target->active);
    assert(target->respawn_timer == 600);
    assert(creatures.creature_killed);
    assert(gs.score > 0);
    assert(gs.gold > 100);
    assert(gs.droids[0].xp > xp_before);

    uint32_t score_after = gs.score;
    int gold_after = gs.gold;
    uint32_t xp_after = gs.droids[0].xp;
    combat_register_kill(&gs, &creatures, target);
    assert(gs.score == score_after);
    assert(gs.gold == gold_after);
    assert(gs.droids[0].xp == xp_after);
}

static void test_native_connected_droid_can_throw_grenade_without_scalar_hp(void) {
    static GameState gs;
    CreatureList creatures = {0};
    ItemDatabase db;
    item_db_init(&db);
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_mission(&gs, 1));
    gs.captive_runtime_active = true;
    gs.selected_droid = 0;
    gs.droids[0].captive_disabled = false;
    gs.current_level = 0;
    gs.party_x = gs.party_y = 10;
    gs.party_dir = DIR_EAST;
    gs.droids[0].hp = gs.droids[0].hp_max = 0;
    gs.droids[0].chip_installed = true;
    gs.droids[0].captive_components_valid = true;
    gs.droids[0].items[0] = 60u;
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){.type = CREATURE_ALIEN1,
        .hp = 100, .hp_max = 100, .x = 12, .y = 10, .level = 0, .active = true};
    assert(combat_throw_grenade(&gs, &creatures, &db));
    assert(!gs.droids[0].items[0] && creatures.creatures[0].hp < 100);
    gs.droids[0].items[0] = 60u;
    gs.droids[0].captive_disabled = true;
    assert(!combat_throw_grenade(&gs, &creatures, &db));
    assert(gs.droids[0].items[0] == 60u);
}

static void test_combat_dead_droid_cannot_throw_grenade(void) {
    GameState gs;
    CreatureList creatures = {0};
    ItemDatabase db;
    item_db_init(&db);
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_mission(&gs, 1));
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    gs.droids[0].hp = 0;
    gs.droids[0].items[0] = 60;
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 10, .hp_max = 10,
        .x = 3, .y = 1, .level = 0, .active = true,
    };

    assert(!combat_throw_grenade(&gs, &creatures, &db));
    assert(gs.droids[0].items[0] == 60);
    assert(creatures.creatures[0].active);
    assert(creatures.creatures[0].hp == 10);
}

static void test_combat_melee_rejects_diagonal_target(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_mission(&gs, 1));
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    gs.droids[0].weapons[0] = 13; /* melee */
    gs.droids[0].weapon_damage = 0x0505;

    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 30, .hp_max = 30,
        .x = 2, .y = 2, .level = 0, .active = true,
    };
    assert(!combat_droid_attack(&gs, &creatures, 0));
    assert(creatures.creatures[0].hp == 30);
    assert(gs.droids[0].energy == gs.droids[0].energy_max);
}

static void test_combat_does_not_treat_non_weapon_as_ranged(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    gs.droids[0].weapons[0] = 1;  /* armour item, not a weapon */
    gs.droids[0].weapons[1] = 13; /* melee weapon */
    gs.droids[0].weapon_damage = 0x0505;

    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 30, .hp_max = 30,
        .x = 3, .y = 1, .level = 0, .active = true,
    };
    assert(!combat_droid_attack(&gs, &creatures, 0));
    assert(creatures.creatures[0].hp == 30);
    assert(gs.droids[0].energy == gs.droids[0].energy_max);
}

static void test_combat_requires_equipped_weapon(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    gs.droids[0].weapons[0] = 0;
    gs.droids[0].weapons[1] = 0;
    gs.droids[0].weapon_damage = 0xFFFF;

    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 30, .hp_max = 30,
        .x = 2, .y = 1, .level = 0, .active = true,
    };
    assert(!combat_droid_attack(&gs, &creatures, 0));
    assert(creatures.creatures[0].hp == 30);
    assert(gs.droids[0].energy == gs.droids[0].energy_max);
}

static void test_combat_skips_destroyed_droids(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    gs.droids[0].hp = 0;
    int living_hp[4];
    for (int i = 0; i < 4; i++) living_hp[i] = gs.droids[i].hp;
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 20, .hp_max = 20,
        .damage_min = 4, .damage_max = 4, .range = 4,
        .x = 2, .y = 1, .level = 0, .active = true, .alerted = true,
    };
    combat_tick(&creatures, &gs);
    assert(gs.droids[0].hp == 0);
    bool one_living_droid_was_hit = false;
    for (int i = 1; i < 4; i++)
        if (gs.droids[i].hp < living_hp[i]) one_living_droid_was_hit = true;
    assert(one_living_droid_was_hit);
}

static void test_combat_shield_absorbs_before_body_damage(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.difficulty = 1;
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    /* Isolate one living droid so the target choice is deterministic. */
    for (int i = 1; i < 4; ++i) gs.droids[i].hp = 0;
    gs.droids[0].shield = 58;
    gs.droids[0].shield_hp = 10;
    memset(gs.droids[0].body_part_hp, 255, sizeof(gs.droids[0].body_part_hp));
    uint8_t body_part_hp[6];
    memcpy(body_part_hp, gs.droids[0].body_part_hp, sizeof(body_part_hp));

    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 20, .hp_max = 20,
        .damage_min = 10, .damage_max = 10, .range = 1, .speed = 0,
        .x = 2, .y = 1, .level = 0, .active = true, .alerted = true,
    };
    int hp_before = gs.droids[0].hp;
    combat_tick(&creatures, &gs);

    assert(gs.droids[0].hp == hp_before);
    assert(gs.droids[0].shield_hp == 0);
    assert(memcmp(gs.droids[0].body_part_hp, body_part_hp,
                  sizeof(body_part_hp)) == 0);
    assert(creatures.last_attack_damage == 0);
    assert(creatures.attack_occurred);
}

static void test_combat_tick_enters_game_over_on_last_droid(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;
    for (int i = 0; i < 4; ++i) gs.droids[i].hp = 1;
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 20, .hp_max = 20,
        .damage_min = 10, .damage_max = 10, .range = 4,
        .speed = 0, .x = 2, .y = 1, .level = 0, .active = true,
        .alerted = true,
    };

    for (int i = 0; i < 4; ++i) {
        creatures.creatures[0].cooldown = 0;
        combat_tick(&creatures, &gs);
    }
    assert(gs.mode == STATE_GAMEOVER);
}

static void test_combat_ignores_invalid_creature_health(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;

    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 0, .hp_max = 0,
        .x = 2, .y = 1, .active = true,
    };
    assert(!combat_droid_attack(&gs, &creatures, 0));
    assert(gs.droids[0].energy == gs.droids[0].energy_max);
    int hp_before = gs.droids[0].hp;
    combat_tick(&creatures, &gs);
    assert(gs.droids[0].hp == hp_before);
    assert(!creatures.creatures[0].active);
}

static void test_combat_extreme_damage_does_not_wrap_hp(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;

    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 20, .hp_max = 20,
        .damage_min = INT16_MAX, .damage_max = INT16_MAX,
        .range = 4, .x = 2, .y = 1, .level = 0, .active = true,
        .alerted = true,
    };
    combat_tick(&creatures, &gs);
    int living_hp = 0;
    for (int i = 0; i < 4; i++)
        if (gs.droids[i].hp > 0) living_hp++;
    assert(living_hp == 3);
}

static void test_combat_does_not_heal_from_invalid_damage(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 10, .hp_max = 10,
        .damage_min = -100, .damage_max = -50, .range = 4,
        .x = 2, .y = 1, .level = 0, .active = true, .alerted = true
    };
    int hp_before = gs.droids[0].hp;
    combat_tick(&creatures, &gs);
    assert(gs.droids[0].hp <= hp_before);
}

static void test_combat_spawn_extreme_level_seed_is_defined(void) {
    GameState gs;
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    CreatureList creatures;
    combat_init(&creatures);
    combat_spawn_for_level(&creatures, &gs.levels[0], INT_MIN, UINT32_MAX);
    assert(creatures.num_creatures == 0);
    combat_init(&creatures);
    combat_spawn_for_level(&creatures, &gs.levels[0], INT_MAX, 0);
    assert(creatures.num_creatures == 0);
}

static void test_combat_spawn_normalizes_negative_creature_count(void) {
    GameState gs;
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);

    CreatureList creatures;
    combat_init(&creatures);
    creatures.num_creatures = -1;
    combat_spawn_for_level(&creatures, &gs.levels[0], 0, 1234);

    assert(creatures.num_creatures >= 0);
    assert(creatures.num_creatures <= MAX_CREATURES);
}

static void test_generator_counter_does_not_overflow(void) {
    GameState gs;
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    gs.generators_destroyed = INT_MAX;
    gs.generators_total = INT_MAX;
    gs.levels[0].cells[1][2].type = CELL_GENERATOR;
    combat_interact(&gs, NULL);
    assert(gs.generators_destroyed == INT_MAX);
}

static void test_combat_rejects_invalid_position_state(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.party_dir = 99;
    combat_interact(&gs, NULL);
    assert(!combat_droid_attack(&gs, &creatures, 0));
    combat_tick(&creatures, &gs);
    gs.party_dir = DIR_NORTH;
    gs.current_level = MAX_LEVELS;
    combat_interact(&gs, NULL);
    assert(!combat_droid_attack(&gs, &creatures, 0));
}

static void test_first_mission_uses_architect_seed_zero(void) {
    static GameState gs;
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(gs.base_id == 0);
    game_state_new_mission(&gs, 1);
    assert(gs.mission_seed == 0);
    assert(gs.num_levels > 0);
}

static void test_completed_captive_mission_enters_holomap(void) {
    GameState gs;
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 9);
    assert(game_state_new_mission(&gs, 9));
    gs.generators_destroyed = gs.generators_total;
    assert(game_state_complete_mission(&gs));
    assert(gs.mode == STATE_HOLAMAP);
}

static void test_extreme_mission_seed_is_defined(void) {
    GameState gs;
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    gs.base_id = 17;
    game_state_new_mission(&gs, INT_MAX);
    assert(gs.mission == INT_MAX);
    assert(gs.mission_seed == (uint32_t)((uint64_t)(INT_MAX - 1) * 11U + 17U));
    assert(gs.num_levels > 0);
}

static void test_campaign_progression(void) {
    static GameState gs;
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    gs.base_id = 3;
    game_state_new_mission(&gs, 9);
    assert(!game_state_complete_mission(&gs));
    gs.generators_destroyed = gs.generators_total;
    assert(game_state_complete_mission(&gs));
    assert(gs.mission == 9 && gs.mode == STATE_HOLAMAP);

    game_state_new_mission(&gs, 10);
    gs.generators_destroyed = gs.generators_total;
    assert(game_state_complete_mission(&gs));
    assert(gs.mode == STATE_VICTORY);
}

static void test_mission_completion_rejects_overshot_generator_count(void) {
    GameState gs;
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    gs.generators_total = 3;
    gs.generators_destroyed = 4;
    assert(!game_state_complete_mission(&gs));
    assert(gs.mode == STATE_MENU);
}

static void test_floor_change_rejects_corrupt_level_count(void) {
    GameState gs;
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    gs.num_levels = MAX_LEVELS + 1;
    gs.current_level = 0;
    assert(!game_state_change_floor(&gs, 1));
}

static void test_generated_floor_connections(void) {
    for (uint32_t seed = 0; seed < 64; seed++) {
        GameState gs;
        test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
        game_state_new_mission_seeded(&gs, 1, seed);
        assert(gs.mission_seed == seed);
        for (int level = 0; level + 1 < gs.num_levels; level++) {
            int down_x = -1, down_y = -1;
            for (int y = 0; y < MAP_HEIGHT; y++) {
                for (int x = 0; x < MAP_WIDTH; x++) {
                    if (gs.levels[level].cells[y][x].type == CELL_STAIRS_DOWN) {
                        down_x = x;
                        down_y = y;
                        break;
                    }
                }
                if (down_x >= 0) break;
            }
            assert(down_x >= 0 && down_y >= 0);
            gs.current_level = level;
            gs.party_x = down_x;
            gs.party_y = down_y;
            assert(game_state_change_floor(&gs, 1));
            assert(gs.current_level == level + 1);
            assert(game_state_change_floor(&gs, -1));
            assert(gs.current_level == level);
        }
    }
}

static void test_floor_arrival_rejects_active_creature(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission_seeded(&gs, 1, 17);

    int down_x = -1, down_y = -1;
    for (int y = 0; y < MAP_HEIGHT && down_x < 0; y++) {
        for (int x = 0; x < MAP_WIDTH; x++) {
            if (gs.levels[0].cells[y][x].type == CELL_STAIRS_DOWN) {
                down_x = x;
                down_y = y;
                break;
            }
        }
    }
    assert(down_x >= 0 && down_y >= 0);
    int arrival_x = -1, arrival_y = -1;
    for (int y = 0; y < MAP_HEIGHT && arrival_x < 0; y++) {
        for (int x = 0; x < MAP_WIDTH; x++) {
            if (gs.levels[1].cells[y][x].type == CELL_STAIRS_UP) {
                arrival_x = x;
                arrival_y = y;
                break;
            }
        }
    }
    assert(arrival_x >= 0 && arrival_y >= 0);
    gs.current_level = 0;
    gs.party_x = down_x;
    gs.party_y = down_y;
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 10, .hp_max = 10,
        .x = arrival_x, .y = arrival_y, .level = 1, .active = true
    };
    uint8_t origin_flags = gs.levels[0].cells[down_y][down_x].flags;
    uint8_t arrival_flags = gs.levels[1].cells[arrival_y][arrival_x].flags;
    assert(!combat_change_floor_if_clear(&gs, &creatures, 1));
    assert(gs.current_level == 0 && gs.party_x == down_x && gs.party_y == down_y);
    assert(gs.levels[0].cells[down_y][down_x].flags == origin_flags);
    assert(gs.levels[1].cells[arrival_y][arrival_x].flags == arrival_flags);

    creatures.creatures[0].active = false;
    assert(combat_change_floor_if_clear(&gs, &creatures, 1));
    assert(gs.current_level == 1 && gs.party_x == arrival_x && gs.party_y == arrival_y);
    assert(gs.levels[0].cells[down_y][down_x].flags & MAP_CELL_FLAG_VISITED);
    assert(gs.levels[1].cells[arrival_y][arrival_x].flags & MAP_CELL_FLAG_VISITED);
}

static void test_combat_los_rejects_corrupt_level_count(void) {
    GameState gs;
    CreatureList creatures = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.num_levels = MAX_LEVELS + 1;
    gs.current_level = MAX_LEVELS;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 10, .hp_max = 10,
        .x = 2, .y = 1, .level = MAX_LEVELS, .active = true
    };
    assert(!combat_droid_attack(&gs, &creatures, 0));
}

static void test_init_normalizes_invalid_mission(void) {
    GameState gs;
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 0);
    assert(gs.mission == 1);
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, -7);
    assert(gs.mission == 1);
}

static void test_captive_party_marker_follows_successful_steps(void) {
    GameState *gs = calloc(1, sizeof(*gs));
    assert(gs);
    game_state_init(gs, GAME_CAPTIVE, 1);
    gs->num_levels = 1;
    gs->current_level = 0;
    gs->party_x = 10;
    gs->party_y = 10;
    MapCell *origin = &gs->levels[0].cells[10][10];
    MapCell *target = &gs->levels[0].cells[10][11];
    origin->type = target->type = CELL_FLOOR;
    origin->gm_source_type = target->gm_source_type = 0;
    origin->captive_code = target->captive_code = 0x20u;
    origin->flags = 0x80u;
    target->flags = 0x01u;
    target->type = CELL_WALL;
    assert(!game_state_can_move_party(gs, 1, 0));
    assert(!game_state_can_move_party(gs, 1, 1));
    assert(!game_state_can_move_party(NULL, 1, 0));
    assert(!game_state_move_party(gs, 1, 0));
    assert((origin->flags & (uint8_t)~MAP_CELL_FLAG_VISITED) == 0x80u && (target->flags & (uint8_t)~MAP_CELL_FLAG_VISITED) == 0x01u);
    target->type = CELL_FLOOR;
    uint8_t origin_flags = origin->flags, target_flags = target->flags;
    assert(game_state_can_move_party(gs, 1, 0));
    assert(game_state_can_move_party(gs, 1, 0));
    assert(gs->party_x == 10 && gs->party_y == 10);
    assert(origin->flags == origin_flags && target->flags == target_flags);
    assert(game_state_move_party(gs, 1, 0));
    assert((origin->flags & (uint8_t)~MAP_CELL_FLAG_VISITED) == 0 && (target->flags & (uint8_t)~MAP_CELL_FLAG_VISITED) == 0x81u);
    assert(origin->captive_code == 0x20u && target->captive_code == 0x20u);
    assert(game_state_move_party(gs, -1, 0));
    assert((origin->flags & (uint8_t)~MAP_CELL_FLAG_VISITED) == 0x80u && (target->flags & (uint8_t)~MAP_CELL_FLAG_VISITED) == 0x01u);
    free(gs);
}

static void test_captive_auxiliary_reveal_follows_movement(void) {
    GameState *gs = calloc(1, sizeof(*gs));
    assert(gs);
    game_state_init(gs, GAME_CAPTIVE, 1);
    gs->num_levels = 1;
    gs->party_x = 1;
    gs->party_y = 0;
    DungeonLevel *level = &gs->levels[0];
    level->cells[0][0].type = CELL_FLOOR;
    level->cells[0][0].gm_source_type = 0;
    level->cells[0][0].captive_code = 0x20u;
    level->cells[0][0].captive_aux = 0x13u;
    level->cells[0][1].captive_aux = 0x24u;
    level->cells[1][0].captive_aux = 0x35u;
    level->cells[1][1].captive_aux = 0x46u;
    assert(game_state_move_party(gs, -1, 0));
    assert(level->cells[0][0].captive_aux == 0x93u);
    assert(level->cells[0][1].captive_aux == 0xA4u);
    assert(level->cells[1][0].captive_aux == 0xB5u);
    assert(level->cells[1][1].captive_aux == 0x46u);
    level->cells[0][1].gm_source_type = 0;
    level->cells[0][1].captive_code = 0x60u;
    assert(game_state_relocate_party(gs, 1, 0));
    assert(level->cells[1][1].captive_aux == 0x46u);
    free(gs);
}

static void test_captive_floor_transition_reveals_arrival(void) {
    GameState *gs = calloc(1, sizeof(*gs));
    assert(gs);
    game_state_init(gs, GAME_CAPTIVE, 1);
    gs->num_levels = 2;
    gs->party_x = gs->party_y = 5;
    gs->levels[0].cells[5][5].type = CELL_STAIRS_DOWN;
    gs->levels[1].cells[7][8].type = CELL_STAIRS_UP;
    gs->levels[1].cells[7][8].captive_aux = 0x23u;
    gs->levels[1].cells[7][9].captive_aux = 0x34u;
    gs->captive_runtime_active = 1u;
    gs->captive_runtime.camera_preview = true;
    assert(game_state_change_floor(gs, 1));
    assert(!gs->captive_runtime.camera_preview);
    assert(gs->levels[1].cells[7][8].captive_aux == 0xA3u);
    assert(gs->levels[1].cells[7][9].captive_aux == 0xB4u);
    assert(gs->levels[1].cells[8][9].captive_aux == 0u);
    gs->levels[0].cells[5][5].captive_code = 0x60u;
    assert(game_state_change_floor(gs, -1));
    assert(gs->levels[0].cells[5][5].captive_aux == 0u);
    free(gs);
}

static void test_captive_record_steps_use_live_marker(void) {
    static GameState gs;
    game_state_init(&gs, GAME_CAPTIVE, 1);
    gs.num_levels = 1;
    gs.party_x = gs.party_y = 10;
    captive_step_records_init(&gs.captive_step_records);
    MapCell *target = &gs.levels[0].cells[10][11];
    target->type = CELL_FLOOR;
    target->gm_source_type = 0;
    target->captive_code = 0xD0u;
    target->flags = 0;
    assert(game_state_can_move_party(&gs, 1, 0));
    target->captive_code = 0x50u;
    target->flags = 0x80u;
    assert(!game_state_can_move_party(&gs, 1, 0));
    target->flags = 0;
    gs.captive_step_records.code_50[0] = (CaptiveStepRecord){0x0A0Bu, 1u};
    assert(!game_state_can_move_party(&gs, 1, 0));
    gs.captive_step_records.code_50[0].state = 2u;
    assert(game_state_can_move_party(&gs, 1, 0));
}

static void test_captive_direct_steps_use_live_marker(void) {
    static GameState gs;
    game_state_init(&gs, GAME_CAPTIVE, 1);
    gs.num_levels = 1;
    gs.captive_runtime_active = 1u;
    assert(captive_droid_connect_chip(&gs.droids[0], 0, "TEST"));
    gs.droids[0].energy = gs.droids[0].energy_max = 10;
    gs.party_x = gs.party_y = 10;
    MapCell *target = &gs.levels[0].cells[10][11];
    target->type = CELL_FLOOR;
    target->gm_source_type = 0;
    const uint8_t codes[] = {0x1Eu, 0x20u, 0x60u};
    for (unsigned i = 0; i < sizeof(codes); ++i) {
        target->captive_code = (uint8_t)(codes[i] | 0x80u);
        target->flags = 0;
        assert(game_state_can_move_party(&gs, 1, 0));
        target->captive_code = codes[i];
        target->flags = 0x80u;
        assert(!game_state_can_move_party(&gs, 1, 0));
    }
}

static void test_live_steps_without_gm_provenance(void) {
    static GameState gs;
    game_state_init(&gs, GAME_CAPTIVE, 1);
    gs.num_levels = 1;
    gs.party_x = gs.party_y = 10;
    MapCell *target = &gs.levels[0].cells[10][11];
    target->type = CELL_FLOOR;
    target->gm_source_type = UINT16_MAX;
    target->flags = 0u;
    gs.captive_runtime_active = 1u;
    assert(captive_droid_connect_chip(&gs.droids[0], 0, "TEST"));
    gs.droids[0].energy = gs.droids[0].energy_max = 10;
    target->captive_code = 0x2Eu;
    assert(!game_state_can_move_party(&gs, 1, 0));
    target->captive_code = 0x20u;
    assert(game_state_can_move_party(&gs, 1, 0));
    target->captive_code = 0x39u;
    assert(!game_state_can_move_party(&gs, 1, 0));
    target->captive_code = 0x38u;
    assert(game_state_can_move_party(&gs, 1, 0));
    target->flags = 0x80u;
    assert(!game_state_can_move_party(&gs, 1, 0));
    gs.captive_runtime_active = 0u;
    target->captive_code = 0x2Eu;
    target->flags = 0u;
    assert(game_state_can_move_party(&gs, 1, 0));
}

static void test_captive_openable_door_exit(void) {
    GameState *gs = calloc(1, sizeof(*gs));
    assert(gs);
    game_state_init(gs, GAME_CAPTIVE, 1);
    gs->num_levels = 1;
    gs->party_x = gs->party_y = 10;
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    for (unsigned direction = 0; direction < 4; ++direction) {
        MapCell *adjacent = &gs->levels[0].cells[10 + dy[direction]][10 + dx[direction]];
        adjacent->type = CELL_DOOR;
        adjacent->gm_source_type = 0x22u;
        for (unsigned code = 0x10u; code <= 0x13u; ++code) {
            for (unsigned marker = 0; marker <= 0x80u; marker += 0x80u) {
                adjacent->captive_code = (uint8_t)(code | marker);
                assert(!game_state_can_move_party(gs, dx[direction], dy[direction]));
                assert(game_state_can_enter_after_opening_door(gs, dx[direction], dy[direction]) ==
                       ((code & 3u) == ((4u - direction) & 3u)));
                assert(adjacent->type == CELL_DOOR && gs->party_x == 10 && gs->party_y == 10);
                gs->party_dir = (Direction)direction;
                bool expected = (code & 3u) == ((4u - direction) & 3u);
                assert(game_state_captive_open_door(gs) == expected);
                assert(adjacent->type == (expected ? CELL_FLOOR : CELL_DOOR));
                assert(adjacent->captive_code == (uint8_t)(code | marker));
                if (expected) assert(game_state_can_move_party(gs, dx[direction], dy[direction]));
                adjacent->type = CELL_DOOR;
            }
        }
    }
    MapCell *door = &gs->levels[0].cells[10][11];
    door->captive_code = 0x11u;
    door->type = CELL_DOOR_LOCKED;
    assert(!game_state_can_enter_after_opening_door(gs, 1, 0));
    door->type = CELL_DOOR;
    door->captive_code = 0x93u;
    assert(game_state_can_enter_after_opening_door(gs, 1, 0));
    gs->party_dir = DIR_EAST;
    assert(game_state_captive_open_door(gs));
    assert(door->type == CELL_FLOOR && door->captive_code == 0x93u);
    assert(game_state_can_move_party(gs, 1, 0));
    /* A live marker remains after opening and prevents entry until cleared. */
    gs->captive_runtime_active = 1u;
    assert(captive_droid_connect_chip(&gs->droids[0], 0, "TEST"));
    gs->droids[0].energy = gs->droids[0].energy_max = 10;
    door->type = CELL_DOOR;
    door->flags |= 0x80u;
    assert(!game_state_can_enter_after_opening_door(gs, 1, 0));
    assert(game_state_captive_open_door(gs));
    assert(!game_state_can_move_party(gs, 1, 0));
    door->flags &= (uint8_t)~0x80u;
    assert(game_state_can_move_party(gs, 1, 0));
    /* The return-phase gate applies to both opening and exit planning. */
    for (unsigned phase = 0u; phase <= 4u; ++phase) {
        gs->captive_runtime.return_clock.phase = (uint16_t)phase;
        door->type = CELL_DOOR;
        door->captive_code = 0x93u;
        assert(game_state_can_enter_after_opening_door(gs, 1, 0) == (phase <= 1u));
        assert(game_state_captive_open_door(gs) == (phase <= 1u));
        assert(door->type == (phase <= 1u ? CELL_FLOOR : CELL_DOOR));
    }
    gs->captive_runtime.return_clock.phase = 0u;
    gs->captive_runtime_active = 0u;
    door->type = CELL_DOOR;
    door->captive_code = 0x91u;
    assert(!game_state_can_enter_after_opening_door(gs, 1, 0));
    door->captive_code = 0x10u;
    door->gm_source_type = UINT16_MAX;
    assert(!game_state_can_enter_after_opening_door(gs, 1, 0));
    assert(!game_state_can_enter_after_opening_door(gs, 1, 1));
    assert(!game_state_can_enter_after_opening_door(NULL, 1, 0));
    door->gm_source_type = 0x22u;
    door->captive_code = 0x13u;
    door->flags = 0u;
    gs->droids[0].hp_max = gs->droids[0].hp = 100;
    gs->droids[0].energy_max = 100;
    gs->droids[0].energy = 0;
    assert(!game_state_can_enter_after_opening_door(gs, 1, 0));
    gs->droids[0].energy = 1;
    assert(game_state_can_enter_after_opening_door(gs, 1, 0));
    /* Setup-phase movement must recognize the opened door without changing
     * its original GM code, and must still respect live occupancy. */
    gs->captive_runtime_active = 1u;
    gs->captive_gm_cx = 2u;
    gs->party_dir = DIR_EAST;
    gs->levels[0].cells[10][10].captive_code = 0x3au;
    assert(!game_state_can_enter_after_opening_door(gs, 1, 0));
    gs->levels[0].cells[10][10].captive_code = 0x20u;
    door->flags = 0x80u;
    assert(!game_state_can_enter_after_opening_door(gs, 1, 0));
    assert(game_state_captive_open_door(gs));
    assert(!game_state_can_move_party(gs, 1, 0));
    door->flags = 0u;
    assert(door->captive_code == 0x17u && game_state_can_move_party(gs, 1, 0));
    gs->levels[0].cells[10][10].captive_code = 0x3au;
    assert(!game_state_can_move_party(gs, 1, 0));
    gs->levels[0].cells[10][10].captive_code = 0x20u;
    assert(game_state_move_party(gs, 1, 0) && gs->party_x == 11);
    gs->party_x = MAP_WIDTH - 1;
    assert(!game_state_can_enter_after_opening_door(gs, 1, 0));
    /* Exit planning must agree with the actual step after opening, including
     * directional edges in the active dungeon as well as setup. */
    gs->party_x = gs->party_y = 10;
    for (unsigned phase = 0u; phase <= 2u; phase += 2u) {
        gs->captive_gm_cx = (uint16_t)phase;
        for (unsigned direction = 0u; direction < 4u; ++direction) {
            gs->party_dir = (Direction)direction;
            MapCell *adjacent = &gs->levels[0].cells[10 + dy[direction]][10 + dx[direction]];
            for (unsigned origin = 0u; origin < 128u; ++origin) {
                gs->levels[0].cells[10][10].captive_code = (uint8_t)origin;
                adjacent->type = CELL_DOOR;
                adjacent->gm_source_type = 0x22u;
                adjacent->captive_code = (uint8_t)(0x10u | ((4u - direction) & 3u));
                adjacent->flags = 0u;
                bool planned = game_state_can_enter_after_opening_door(gs, dx[direction], dy[direction]);
                assert(game_state_captive_open_door(gs));
                assert(planned == game_state_can_move_party(gs, dx[direction], dy[direction]));
            }
        }
    }
    /* A door link can clear the cell occupied by the party. Moving away
     * must not restore its former underlying marker. */
    gs->captive_gm_cx = 0u;
    gs->party_dir = DIR_EAST;
    MapCell *origin = &gs->levels[0].cells[10][10];
    origin->captive_code = 0x20u;
    origin->flags |= 0x80u;
    gs->captive_runtime.party_marker_underlay = true;
    door = &gs->levels[0].cells[10][11];
    door->type = CELL_DOOR;
    door->gm_source_type = 0x22u;
    door->captive_code = 0x13u;
    door->flags = 0u;
    memset(gs->captive_runtime.door_links, 0xff, sizeof(gs->captive_runtime.door_links));
    const uint8_t return_link[4] = {11u, 10u, 10u, 10u};
    memcpy(gs->captive_runtime.door_links, return_link, sizeof(return_link));
    assert(game_state_captive_open_door(gs));
    assert((origin->flags & 0x80u) && !gs->captive_runtime.party_marker_underlay);
    assert(game_state_relocate_party(gs, 11, 10));
    assert(!(origin->flags & 0x80u));
    free(gs);
}

static void test_captive_directional_cell_steps(void) {
    GameState *gs = calloc(1, sizeof(*gs));
    assert(gs);
    game_state_init(gs, GAME_CAPTIVE, 1);
    gs->num_levels = 1;
    gs->current_level = 0;
    gs->party_x = gs->party_y = 10;
    MapCell *east = &gs->levels[0].cells[10][11];
    MapCell *north = &gs->levels[0].cells[9][10];
    east->type = north->type = CELL_FLOOR;
    east->gm_source_type = north->gm_source_type = 0;
    east->captive_code = north->captive_code = 0x38u;
    assert(!game_state_move_party(gs, 0, -1));
    assert(game_state_move_party(gs, 1, 0));
    gs->party_x = gs->party_y = 10;
    east->captive_code = north->captive_code = 0x39u;
    assert(!game_state_move_party(gs, 1, 0));
    assert(game_state_move_party(gs, 0, -1));
    free(gs);
}

static void test_captive_live_directional_edges(void) {
    GameState *gs = calloc(1u, sizeof(*gs));
    assert(gs);
    game_state_init(gs, GAME_CAPTIVE, 1);
    gs->num_levels = 1;
    gs->current_level = 0;
    gs->party_x = gs->party_y = 10;
    gs->captive_runtime_active = 1u;
    gs->captive_gm_cx = 0u;
    assert(captive_droid_connect_chip(&gs->droids[0], 0, "TEST"));
    gs->droids[0].energy = gs->droids[0].energy_max = 10;
    const int dx[] = {0, -1, 0, 1}, dy[] = {-1, 0, 1, 0};
    const uint8_t codes[] = {0x20u, 0x38u, 0x39u, 0x3au};
    MapCell *origin = &gs->levels[0].cells[10][10];
    for (unsigned direction = 0; direction < 4u; ++direction) {
        MapCell *target = &gs->levels[0].cells[10 + dy[direction]][10 + dx[direction]];
        target->gm_source_type = 0u;
        for (unsigned s = 0; s < 4u; ++s) {
            for (unsigned t = 0; t < 4u; ++t) {
                for (unsigned marked = 0; marked < 2u; ++marked) {
                    origin->captive_code = codes[s];
                    target->captive_code = codes[t];
                    target->type = codes[t] == 0x3au ? CELL_WALL : CELL_FLOOR;
                    target->flags = marked ? 0x80u : 0u;
                    uint8_t edge = direction == 1u || direction == 2u ? codes[t] : codes[s];
                    bool expected = !marked && edge != 0x3au && edge != 0x38u + (direction & 1u);
                    assert(game_state_can_move_party(gs, dx[direction], dy[direction]) == expected);
                }
            }
        }
    }
    free(gs);
}

static void test_captive_live_open_iris_blocks_step(void) {
    GameState *gs = calloc(1u, sizeof(*gs));
    assert(gs);
    game_state_init(gs, GAME_CAPTIVE, 1);
    gs->num_levels = 1;
    gs->current_level = 0;
    gs->party_x = gs->party_y = 10;
    gs->captive_runtime_active = 1u;
    gs->captive_gm_cx = 0u;
    assert(captive_droid_connect_chip(&gs->droids[0], 0, "TEST"));
    gs->droids[0].energy = gs->droids[0].energy_max = 10;
    const int dx[] = {0, -1, 0, 1}, dy[] = {-1, 0, 1, 0};
    gs->levels[0].cells[10][10].captive_code = 0x20u;
    for (unsigned direction = 0u; direction < 4u; ++direction) {
        MapCell *target = &gs->levels[0].cells[10 + dy[direction]][10 + dx[direction]];
        target->gm_source_type = 0x15u;
        target->flags = 0u;
        for (unsigned code = 0x40u; code <= 0x4fu; ++code) {
            target->captive_code = (uint8_t)code;
            target->type = CELL_IRIS_LOCKED_0;
            assert(!game_state_can_move_party(gs, dx[direction], dy[direction]));
            target->type = CELL_IRIS_OPEN;
            assert(!game_state_can_move_party(gs, dx[direction], dy[direction]));
        }
    }
    free(gs);
}

static void test_captive_live_special_steps(void) {
    GameState *gs = calloc(1u, sizeof(*gs));
    assert(gs);
    game_state_init(gs, GAME_CAPTIVE, 1);
    gs->num_levels = 1;
    gs->current_level = 0;
    gs->captive_runtime_active = 1u;
    gs->captive_gm_cx = 0u;
    assert(captive_droid_connect_chip(&gs->droids[0], 0, "TEST"));
    gs->droids[0].energy = gs->droids[0].energy_max = 10;
    MapCell *origin = &gs->levels[0].cells[10][10];
    MapCell *target = &gs->levels[0].cells[10][11];
    origin->captive_code = 0x20u;
    target->gm_source_type = 0u;
    target->type = CELL_WALL;
    const uint8_t codes[] = {0x1cu, 0x1du, 0x30u, 0x3cu, 0x3du};
    for (unsigned i = 0u; i < sizeof(codes); ++i) {
        for (unsigned facing = 0u; facing < 4u; ++facing) {
            gs->party_x = gs->party_y = 10;
            gs->party_dir = (Direction)facing;
            target->captive_code = codes[i];
            target->flags = 0x80u;
            assert(!game_state_move_party(gs, 1, 0) && gs->party_dir == (Direction)facing);
            target->flags = 0u;
            assert(game_state_move_party(gs, 1, 0));
            int turn = codes[i] == 0x3cu ? 1 : codes[i] == 0x3du ? -1 : 0;
            assert(gs->party_dir == (Direction)(((int)facing + turn + 4) & 3));
        }
    }
    free(gs);
}

static bool test_teleport_blocked(const void *context, int level, int x, int y) {
    const int *blocked_x = context;
    return blocked_x && level == 0 && x == *blocked_x && y == 10;
}

static void test_captive_teleport_and_rollback_markers(void) {
    GameState *gs = calloc(1, sizeof(*gs));
    assert(gs);
    game_state_init(gs, GAME_CAPTIVE, 1);
    gs->num_levels = 1;
    gs->current_level = 0;
    gs->party_x = 10;
    gs->party_y = 10;
    MapCell *origin = &gs->levels[0].cells[10][10];
    MapCell *target = &gs->levels[0].cells[10][20];
    origin->type = target->type = CELL_FLOOR;
    origin->gm_source_type = target->gm_source_type = 0;
    origin->captive_code = 0xA0u;
    target->captive_code = 0x20u;
    origin->flags = 0x80u;
    target->flags = 0x01u;
    PuzzleList puzzles = {0};
    puzzles.num_puzzles = 1;
    puzzles.puzzles[0] = (Puzzle){
        .type = PUZZLE_TELEPORTER_TRAP, .x = 10, .y = 10, .level = 0,
        .target_x = 20, .target_y = 10
    };
    int blocked_x = 20;
    uint8_t target_aux = target->captive_aux;
    uint8_t target_flags = target->flags;
    assert(puzzle_interact_guarded(&puzzles, gs, 10, 10, DIR_NORTH,
                                   test_teleport_blocked, &blocked_x));
    puzzle_check_step_guarded(&puzzles, gs, 10, 10, test_teleport_blocked, &blocked_x);
    assert(gs->party_x == 10 && gs->party_y == 10);
    assert(target->flags == target_flags && target->captive_aux == target_aux);
    blocked_x = -1;
    puzzle_check_step_guarded(&puzzles, gs, 10, 10, test_teleport_blocked, &blocked_x);
    assert(gs->party_x == 20 && gs->party_y == 10);
    assert(game_state_relocate_party(gs, 10, 10));
    assert(puzzle_interact(&puzzles, gs, 10, 10, DIR_NORTH));
    assert(gs->party_x == 20 && gs->party_y == 10);
    assert((origin->flags & (uint8_t)~MAP_CELL_FLAG_VISITED) == 0x80u && (target->flags & (uint8_t)~MAP_CELL_FLAG_VISITED) == 0x81u);
    assert(game_state_relocate_party(gs, 10, 10));
    assert((origin->flags & (uint8_t)~MAP_CELL_FLAG_VISITED) == 0x80u && (target->flags & (uint8_t)~MAP_CELL_FLAG_VISITED) == 0x01u);
    target->type = CELL_IRIS_LOCKED_0;
    assert(puzzle_interact(&puzzles, gs, 10, 10, DIR_NORTH));
    puzzle_check_step(&puzzles, gs, 10, 10);
    assert(gs->party_x == 10 && gs->party_y == 10);
    target->type = CELL_FLOOR;
    puzzle_check_step(&puzzles, gs, 10, 10);
    assert(gs->party_x == 20 && gs->party_y == 10);
    assert((target->flags & (uint8_t)~MAP_CELL_FLAG_VISITED) == 0x81u);
    assert(!game_state_relocate_party(gs, -1, 10));
    assert(origin->captive_code == 0xA0u && target->captive_code == 0x20u);
    free(gs);
}

static void test_captive_landing_preserves_campaign_and_handoff(void) {
    GameState *gs = calloc(1, sizeof(*gs));
    assert(gs);
    game_state_init(gs, GAME_CAPTIVE, 2);
    gs->mission_seed = 1u;
    assert(game_state_new_captive_mission_at_landing(
        gs, 2, 11u, 150u, 2u, 1u));
    assert(gs->mission == 2 && gs->mission_seed == 1u);
    assert(gs->captive_gm_ax == 11u && gs->captive_gm_bx == 150u &&
           gs->captive_gm_cx == 2u && gs->captive_gm_dx == 1u);
    assert((gs->levels[0].cells[gs->party_y][gs->party_x].captive_code & 0x7Fu) == 0x2Eu);
    free(gs);
}

static void test_captive_generated_waypoint_matches_map(void) {
    DungeonLevel *a = malloc(sizeof(*a)), *b = malloc(sizeof(*b));
    assert(a && b);
    const CaptiveDosGmParams params = {0u, 0u, 2u, 0u};
    int expected_x, expected_y;
    assert(captive_gm_dungeon_waypoint(&params, &expected_x, &expected_y));
    for (unsigned landing = 0u; landing < 2u; ++landing) {
        int ax, ay, bx, by, wx, wy;
        uint16_t at, bt;
        assert(captive_gm_build_level_with_return_target(a, &params, landing != 0u,
            &ax, &ay, &at) == 0);
        assert(captive_gm_build_level_with_waypoint(b, &params, landing != 0u,
            &bx, &by, &bt, &wx, &wy) == 0);
        assert(ax == bx && ay == by && at == bt);
        assert(wx == expected_x && wy == expected_y);
        assert(memcmp(a, b, sizeof(*a)) == 0);
    }
    int x, y, wx, wy;
    uint16_t target;
    assert(captive_gm_build_level_with_waypoint(a, &params, true, &x, &y,
        &target, NULL, &wy) != 0);
    free(a);
    free(b);
}

static void test_captive_new_dungeon_view(void) {
    GameState *gs = calloc(1, sizeof(*gs));
    assert(gs);
    game_state_init(gs, GAME_CAPTIVE, 1);
    for (unsigned landing = 0; landing < 2; ++landing) {
        gs->map_overlay = true;
        gs->paused = true;
        gs->mode = STATE_PAUSE;
        gs->move_cooldown = 7u;
        gs->captive_move_fraction = 820u;
        /* A rejected handoff must leave the current view intact. */
        assert(!game_state_new_captive_mission_with_gm_params(gs, 0, 0, 0, 2, 0));
        assert(gs->map_overlay && gs->paused && gs->mode == STATE_PAUSE);
        assert(gs->move_cooldown == 7u && gs->captive_move_fraction == 820u);
        bool ready = landing
            ? game_state_new_captive_mission_at_landing(gs, 1, 0, 0, 2, 0)
            : game_state_new_captive_mission_with_gm_params(gs, 1, 0, 0, 2, 0);
        assert(ready);
        assert(!gs->map_overlay && !gs->paused && gs->mode == STATE_GAME);
        assert(!gs->move_cooldown && !gs->captive_move_fraction);
    }
    free(gs);
}

static void test_captive_return_requires_waypoint(void) {
    GameState *gs = calloc(1, sizeof(*gs));
    assert(gs);
    game_state_init(gs, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(gs, 1, 0, 0, 2, 0));
    CaptiveDosGmParams params = {0, 0, 2, 0};
    int x, y;
    assert(captive_gm_dungeon_waypoint(&params, &x, &y));
    assert(x == 22 && y == 22);
    assert(gs->captive_setup_x == x && gs->captive_setup_y == y);
    assert(!game_state_captive_return_ready(gs));
    gs->captive_route_index = 1u;
    assert(game_state_relocate_party(gs, x, y));
    assert(game_state_captive_setup_pending(gs));
    gs->captive_runtime_active = 1u;
    gs->captive_runtime.return_clock.phase = 4u;
    assert(!game_state_captive_setup_pending(gs));
    gs->captive_runtime_active = 0u;
    gs->captive_runtime.return_clock.phase = 0u;
    assert(!game_state_captive_return_ready(gs));
    assert(game_state_relocate_party(gs, 1, 0));
    assert(!game_state_captive_return_ready(gs));
    assert(game_state_relocate_party(gs, x, y));
    assert(game_state_captive_advance_setup(gs));
    assert(game_state_captive_return_ready(gs));
    assert(game_state_relocate_party(gs, 1, 0));
    gs->captive_return_target = 1u;
    gs->captive_runtime_active = 1u;
    gs->captive_runtime.navigation_dirty = 0u;
    gs->party_dir = DIR_SOUTH;
    assert(!game_state_captive_mark_return_edge(gs));
    assert(gs->captive_runtime.navigation_dirty == 0u);
    gs->party_dir = DIR_NORTH;
    gs->captive_runtime.return_clock.phase = 4u;
    /* The 700E edge gate checks phase 3, independent of the return clock. */
    assert(game_state_captive_return_ready(gs));
    assert(game_state_captive_mark_return_edge(gs));
    assert(gs->captive_runtime.navigation_dirty == 0xFFu);
    gs->captive_runtime.navigation_dirty = 0u;
    gs->captive_runtime.return_clock.phase = 0u;
    gs->paused = true;
    assert(!game_state_captive_mark_return_edge(gs));
    gs->paused = false;
    assert(game_state_captive_mark_return_edge(gs));
    assert(gs->captive_runtime.navigation_dirty == 0xFFu);
    /* Selector 6 starts in phase 2 and cannot use the phase-1 arrival gate. */
    gs->captive_gm_cx = 6u;
    assert(!game_state_captive_return_ready(gs));
    gs->captive_runtime.return_clock.phase = 4u;
    gs->captive_runtime.camera_preview = true;
    assert(game_state_relocate_party(gs, 2, 0));
    assert(!gs->captive_runtime.camera_preview);
    free(gs);
}

static void test_captive_setup_transition(void) {
    static GameState gs;
    game_state_init(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&gs, 1, 0, 0, 2, 0));
    gs.captive_route_index = 1u;
    gs.droids[0].energy = 123;
    assert(!game_state_captive_setup_pending(&gs));
    assert(!game_state_captive_advance_setup(&gs));
    /* A corrupt checkpoint must not trigger a handoff outside the map. */
    int saved_x = gs.party_x;
    int16_t saved_setup_x = gs.captive_setup_x;
    gs.party_x = gs.captive_setup_x = MAP_WIDTH;
    int saved_y = gs.party_y;
    gs.party_y = gs.captive_setup_y;
    assert(!game_state_captive_setup_pending(&gs));
    assert(!game_state_captive_advance_setup(&gs));
    gs.party_x = saved_x;
    gs.party_y = saved_y;
    gs.captive_setup_x = saved_setup_x;
    assert(game_state_relocate_party(&gs, gs.captive_setup_x, gs.captive_setup_y));
    assert(game_state_captive_setup_pending(&gs));
    gs.party_dir = DIR_WEST;
    gs.move_cooldown = 7u;
    gs.captive_move_fraction = 820u;
    assert(game_state_captive_advance_setup(&gs));
    assert(!gs.move_cooldown && !gs.captive_move_fraction);
    assert(gs.party_dir == DIR_SOUTH);
    assert(gs.captive_gm_cx == 0u && gs.captive_route_index == 1u &&
           gs.droids[0].energy == 123 && gs.party_y == 0);
    assert(gs.levels[0].cells[gs.party_y][gs.party_x].flags & 0x80u);
    CreatureList entities;
    combat_init(&entities);
    /* Phase 3 contains mixed multi-instance groups. The current entity
     * importer rejects them atomically until the runtime scheduler is wired. */
    assert(combat_import_captive_gm_entities_checked(&gs, &entities) ==
           CAPTIVE_IMPORT_MULTIPLE_INSTANCES);
    assert(entities.num_creatures == 0);
    assert(!game_state_captive_setup_pending(&gs));
    assert(!game_state_captive_advance_setup(&gs));
}

static void test_captive_landing_recovery_uses_generated_position(void) {
    GameState *gs = calloc(1, sizeof(*gs));
    assert(gs);
    game_state_init(gs, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(gs, 1, 0, 0, 2, 0));
    int x, y;
    CaptiveDosGmParams params = {0, 0, 2, 0};
    assert(captive_gm_landing_position(&params, &x, &y));
    assert(x == gs->party_x && y == gs->party_y);
    assert(game_state_captive_near_landing(gs));
    assert(game_state_relocate_party(gs, x, y + 1));
    assert(game_state_captive_near_landing(gs));
    assert(game_state_relocate_party(gs, x + 1, y + 1));
    assert(!game_state_captive_near_landing(gs));
    MapCell *fake = &gs->levels[0].cells[1][1];
    fake->captive_code = 0x2Eu;
    fake->gm_source_type = 0x13u;
    assert(game_state_relocate_party(gs, 1, 2));
    assert(!game_state_captive_near_landing(gs));
    /* The interior selector has no landing header. A marker at the
     * zero-filled header's apparent position must not enable recovery. */
    gs->captive_gm_cx = 0u;
    gs->party_x = gs->party_y = 0;
    gs->levels[0].cells[0][0].captive_code = 0x2Eu;
    gs->levels[0].cells[0][0].gm_source_type = 0x13u;
    assert(!game_state_captive_near_landing(gs));
    free(gs);
}

static void test_captive_landing_uses_gm_marker(void) {
    GameState *gs = calloc(1, sizeof(*gs));
    assert(gs);
    game_state_init(gs, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(gs, 1, 0, 0, 2, 0));
    assert(gs->party_x == 23 && gs->party_y == 18 && gs->party_dir == DIR_SOUTH);
    assert(gs->levels[0].cells[18][23].type == CELL_FLOOR);
    assert(gs->levels[0].cells[18][23].flags & 0x80u);
    /* LAND can place the party on the marker. Ordinary movement cannot
     * re-enter its raw 0x2E cell, as in CAPPO's step classifier. */
    static const int dx[4] = {0, 1, 0, -1};
    static const int dy[4] = {-1, 0, 1, 0};
    bool left = false;
    for (unsigned dir = 0; dir < 4u && !left; ++dir) {
        if (game_state_move_party(gs, dx[dir], dy[dir])) {
            assert(!game_state_move_party(gs, -dx[dir], -dy[dir]));
            left = true;
        }
    }
    assert(left);
    /* An occupied or unproven lookalike must still be blocked. */
    MapCell *landing = &gs->levels[0].cells[18][23];
    uint8_t original_code = landing->captive_code;
    landing->captive_code = (uint8_t)(original_code | 0x80u);
    assert(!game_state_can_move_party(gs, 23 - gs->party_x, 18 - gs->party_y));
    assert(game_state_new_captive_mission_at_landing(gs, 1, 2, 42, 2, 0));
    assert(gs->party_x == 25 && gs->party_y == 0 && gs->party_dir == DIR_SOUTH);
    assert(gs->levels[0].cells[0][25].type == CELL_FLOOR);
    assert(gs->levels[0].cells[0][25].flags & 0x80u);
    CreatureList entities;
    combat_init(&entities);
    assert(combat_import_captive_gm_entities(gs, &entities));
    assert(entities.num_creatures == 16);
    free(gs);
}

static void test_optional_local_cappo_handoff(void) {
    const char *path = getenv("OPEN_CAPTIVE_TEST_HANDOFF_DUMP");
    const char *segment = getenv("OPEN_CAPTIVE_TEST_HANDOFF_DS");
    if (!path || !segment) return;
    char *end = NULL;
    unsigned long ds = strtoul(segment, &end, 16);
    assert(end && !*end && ds <= UINT16_MAX);
    FILE *f = fopen(path, "rb");
    uint8_t *memory = malloc(0x100000u);
    GameState *gs = calloc(1, sizeof(*gs));
    assert(f && memory && gs);
    assert(fread(memory, 1, 0x100000u, f) == 0x100000u);
    assert(fgetc(f) == EOF && fclose(f) == 0);
    test_game_state_init_with_droids(gs, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_dos_handoff_at(gs, memory, 0x100000u,
                                                (uint16_t)ds));
    unsigned panels = 0u;
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x) {
            MapCell *cell = &gs->levels[0].cells[y][x];
            if (!cell->captive_iris_index || !captive_iris_is_locked(cell->type))
                continue;
            unsigned index = cell->captive_iris_index - 1u;
            uint16_t record = (uint16_t)(((index & 15u) << 12u) | (index >> 4u));
            uint8_t sequence[4];
            assert(captive_iris_sequence_from_record(record, sequence));
            cell->type = CELL_IRIS_LOCKED_0;
            for (unsigned i = 0; i < 4; ++i)
                assert(captive_iris_press(cell, sequence[i]));
            assert(captive_iris_is_open(cell->type));
            ++panels;
        }
    assert(panels > 0u);
    free(gs);
    free(memory);
}

static void test_captive_known_leg_damage(void) {
    Droid droid = {0};
    assert(game_state_captive_known_leg_damage(NULL) == 0u);
    assert(game_state_captive_known_leg_damage(&droid) == 0u);
    /* Empty slots have no health value, even if an old save has stale HP. */
    droid.body_part_hp[4] = 12u;
    assert(game_state_captive_known_leg_damage(&droid) == 0u);
    droid.body_parts[4] = droid.body_parts[5] = 1u;
    droid.body_part_hp[4] = 127u;
    droid.body_part_hp[5] = 128u;
    assert(game_state_captive_known_leg_damage(&droid) == 1u);
    droid.body_part_hp[5] = 0u;
    assert(game_state_captive_known_leg_damage(&droid) == 2u);
}

static void test_power_recovery_target(void) {
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    gs.captive_runtime_active = 1u;
    for (unsigned i = 0; i < 4; ++i) gs.captive_party_order[i] = (uint8_t)i;
    gs.droids[0].hp_max = gs.droids[0].hp = 10;
    gs.droids[0].energy_max = 100;
    gs.droids[0].items[1] = 8u;
    gs.droids[2].hp_max = gs.droids[2].hp = 10;
    gs.droids[2].energy_max = 80;
    gs.droids[2].items[7] = 8u;
    gs.captive_party_order[0] = 2;
    gs.captive_party_order[2] = 0;
    ItemDatabase db;
    item_db_init(&db);
    int record = -1, slot = -1;
    assert(game_state_captive_power_recovery_target(&gs, &db, &record, &slot));
    assert(record == 2 && slot == 7);
    gs.droids[2].hp = 0;
    assert(game_state_captive_power_recovery_target(&gs, &db, &record, &slot));
    assert(record == 0 && slot == 1);
    gs.droids[0].items[1] = 0u;
    gs.droids[0].captive_components[5][1] = 26u;
    assert(!game_state_captive_power_recovery_target(&gs, &db, &record, &slot));
    gs.droids[0].captive_components_valid = true;
    assert(game_state_captive_power_recovery_target(&gs, &db, &record, &slot));
    assert(record == 0 && slot == 5);
    gs.droids[0].captive_components[5][1] = 0u;
    gs.droids[0].captive_carried_extra[22][1] = 26u;
    assert(game_state_captive_power_recovery_target(&gs, &db, &record, &slot));
    assert(record == 0 && slot == 32);
    gs.droids[0].energy = 1;
    assert(!game_state_captive_power_recovery_target(&gs, &db, &record, &slot));
    gs.droids[0].energy = 0;
    gs.droids[0].energy_max = 0;
    assert(!game_state_captive_power_recovery_target(&gs, &db, &record, &slot));
}

static bool test_passage_position_check(const GameState *gs, uint16_t position, void *context) {
    return gs && context && position == *(const uint16_t *)context;
}

static void test_map_route_link_landing(void) {
    GameState *gs = calloc(1, sizeof(*gs));
    assert(gs);
    test_game_state_init_with_droids(gs, GAME_CAPTIVE, 1);
    gs->num_levels = 1;
    gs->current_level = 0;
    gs->captive_runtime_active = 1u;
    gs->party_x = 1;
    gs->party_y = 1;
    gs->droids[0].chip_installed = true;
    gs->droids[0].energy = gs->droids[0].energy_max = 10;
    memset(gs->captive_runtime.links, 0xff, sizeof(gs->captive_runtime.links));
    const uint8_t link[] = {2u, 1u, 5u, 1u, 0u, 0u};
    memcpy(gs->captive_runtime.links, link, sizeof(link));
    static const int cells[] = {1, 2, 5, 6};
    bool visible[MAP_WIDTH * MAP_HEIGHT] = {false};
    bool route[MAP_HEIGHT][MAP_WIDTH];
    for (unsigned i = 0u; i < sizeof(cells) / sizeof(cells[0]); ++i) {
        MapCell *cell = &gs->levels[0].cells[1][cells[i]];
        cell->type = CELL_FLOOR;
        cell->captive_code = 0x20u;
        cell->gm_source_type = 0u;
        cell->flags = 0u;
        visible[MAP_WIDTH + cells[i]] = true;
    }
    gs->levels[0].cells[1][2].captive_code = 0x36u;
    /* The link clears this initially impassable edge on arrival. */
    gs->levels[0].cells[1][5].type = CELL_WALL;
    gs->levels[0].cells[1][5].captive_code = 0x3au;
    int first = -1;
    assert(captive_map_waypoint_route(gs, visible, 6, 1, route, &first));
    assert(first == DIR_EAST && route[1][2] && route[1][5] && route[1][6]);
    unsigned steps = 99u;
    assert(captive_map_waypoint_route_length(gs, visible, 6, 1, route, &first, &steps));
    assert(steps == 2u && first == DIR_EAST);
    assert(captive_map_waypoint_route_length(gs, visible, 1, 1, route, &first, &steps));
    assert(steps == 0u && first == -1);

    /* A native link clears the arrival marker even if an actor record remains.
     * The guide must follow the same transition as the live movement handler. */
    bool occupied[MAP_WIDTH * MAP_HEIGHT] = {false};
    occupied[MAP_WIDTH + 5] = true;
    gs->levels[0].cells[1][5].flags |= 0x80u;
    assert(captive_map_waypoint_route_avoiding(gs, visible, occupied, 6, 1, route, &first));
    assert(first == DIR_EAST && route[1][5] && route[1][6]);
    GameState *linked = malloc(sizeof(*linked));
    assert(linked);
    *linked = *gs;
    assert(game_state_move_party(linked, 1, 0));
    assert(linked->party_x == 5 && linked->party_y == 1);
    assert(linked->levels[0].cells[1][5].flags & 0x80u);
    free(linked);
    gs->levels[0].cells[1][5].flags &= (uint8_t)~0x80u;
    /* A marked entrance still blocks the step before the link runs. */
    gs->levels[0].cells[1][2].flags |= 0x80u;
    assert(!captive_map_waypoint_route_avoiding(gs, visible, occupied, 6, 1, route, &first));
    gs->levels[0].cells[1][2].flags &= (uint8_t)~0x80u;
    occupied[MAP_WIDTH + 5] = false;
    assert(captive_map_waypoint_route_avoiding(gs, visible, occupied, 6, 1, route, &first));
    assert(first == DIR_EAST);

    /* An occupied ordinary corridor should cause a detour when one exists. */
    for (int y = 2; y <= 3; ++y) {
        for (int x = 1; x <= 3; ++x) {
            MapCell *cell = &gs->levels[0].cells[y][x];
            cell->type = CELL_FLOOR;
            cell->captive_code = 0x20u;
            cell->gm_source_type = UINT16_MAX;
            cell->flags = 0u;
            visible[y * MAP_WIDTH + x] = true;
        }
    }
    occupied[MAP_WIDTH + 2] = true;
    /* Use the ordinary floor beyond the former link entrance. */
    gs->levels[0].cells[1][2].captive_code = 0x20u;
    gs->levels[0].cells[1][3] = gs->levels[0].cells[2][3];
    visible[MAP_WIDTH + 3] = true;
    assert(captive_map_waypoint_route_avoiding(gs, visible, occupied, 3, 1, route, &first));
    assert(first == DIR_SOUTH && !route[1][2] && route[2][1]);
    occupied[MAP_WIDTH + 3] = true;
    assert(!captive_map_waypoint_route_avoiding(gs, visible, occupied, 3, 1, route, &first));
    int ax = -1, ay = -1;
    assert(captive_map_waypoint_approach_avoiding(gs, visible, occupied, 3, 1,
        route, &first, &ax, &ay));
    assert(first == DIR_SOUTH && ax == 3 && ay == 2 && !route[1][3]);
    gs->levels[0].cells[1][2].captive_code = 0x36u;

    /* A clicked entrance is a valid destination even though stepping onto
     * it immediately transports the party elsewhere. No hidden exit is shown. */
    visible[MAP_WIDTH + 5] = false;
    assert(captive_map_waypoint_route(gs, visible, 2, 1, route, &first));
    assert(first == DIR_EAST && route[1][2] && !route[1][5]);
    assert(gs->party_x == 1 && gs->party_y == 1);
    gs->party_x = 0;
    gs->levels[0].cells[1][0] = gs->levels[0].cells[1][1];
    visible[MAP_WIDTH] = true;
    assert(captive_map_waypoint_route(gs, visible, 2, 1, route, &first));
    assert(first == DIR_EAST && route[1][1] && route[1][2] && !route[1][5]);
    visible[MAP_WIDTH + 2] = false;
    assert(!captive_map_waypoint_route(gs, visible, 2, 1, route, &first));
    visible[MAP_WIDTH + 2] = true;
    gs->party_x = 1;
    visible[MAP_WIDTH + 5] = true;
    assert(gs->levels[0].cells[1][5].captive_code == 0x3au);
    assert(game_state_move_party(gs, 1, 0));
    assert(gs->party_x == 5 && gs->party_y == 1);
    assert(game_state_move_party(gs, 1, 0));
    assert(gs->party_x == 6 && gs->party_y == 1);
    /* A link may return to the cell from which it was entered. It still
     * consumes the link and changes the landing cell. */
    assert(game_state_relocate_party(gs, 1, 1));
    gs->levels[0].cells[1][2].captive_code = 0x36u;
    gs->captive_runtime.links[0] = 2u;
    gs->captive_runtime.links[1] = 1u;
    gs->captive_runtime.links[2] = 1u;
    gs->captive_runtime.links[3] = 1u;
    assert(game_state_move_party(gs, 1, 0));
    assert(gs->party_x == 1 && gs->party_y == 1);
    assert(gs->captive_runtime.links[0] == 0xffu);
    assert(gs->levels[0].cells[1][1].captive_code == 0u);
    /* A link can land beyond its own entrance. The route back through
     * that entrance must use the consumed link, not teleport again. */
    memset(visible, 0, sizeof(visible));
    const int corridor[][2] = {{1,1}, {2,1}, {3,1}, {4,1}, {2,2}};
    for (unsigned i = 0u; i < sizeof(corridor) / sizeof(corridor[0]); ++i) {
        int x = corridor[i][0], y = corridor[i][1];
        MapCell *cell = &gs->levels[0].cells[y][x];
        cell->type = CELL_FLOOR;
        cell->captive_code = 0x20u;
        cell->gm_source_type = UINT16_MAX;
        cell->flags = 0u;
        visible[y * MAP_WIDTH + x] = true;
    }
    gs->levels[0].cells[1][2].captive_code = 0x36u;
    gs->captive_runtime.links[0] = 2u;
    gs->captive_runtime.links[1] = 1u;
    gs->captive_runtime.links[2] = 4u;
    gs->captive_runtime.links[3] = 1u;
    assert(captive_map_waypoint_route(gs, visible, 2, 2, route, &first));
    assert(first == DIR_EAST && route[1][2] && route[1][3] &&
           route[1][4] && route[2][2]);
    assert(gs->captive_runtime.links[0] == 2u &&
           gs->levels[0].cells[1][4].captive_code == 0x20u);
    /* A link can return to the start. The next visit to that position
     * has a different link state and must remain searchable. */
    gs->captive_runtime.links[2] = 1u;
    gs->levels[0].cells[1][1].flags |= 0x80u;
    assert(captive_map_waypoint_route(gs, visible, 2, 2, route, &first));
    assert(first == DIR_EAST && route[1][2] && route[2][2]);
    assert(gs->captive_runtime.links[0] == 2u &&
           (gs->levels[0].cells[1][1].flags & 0x80u));
    free(gs);
}

static void test_interaction_route_avoids_actors(void) {
    GameState *gs = calloc(1, sizeof(*gs));
    assert(gs);
    test_game_state_init_with_droids(gs, GAME_CAPTIVE, 1);
    gs->num_levels = 1;
    gs->current_level = 0;
    gs->captive_runtime_active = 1u;
    gs->captive_gm_cx = 0u;
    gs->party_x = gs->party_y = 1;
    gs->droids[0].chip_installed = true;
    gs->droids[0].energy = gs->droids[0].energy_max = 10;
    memset(gs->captive_runtime.links, 0xff, sizeof(gs->captive_runtime.links));
    bool visible[MAP_WIDTH * MAP_HEIGHT] = {false};
    bool occupied[MAP_WIDTH * MAP_HEIGHT] = {false};
    bool route[MAP_HEIGHT][MAP_WIDTH];
    for (int y = 1; y <= 2; ++y) {
        for (int x = 1; x <= 3; ++x) {
            MapCell *cell = &gs->levels[0].cells[y][x];
            cell->type = CELL_FLOOR;
            cell->captive_code = 0x20u;
            cell->gm_source_type = UINT16_MAX;
            visible[y * MAP_WIDTH + x] = true;
        }
    }
    visible[MAP_WIDTH + 4] = true;
    occupied[MAP_WIDTH + 2] = true;
    uint16_t accepted = 0x0104u;
    const uint8_t commands[] = {0x28u, 0x2cu, 0x2eu};
    for (unsigned i = 0; i < sizeof(commands); ++i) {
        gs->levels[0].cells[1][4].captive_code = commands[i];
        Direction facing;
        int direction = -1;
        assert(captive_map_waypoint_interaction_avoiding(gs, visible, occupied, 4, 1,
            commands[i], route, &facing, test_passage_position_check, &accepted, &direction));
        assert(direction == DIR_SOUTH && facing == DIR_EAST && !route[1][2] && !route[1][4]);
        occupied[2 * MAP_WIDTH + 1] = true;
        assert(!captive_map_waypoint_interaction_avoiding(gs, visible, occupied, 4, 1,
            commands[i], route, &facing, test_passage_position_check, &accepted, &direction));
        occupied[2 * MAP_WIDTH + 1] = false;
        int tx = -1, ty = -1;
        assert(captive_map_interaction_route_avoiding(gs, visible, occupied, commands[i],
            route, &tx, &ty, &facing, test_passage_position_check, &accepted, &direction));
        assert(tx == 4 && ty == 1 && direction == DIR_SOUTH && facing == DIR_EAST);
        accepted = 0u;
        assert(!captive_map_interaction_route_avoiding(gs, visible, occupied, commands[i],
            route, &tx, &ty, &facing, test_passage_position_check, &accepted, &direction));
        accepted = 0x0104u;
    }
    gs->captive_gm_cx = 2u;
    gs->captive_setup_x = 3;
    gs->captive_setup_y = 1;
    int tx = -1, ty = -1, direction = -1;
    assert(captive_map_guide_route_avoiding(gs, visible, occupied, CAPTIVE_GUIDE_DESTINATION,
        route, NULL, NULL, &direction));
    assert(direction == DIR_SOUTH && !route[1][2]);
    for (int mode = CAPTIVE_GUIDE_EXPLORATION; mode <= CAPTIVE_GUIDE_NEAREST_FRONTIER; ++mode) {
        assert(captive_map_guide_route_avoiding(gs, visible, occupied, (CaptiveMapGuide)mode,
            route, &tx, &ty, &direction));
        assert(!route[1][2] && direction >= 0);
    }
    gs->levels[0].cells[1][3].flags |= 0x80u;
    occupied[MAP_WIDTH + 3] = true;
    assert(captive_map_guide_route_avoiding(gs, visible, occupied, CAPTIVE_GUIDE_APPROACH,
        route, &tx, &ty, &direction));
    assert(direction == DIR_SOUTH && !route[1][2] && !route[1][3]);
    free(gs);
}

/* A bounded search must retain a frontier already reached before it runs
 * out of states on maps with many one-use links. */
static void test_captive_frontier_with_many_links(void) {
    GameState *gs = calloc(1, sizeof(*gs));
    assert(gs);
    test_game_state_init_with_droids(gs, GAME_CAPTIVE, 1);
    gs->num_levels = 1;
    gs->current_level = 0;
    gs->captive_runtime_active = 1;
    gs->captive_gm_cx = 2;
    gs->party_x = 1;
    gs->party_y = 6;
    gs->captive_setup_x = 20;
    gs->captive_setup_y = 6;
    gs->droids[0].chip_installed = true;
    gs->droids[0].energy = gs->droids[0].energy_max = 10;
    memset(gs->captive_runtime.links, 0xff, sizeof(gs->captive_runtime.links));
    memset(gs->captive_runtime.door_links, 0xff, sizeof(gs->captive_runtime.door_links));
    bool visible[MAP_WIDTH * MAP_HEIGHT] = {false};
    bool route[MAP_HEIGHT][MAP_WIDTH];
    for (int y = 1; y <= 11; ++y)
        for (int x = 1; x <= 11; ++x) {
            visible[y * MAP_WIDTH + x] = true;
            gs->levels[0].cells[y][x] = (MapCell){.type = CELL_FLOOR,
                .captive_code = 0x20u, .gm_source_type = UINT16_MAX};
        }
    for (unsigned i = 0; i < 10; ++i) {
        int x = 2 + (int)(i % 5) * 2, y = 3 + (int)(i / 5) * 5;
        uint8_t *link = gs->captive_runtime.links + i * 6;
        link[0] = link[2] = (uint8_t)x;
        link[1] = link[3] = (uint8_t)y;
        gs->levels[0].cells[y][x].captive_code = 0x36u;
    }
    int x, y;
    assert(captive_map_exploration_route(gs, visible, route, &x, &y));
    assert(x == 11 && y == 6 && route[6][11]);
    /* The closest geometric frontier is now a wall. The search must
     * continue and retain a reachable alternative at the state limit. */
    gs->levels[0].cells[6][11].type = CELL_WALL;
    assert(captive_map_exploration_route(gs, visible, route, &x, &y));
    assert(x == 11 && (y == 5 || y == 7) && route[y][x]);
    free(gs);
}

static void test_captive_route_many_plain_doors(void) {
    GameState *gs = calloc(1, sizeof(*gs));
    assert(gs);
    test_game_state_init_with_droids(gs, GAME_CAPTIVE, 1);
    gs->num_levels = 1;
    gs->current_level = 0;
    gs->captive_runtime_active = 1;
    gs->captive_gm_cx = 2;
    gs->party_x = gs->party_y = 1;
    gs->droids[0].chip_installed = true;
    gs->droids[0].energy = gs->droids[0].energy_max = 10;
    memset(gs->captive_runtime.door_links, 0xff, sizeof(gs->captive_runtime.door_links));
    memset(gs->captive_runtime.links, 0xff, sizeof(gs->captive_runtime.links));
    bool visible[MAP_WIDTH * MAP_HEIGHT] = {false};
    bool route[MAP_HEIGHT][MAP_WIDTH];
    for (int y = 1; y <= 24; ++y) {
        for (int x = 1; x <= 24; ++x) {
            bool door = (x % 2 == 0 && y % 2 == 0);
            gs->levels[0].cells[y][x] = (MapCell){
                .type = door ? CELL_DOOR : CELL_FLOOR,
                .captive_code = door ? 0x13u : 0x20u,
                .gm_source_type = door ? 0x22u : UINT16_MAX};
            visible[y * MAP_WIDTH + x] = true;
        }
    }
    visible[12 * MAP_WIDTH + 25] = true;
    gs->levels[0].cells[12][25].type = CELL_WALL;
    gs->levels[0].cells[12][25].captive_code = 0u;
    int direction = -1;
    assert(!captive_map_waypoint_route(gs, visible, 25, 12, route, &direction));
    assert(direction == -1);
    assert(captive_map_waypoint_route(gs, visible, 24, 24, route, &direction));
    free(gs);
}

static void test_captive_route_retrace_open_door(void) {
    GameState *gs = calloc(1, sizeof(*gs));
    assert(gs);
    test_game_state_init_with_droids(gs, GAME_CAPTIVE, 1);
    gs->num_levels = 1;
    gs->current_level = 0;
    gs->captive_runtime_active = 1;
    gs->captive_gm_cx = 2;
    gs->party_x = 2;
    gs->party_y = 2;
    gs->droids[0].chip_installed = true;
    gs->droids[0].energy = gs->droids[0].energy_max = 10;
    memset(gs->captive_runtime.door_links, 0xff, sizeof(gs->captive_runtime.door_links));
    uint8_t *link = gs->captive_runtime.door_links;
    link[0] = 5; link[1] = 2; link[2] = 1; link[3] = 2;
    bool visible[MAP_WIDTH * MAP_HEIGHT] = {false};
    bool route[MAP_HEIGHT][MAP_WIDTH];
    for (int x = 1; x <= 5; ++x) {
        MapCell *cell = &gs->levels[0].cells[2][x];
        *cell = (MapCell){.type = CELL_FLOOR, .captive_code = 0x20u,
                          .gm_source_type = UINT16_MAX};
        visible[2 * MAP_WIDTH + x] = true;
    }
    gs->levels[0].cells[2][1].type = CELL_WALL;
    gs->levels[0].cells[2][1].captive_code = 0u;
    for (int x = 3; x <= 5; x += 2) {
        MapCell *door = &gs->levels[0].cells[2][x];
        door->type = CELL_DOOR;
        door->captive_code = 0x13u;
        door->gm_source_type = 0x22u;
    }
    int direction = -1;
    unsigned steps = 0;
    assert(captive_map_waypoint_route_length(gs, visible, 1, 2, route, &direction, &steps));
    assert(direction == DIR_EAST && steps == 7u);
    assert(gs->levels[0].cells[2][3].type == CELL_DOOR &&
           gs->levels[0].cells[2][1].type == CELL_WALL && link[0] == 5u);
    gs->party_dir = DIR_EAST;
    assert(game_state_captive_open_door(gs));
    assert(game_state_move_party(gs, 1, 0));
    assert(game_state_move_party(gs, 1, 0));
    assert(game_state_captive_open_door(gs));
    assert(game_state_move_party(gs, 1, 0));
    assert(game_state_move_party(gs, -1, 0));
    assert(game_state_move_party(gs, -1, 0));
    assert(game_state_move_party(gs, -1, 0));
    assert(game_state_move_party(gs, -1, 0));
    assert(gs->party_x == 1);
    free(gs);
}

static void test_captive_map_route(void) {
    GameState *gs = calloc(1, sizeof(*gs));
    assert(gs);
    test_game_state_init_with_droids(gs, GAME_CAPTIVE, 1);
    gs->num_levels = 1;
    gs->current_level = 0;
    gs->captive_runtime_active = 1;
    gs->captive_gm_cx = 2;
    gs->party_x = 2;
    gs->party_y = 2;
    gs->captive_setup_x = 4;
    gs->captive_setup_y = 2;
    for (int x = 2; x <= 4; ++x) {
        MapCell *cell = &gs->levels[0].cells[2][x];
        cell->type = CELL_FLOOR;
        cell->captive_code = 0x20;
        cell->gm_source_type = UINT16_MAX;
    }
    gs->droids[0].chip_installed = true;
    gs->droids[0].energy = gs->droids[0].energy_max = 10;
    bool visible[MAP_WIDTH * MAP_HEIGHT] = {false};
    bool route[MAP_HEIGHT][MAP_WIDTH];
    for (int x = 2; x <= 4; ++x) visible[2 * MAP_WIDTH + x] = true;
    assert(captive_map_route(gs, visible, route));
    assert(!route[2][2] && route[2][3] && route[2][4]);
    int first_direction;
    assert(captive_map_route_step(gs, visible, route, &first_direction));
    assert(first_direction == DIR_EAST);
    assert(captive_map_step(gs, DIR_EAST) == CAPTIVE_MAP_STEP_WALK);
    assert(captive_map_step(gs, -1) == CAPTIVE_MAP_STEP_BLOCKED);
    assert(captive_map_step(NULL, DIR_EAST) == CAPTIVE_MAP_STEP_BLOCKED);
    assert(captive_map_waypoint_route(gs, visible, 4, 2, route, &first_direction));
    assert(first_direction == DIR_EAST && route[2][3] && route[2][4]);
    assert(captive_map_waypoint_route(gs, visible, 2, 2, route, &first_direction));
    assert(first_direction == -1 && !route[2][3]);
    int ax, ay;
    MapCell *occupied = &gs->levels[0].cells[2][4];
    occupied->flags |= 0x80u;
    assert(!captive_map_waypoint_route(gs, visible, 4, 2, route, &first_direction));
    assert(captive_map_waypoint_approach_route(gs, visible, 4, 2, route,
                                              &first_direction, &ax, &ay));
    assert(ax == 3 && ay == 2 && first_direction == DIR_EAST &&
           route[2][3] && !route[2][4] && (occupied->flags & 0x80u));
    gs->party_x = 3;
    assert(captive_map_waypoint_approach_route(gs, NULL, 4, 2, route,
                                              &first_direction, &ax, &ay));
    assert(ax == 3 && ay == 2 && first_direction == -1 && !route[2][4]);
    gs->party_x = 2;
    visible[2 * MAP_WIDTH + 4] = false;
    assert(!captive_map_waypoint_approach_route(gs, visible, 4, 2, route,
                                               &first_direction, &ax, &ay));
    occupied->flags &= (uint8_t)~0x80u;
    visible[2 * MAP_WIDTH + 4] = false;
    assert(!captive_map_waypoint_route(gs, visible, 4, 2, route, &first_direction));
    visible[2 * MAP_WIDTH + 4] = true;
    assert(!captive_map_waypoint_route(gs, visible, -1, 2, route, &first_direction));
    assert(!captive_map_waypoint_route(gs, visible, MAP_WIDTH, 2, route, &first_direction));
    int mx = -1, my = -1;
    /* At 320x200 the rendered map occupies [32,288) x [36,164). */
    assert(dungeon_map_cell_at(320, 200, 32, 36, &mx, &my) && mx == 0 && my == 0);
    assert(dungeon_map_cell_at(320, 200, 287, 163, &mx, &my) &&
           mx == MAP_WIDTH - 1 && my == MAP_HEIGHT - 1);
    assert(!dungeon_map_cell_at(320, 200, 31, 36, &mx, &my));
    assert(!dungeon_map_cell_at(320, 200, 288, 164, &mx, &my));
    assert(!dungeon_map_cell_at(10, 10, 0, 0, &mx, &my));
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x)
            assert(dungeon_map_cell_at(320, 200, 32 + x * 4 + 3, 36 + y * 4 + 3,
                                       &mx, &my) && mx == x && my == y);
    gs->party_x = 4;
    assert(captive_map_route_step(gs, visible, route, &first_direction));
    assert(first_direction == -1);
    gs->party_x = 2;
    gs->levels[0].cells[2][3].captive_code = 0x36u;
    gs->captive_runtime.links[0] = 3u;
    gs->captive_runtime.links[1] = 2u;
    gs->captive_runtime.links[2] = 4u;
    gs->captive_runtime.links[3] = 2u;
    assert(captive_map_route_step(gs, visible, route, &first_direction));
    assert(first_direction == DIR_EAST && route[2][3] && route[2][4]);
    /* A known link into an unseen area is an exploration frontier. Only the
     * entrance is marked, and planning must not consume the live link. */
    visible[2 * MAP_WIDTH + 4] = false;
    int link_frontier_x, link_frontier_y;
    assert(captive_map_nearest_frontier_step(gs, visible, route,
        &link_frontier_x, &link_frontier_y, &first_direction));
    assert(first_direction == DIR_EAST && link_frontier_x == 3 && link_frontier_y == 2);
    assert(route[2][3] && !route[2][4] && gs->captive_runtime.links[0] == 3u);
    assert(captive_map_exploration_route_step(gs, visible, route,
        &link_frontier_x, &link_frontier_y, &first_direction));
    assert(first_direction == DIR_EAST && link_frontier_x == 3 && !route[2][4]);
    visible[2 * MAP_WIDTH + 4] = true;
    /* A setup target is reached only when the party actually stands there.
     * The first step through the link lands at (4,2), consuming the link.
     * Reaching (3,2) then requires stepping back onto the entrance. */
    gs->captive_gm_cx = 2u;
    gs->captive_setup_x = 3;
    gs->captive_setup_y = 2;
    assert(captive_map_guide_route_avoiding(gs, visible, NULL,
        CAPTIVE_GUIDE_DESTINATION, route, NULL, NULL, &first_direction));
    assert(first_direction == DIR_EAST && route[2][3] && route[2][4]);
    gs->captive_setup_x = 4;
    gs->levels[0].cells[2][3].captive_code = 0x20u;
    memset(gs->captive_runtime.links, 0, sizeof(gs->captive_runtime.links));
    /* A solvable iris belongs in the planned route without opening it in
       the live map or advancing its passage records. */
    MapCell *iris = &gs->levels[0].cells[2][3];
    iris->type = CELL_IRIS_LOCKED_0;
    iris->captive_code = 0x4cu;
    iris->captive_iris_index = 1u;
    captive_step_records_init(&gs->captive_step_records);
    MapCell saved_iris = *iris;
    CaptiveStepRecords saved_records = gs->captive_step_records;
    assert(!game_state_can_move_party(gs, 1, 0));
    assert(captive_iris_can_open_for_step(gs, 1, 0));
    assert(captive_map_step(gs, DIR_EAST) == CAPTIVE_MAP_STEP_IRIS);
    assert(captive_map_route_step(gs, visible, route, &first_direction));
    assert(first_direction == DIR_EAST && route[2][3] && route[2][4]);
    assert(memcmp(iris, &saved_iris, sizeof(*iris)) == 0);
    assert(memcmp(&gs->captive_step_records, &saved_records, sizeof(saved_records)) == 0);
    iris->captive_iris_index = 0u;
    assert(captive_map_step(gs, DIR_EAST) == CAPTIVE_MAP_STEP_BLOCKED);
    assert(!captive_map_route(gs, visible, route));
    iris->type = CELL_DOOR;
    iris->gm_source_type = 0x22u;
    iris->captive_code = 0x93u;
    assert(captive_map_step(gs, DIR_EAST) == CAPTIVE_MAP_STEP_DOOR);
    iris->flags |= 0x80u;
    assert(captive_map_step(gs, DIR_EAST) == CAPTIVE_MAP_STEP_BLOCKED);
    iris->flags &= (uint8_t)~0x80u;
    iris->type = CELL_FLOOR;
    iris->captive_code = 0x20u;
    iris->captive_iris_index = 0u;
    /* A door may clear a separate blocked cell. The guide must see that
       change on this branch without opening the real door. */
    iris->type = CELL_DOOR;
    iris->gm_source_type = 0x22u;
    iris->captive_code = 0x13u;
    MapCell *remote = &gs->levels[0].cells[2][4];
    remote->type = CELL_WALL;
    remote->captive_code = 0u;
    uint8_t saved_door_links[sizeof(gs->captive_runtime.door_links)];
    memcpy(saved_door_links, gs->captive_runtime.door_links, sizeof(saved_door_links));
    memset(gs->captive_runtime.door_links, 0xff, sizeof(saved_door_links));
    uint8_t *door_link = gs->captive_runtime.door_links;
    door_link[0] = 3u; door_link[1] = 2u; door_link[2] = 4u; door_link[3] = 2u;
    assert(captive_map_waypoint_route(gs, visible, 4, 2, route, &first_direction));
    assert(first_direction == DIR_EAST && route[2][3] && route[2][4]);
    assert(iris->type == CELL_DOOR && remote->type == CELL_WALL && door_link[0] == 3u);
    gs->party_dir = DIR_EAST;
    assert(game_state_captive_open_door(gs));
    assert(remote->type == CELL_FLOOR && door_link[0] == 0xffu);
    *iris = (MapCell){.type = CELL_FLOOR, .captive_code = 0x20u, .gm_source_type = UINT16_MAX};
    *remote = (MapCell){.type = CELL_FLOOR, .captive_code = 0x20u, .gm_source_type = UINT16_MAX};
    memcpy(gs->captive_runtime.door_links, saved_door_links, sizeof(saved_door_links));
    visible[2 * MAP_WIDTH + 3] = false;
    assert(!captive_map_route(gs, visible, route));
    assert(!route[2][3] && !route[2][4]);
    visible[2 * MAP_WIDTH + 3] = true;
    int approach_x, approach_y;
    gs->levels[0].cells[2][4].flags |= 0x80u;
    assert(!captive_map_route(gs, visible, route));
    assert(captive_map_approach_route(gs, visible, route, &approach_x, &approach_y));
    assert(approach_x == 3 && approach_y == 2 && route[2][3] && !route[2][4]);
    int approach_direction = -1;
    assert(captive_map_approach_route_step(gs, visible, route, &approach_x, &approach_y, &approach_direction));
    assert(approach_direction == DIR_EAST && approach_x == 3 && approach_y == 2);
    gs->party_x = 3;
    assert(captive_map_approach_route(gs, visible, route, &approach_x, &approach_y));
    assert(approach_x == 3 && approach_y == 2 && !route[2][3]);
    gs->party_x = 2;
    gs->levels[0].cells[2][4].type = CELL_WALL;
    gs->levels[0].cells[2][4].captive_code = 0;
    assert(!captive_map_approach_route(gs, visible, route, &approach_x, &approach_y));
    gs->levels[0].cells[2][4].type = CELL_FLOOR;
    gs->levels[0].cells[2][4].captive_code = 0x20;
    visible[2 * MAP_WIDTH + 3] = false;
    assert(!captive_map_approach_route(gs, visible, route, &approach_x, &approach_y));
    visible[2 * MAP_WIDTH + 3] = true;
    visible[2 * MAP_WIDTH + 4] = false;
    assert(!captive_map_approach_route(gs, visible, route, &approach_x, &approach_y));
    visible[2 * MAP_WIDTH + 4] = true;
    gs->levels[0].cells[2][4].flags &= (uint8_t)~0x80u;
    assert(!captive_map_approach_route(gs, visible, route, &approach_x, &approach_y));
    gs->captive_setup_x = 6;
    visible[2 * MAP_WIDTH + 4] = false;
    int frontier_x, frontier_y;
    assert(captive_map_exploration_route(gs, visible, route, &frontier_x, &frontier_y));
    assert(frontier_x == 3 && frontier_y == 2 && route[2][3] && !route[2][4]);
    assert(captive_map_nearest_frontier(gs, visible, route, &frontier_x, &frontier_y));
    assert(frontier_x == 3 && frontier_y == 2 && route[2][3] && !route[2][4]);
    int guide_direction = -1;
    assert(captive_map_exploration_route_step(gs, visible, route, &frontier_x, &frontier_y, &guide_direction));
    assert(guide_direction == DIR_EAST && frontier_x == 3 && frontier_y == 2);
    int frontier_direction = -1;
    assert(captive_map_nearest_frontier_step(gs, visible, route, &frontier_x, &frontier_y,
                                            &frontier_direction));
    assert(frontier_x == 3 && frontier_y == 2 && frontier_direction == DIR_EAST);
    assert(!captive_map_nearest_frontier_step(gs, NULL, route, &frontier_x, &frontier_y,
                                             &frontier_direction));
    assert(frontier_direction == -1);
    /* Changing unseen terrain must not change the advice. */
    gs->levels[0].cells[2][4].type = CELL_WALL;
    assert(captive_map_exploration_route(gs, visible, route, &frontier_x, &frontier_y));
    assert(frontier_x == 3 && frontier_y == 2 && route[2][3]);
    gs->levels[0].cells[2][4].type = CELL_FLOOR;
    /* A 60h cell suppresses reveal, even if an adjacent cell is unknown. */
    visible[2 * MAP_WIDTH + 1] = true;
    visible[1 * MAP_WIDTH + 2] = visible[3 * MAP_WIDTH + 2] = true;
    visible[1 * MAP_WIDTH + 3] = visible[3 * MAP_WIDTH + 3] = true;
    gs->levels[0].cells[2][3].captive_code = 0x60u;
    assert(!captive_map_exploration_route(gs, visible, route, &frontier_x, &frontier_y));
    assert(frontier_x == -1 && frontier_y == -1);
    assert(!captive_map_nearest_frontier(gs, visible, route, &frontier_x, &frontier_y));
    assert(frontier_x == -1 && frontier_y == -1);
    assert(!captive_map_nearest_frontier(gs, NULL, route, &frontier_x, &frontier_y));
    gs->levels[0].cells[2][3].captive_code = 0x20u;
    gs->party_x = 3;
    assert(!captive_map_exploration_route(gs, visible, route, &frontier_x, &frontier_y));
    gs->party_x = 2;
    gs->captive_setup_x = 4;
    visible[2 * MAP_WIDTH + 4] = true;
    gs->levels[0].cells[2][3].type = CELL_WALL;
    gs->levels[0].cells[2][3].captive_code = 0;
    assert(!captive_map_route(gs, visible, route));
    gs->captive_gm_cx = 0;
    gs->captive_route_index = 1;
    gs->captive_return_target = 4;
    assert(!captive_map_route(gs, visible, route));
    gs->levels[0].cells[2][3].type = CELL_FLOOR;
    gs->levels[0].cells[2][3].captive_code = 0x20;
    gs->levels[0].cells[3][4].captive_code = 0x28;
    visible[3 * MAP_WIDTH + 4] = true;
    int tx, ty;
    Direction facing;
    assert(captive_map_passage_route(gs, visible, route, &tx, &ty, &facing, NULL, NULL, &first_direction));
    assert(tx == 4 && ty == 3 && facing == DIR_SOUTH && first_direction == DIR_EAST);
    assert(route[2][3] && route[2][4] && !route[3][4]);
    uint16_t accepted = (uint16_t)((3 << 8) | 4);
    assert(captive_map_passage_route(gs, visible, route, &tx, &ty, &facing,
                                     test_passage_position_check, &accepted, &first_direction));
    accepted = 0;
    assert(!captive_map_passage_route(gs, visible, route, &tx, &ty, &facing,
                                      test_passage_position_check, &accepted, &first_direction));
    visible[3 * MAP_WIDTH + 4] = false;
    assert(!captive_map_passage_route(gs, visible, route, &tx, &ty, &facing, NULL, NULL, &first_direction));
    visible[3 * MAP_WIDTH + 4] = true;
    gs->captive_runtime.return_clock.phase = 1;
    assert(captive_map_passage_route(gs, visible, route, &tx, &ty, &facing, NULL, NULL, &first_direction));
    gs->captive_runtime.return_clock.phase = 4;
    gs->party_x = 4;
    assert(captive_map_passage_route(gs, visible, route, &tx, &ty, &facing, NULL, NULL, &first_direction));
    assert(tx == 4 && ty == 3 && facing == DIR_SOUTH && !route[2][4] && first_direction == -1);
    /* Probe computers are approached from a neighboring cell and must
       pass the generated-record check. Hidden or used records stay hidden. */
    gs->captive_runtime.return_clock.phase = 0u;
    gs->levels[0].cells[3][4].captive_code = 0x2eu;
    accepted = 0x0304u;
    assert(captive_map_probe_route(gs, visible, route, &tx, &ty, &facing,
                                    test_passage_position_check, &accepted, &first_direction));
    assert(tx == 4 && ty == 3 && facing == DIR_SOUTH && !route[3][4]);
    assert(first_direction == -1);
    gs->party_x = 2;
    assert(captive_map_probe_route(gs, visible, route, &tx, &ty, &facing,
                                    test_passage_position_check, &accepted, &first_direction));
    assert(first_direction == DIR_EAST);
    accepted = 0u;
    assert(!captive_map_probe_route(gs, visible, route, &tx, &ty, &facing,
                                     test_passage_position_check, &accepted, &first_direction));
    accepted = 0x0304u;
    visible[3 * MAP_WIDTH + 4] = false;
    assert(!captive_map_probe_route(gs, visible, route, &tx, &ty, &facing,
                                     test_passage_position_check, &accepted, &first_direction));
    /* A null visibility mask is used by the reveal-map setting. */
    assert(captive_map_probe_route(gs, NULL, route, &tx, &ty, &facing,
                                    test_passage_position_check, &accepted, &first_direction));
    /* A selected computer must never silently guide to another valid one. */
    gs->levels[0].cells[1][3].captive_code = 0x2eu;
    visible[1 * MAP_WIDTH + 3] = true;
    visible[3 * MAP_WIDTH + 4] = true;
    assert(captive_map_waypoint_probe_route(gs, visible, 4, 3, route, &facing,
        test_passage_position_check, &accepted, &first_direction));
    assert(facing == DIR_SOUTH && first_direction == DIR_EAST && !route[3][4]);
    assert(!captive_map_waypoint_probe_route(gs, visible, 3, 1, route, &facing,
        test_passage_position_check, &accepted, &first_direction));
    accepted = 0x0103u;
    assert(captive_map_waypoint_probe_route(gs, visible, 3, 1, route, &facing,
        test_passage_position_check, &accepted, &first_direction));
    assert(facing == DIR_NORTH && first_direction == DIR_EAST && !route[1][3]);
    visible[1 * MAP_WIDTH + 3] = false;
    assert(!captive_map_waypoint_probe_route(gs, visible, 3, 1, route, &facing,
        test_passage_position_check, &accepted, &first_direction));
    accepted = 0x0304u;
    gs->captive_runtime.return_clock.phase = 2u;
    visible[3 * MAP_WIDTH + 4] = true;
    assert(!captive_map_probe_route(gs, visible, route, &tx, &ty, &facing,
                                     test_passage_position_check, &accepted, &first_direction));
    free(gs);
}

int main(void) {
    test_captive_combat_scaled_damage();
    test_native_combat_runs_on_committed_ticks();
    test_native_component_damage();
    test_native_carried_disable_drop();
    test_native_component_floor_transfer();
    test_captive_party_defeat_uses_native_droid_state();
    test_captive_combat_random_is_dungeon_owned();
    test_captive_frontier_with_many_links();
    test_captive_route_many_plain_doors();
    test_captive_route_retrace_open_door();
    test_captive_map_route();
    test_interaction_route_avoids_actors();
    test_map_route_link_landing();
    test_captive_known_leg_damage();
    test_power_recovery_target();
    test_captive_combat_redirect_redraw();
    test_captive_combat_passage_redraw();
    test_native_weapon_group_hit();
    test_combat_uses_packed_catalogue_weapon();
    test_captive_combat_surviving_group_flag();
    test_captive_probe_guard_clipboard();
    test_captive_computer_panel_selection();
    test_captive_generated_link_step();
    test_live_steps_without_gm_provenance();
    test_optional_local_cappo_handoff();
    test_captive_navigation_probe_reset();
    test_captive_probe_discovery();
    test_captive_landing_recovery_uses_generated_position();
    test_captive_generated_waypoint_matches_map();
    test_captive_new_dungeon_view();
    test_captive_return_requires_waypoint();
    test_captive_setup_transition();
    test_captive_landing_uses_gm_marker();
    test_captive_landing_preserves_campaign_and_handoff();
    test_captive_party_marker_follows_successful_steps();
    test_captive_auxiliary_reveal_follows_movement();
    test_captive_floor_transition_reveals_arrival();
    test_captive_record_steps_use_live_marker();
    test_captive_direct_steps_use_live_marker();
    test_captive_openable_door_exit();
    test_captive_directional_cell_steps();
    test_captive_live_directional_edges();
    test_captive_live_open_iris_blocks_step();
    test_captive_live_special_steps();
    test_captive_teleport_and_rollback_markers();
    test_captive_mission_rejects_invalid_handoff_without_mutation();
    test_captive_name_stats_match_cappo_initializer();
    test_captive_character_commit_matches_cappo_fields();
    test_captive_init_has_inactive_droids_and_their_chips();
    test_liberation_init_keeps_compatibility_roster();
    test_iris_remaining_input();
    test_iris_pressed_masks();
    test_first_base_iris_native_sequence();
    test_iris_position_allocation();
    test_closed_iris_live_passage();
    test_multiple_iris_records();
    test_generated_landing_iris_indices();
    test_iris_supplied_sequences();
    test_iris_restore_all_partial_inputs();
    test_generated_gm_door_requires_its_facing();
    test_import_validated_captive_handoff();
    test_import_live_captive_dungeon_snapshot();
    test_import_live_snapshot_recovers_verified_gm_provenance();
    test_move_cooldown_advances_by_game_tick();
    test_native_floor_marker_underlay();
    test_native_party_marker_underlay();
    test_captive_active_droid_without_mapped_health();
    test_captive_depleted_party_cannot_move();
    test_native_captive_requires_connected_droid();
    test_native_ticks_use_active_play_time();
    test_native_sleep_ticks_follow_elapsed_time();
    test_native_probe_map_keeps_dungeon_clock();
    test_captive_floor_pickup();
    test_native_move_cooldown_uses_host_clock();
    test_placement_pause_drains_only_input_cooldown();
    test_new_mission_rejects_null_state();
    test_generated_missions_link_puzzles_to_locked_doors();
    test_generated_mission_progression_reaches_generators();
    test_init_normalizes_invalid_mission();
    test_puzzle_rejects_invalid_level();
    test_button_combo_solution_is_reachable();
    test_teleporter_never_enters_blocked_cell();
    test_generated_teleporters_target_floor();
    test_generated_power_socket_has_no_stale_target();
    test_generated_electric_traps_face_walls();
    test_fallback_door_control_remains_visible();
    test_generated_buttons_face_walls();
    test_generated_puzzles_do_not_overlap();
    test_lethal_puzzle_hazards_enter_game_over();
    test_puzzle_hazards_respect_shields();
    test_generated_triple_levers_use_all_eight_states();
    test_combat_spawn_never_overlaps_active_creatures();
    test_combat_spawn_density_advances_by_two_groups_per_level();
    test_first_mission_uses_architect_seed_zero();
    test_completed_captive_mission_enters_holomap();
    test_extreme_mission_seed_is_defined();
    test_combat_respects_closed_doors();
    test_combat_line_of_sight_respects_blocked_corners();
    test_combat_creatures_cannot_enter_party_tile();
    test_combat_creatures_move_cardinally();
    test_combat_creature_collision_ignores_other_levels();
    test_combat_respawn_timer_runs_on_other_levels();
    test_combat_respawn_waits_for_party_cell();
    test_combat_gold_reward_saturates();
    test_combat_saturated_weapon_damage_stays_positive();
    test_native_connected_droid_can_fire_without_health_mapping();
    test_combat_zero_wisdom_awards_no_xp();
    test_combat_level_up_uses_pre_attack_xp();
    test_shared_xp_award_levels_without_actor_list();
    test_combat_attack_events_are_per_attack();
    test_combat_uses_ranged_hand_when_melee_is_first();
    test_combat_uses_damage_of_weapon_that_reaches_target();
    test_combat_does_not_spend_energy_for_invalid_item_database();
    test_combat_rejects_weapon_id_with_wrong_item_category();
    test_grenade_is_not_consumed_without_item_data();
    test_grenade_rejects_id_with_wrong_item_category();
    test_combat_respects_spray_weapon_range();
    test_combat_uses_original_ranged_weapon_ranges();
    test_combat_spray_splash_awards_kill_progression();
    test_combat_alternate_kill_path_awards_progression();
    test_native_connected_droid_can_throw_grenade_without_scalar_hp();
    test_combat_dead_droid_cannot_throw_grenade();
    test_combat_melee_rejects_diagonal_target();
    test_combat_does_not_treat_non_weapon_as_ranged();
    test_combat_requires_equipped_weapon();
    test_combat_skips_destroyed_droids();
    test_combat_shield_absorbs_before_body_damage();
    test_combat_tick_enters_game_over_on_last_droid();
    test_combat_ignores_invalid_creature_health();
    test_combat_extreme_damage_does_not_wrap_hp();
    test_combat_does_not_heal_from_invalid_damage();
    test_combat_spawn_extreme_level_seed_is_defined();
    test_combat_spawn_normalizes_negative_creature_count();
    test_combat_spawn_avoids_party_cell();
    test_generator_counter_does_not_overflow();
    test_combat_rejects_invalid_position_state();
    test_campaign_progression();
    test_mission_completion_rejects_overshot_generator_count();
    test_floor_change_rejects_corrupt_level_count();
    test_generated_floor_connections();
    test_floor_arrival_rejects_active_creature();
    test_combat_los_rejects_corrupt_level_count();
    static GameState gs;
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    gs.base_id = 3;
    game_state_new_mission(&gs, 17);

    assert(gs.mission_seed == 179);
    assert(gs.num_levels >= 3 && gs.num_levels <= 6);
    assert(gs.generators_total == generator_count(&gs));
    assert(gs.generators_total > 0);
    /* Level 0 is now the exterior landing zone; party starts at y=1 */
    assert(gs.party_y >= 1);

    /* Interacting with a generator is the only action that increments the
     * objective counter.  Position it in front of the party to test the
     * gameplay path, rather than mutating the counter directly. */
    gs.current_level = 0;
    gs.party_x = 1;
    gs.party_y = 1;
    gs.party_dir = DIR_EAST;
    gs.levels[0].cells[1][2].type = CELL_GENERATOR;
    int before = gs.generators_destroyed;
    combat_interact(&gs, NULL);
    assert(gs.generators_destroyed == before + 1);
    assert(gs.levels[0].cells[1][2].type == CELL_FLOOR);

    /* Doors are barriers until the interaction path opens them. */
    gs.levels[0].cells[1][2].type = CELL_DOOR;
    combat_interact(&gs, NULL);
    assert(gs.levels[0].cells[1][2].type == CELL_FLOOR);

    int initial_level = gs.current_level;
    move_to_stair(&gs, CELL_STAIRS_DOWN);
    assert(game_state_change_floor(&gs, 1));
    assert(gs.current_level == initial_level + 1);
    assert(gs.levels[gs.current_level].cells[gs.party_y][gs.party_x].type == CELL_STAIRS_UP);
    assert(game_state_change_floor(&gs, -1));
    assert(gs.current_level == initial_level);
    assert(!game_state_change_floor(&gs, -1));

    /* Native Captive dungeon entry via the byte-exact GM.EXE generator. */
    assert(!game_state_new_captive_mission(NULL, 1));
    {
        GameState *cg = calloc(1, sizeof(*cg));
        assert(cg != NULL);
        test_game_state_init_with_droids(cg, GAME_CAPTIVE, 1);
        assert(game_state_new_captive_mission(cg, 1));
        assert(cg->captive_gm_bx == 0 && cg->captive_gm_cx == 0 &&
               cg->captive_gm_dx == 0);
        assert(cg->num_levels == 1);
        assert(cg->mode == STATE_GAME);
        assert(cg->party_y == 0);
        assert(cg->party_dir == DIR_SOUTH);
        assert(cg->levels[0].cells[cg->party_y][cg->party_x].type == CELL_FLOOR);
        /* This mission-only fixture's south neighbor is blocked; its east
         * neighbor is the first CAPPO-classified clear step from the entry. */
        assert(cg->party_x + 1 < MAP_WIDTH);
        assert(cg->levels[0].cells[cg->party_y][cg->party_x + 1].type == CELL_FLOOR);
        assert(game_state_move_party(cg, 1, 0));
        /* Real GM.EXE geometry: a mix of walls and floors, party on a floor cell. */
        int walls = 0, floors = 0;
        for (int y = 0; y < MAP_HEIGHT; y++)
            for (int x = 0; x < MAP_WIDTH; x++) {
                if (cg->levels[0].cells[y][x].type == CELL_WALL) walls++;
                else if (cg->levels[0].cells[y][x].type == CELL_FLOOR) floors++;
            }
        assert(walls > 0 && floors > 0);
        assert(cg->levels[0].cells[cg->party_y][cg->party_x].type == CELL_FLOOR);
        /* Determinism per planet. */
        GameState *cg2 = calloc(1, sizeof(*cg2));
        test_game_state_init_with_droids(cg2, GAME_CAPTIVE, 1);
        assert(game_state_new_captive_mission(cg2, 1));
        assert(game_state_move_party(cg2, 1, 0));
        assert(memcmp(&cg->levels[0], &cg2->levels[0], sizeof(cg->levels[0])) == 0);
        {
            GameState *gm = calloc(1, sizeof(*gm));
            CreatureList *entities = calloc(1, sizeof(*entities));
            assert(gm && entities);
            test_game_state_init_with_droids(gm, GAME_CAPTIVE, 1);
            assert(game_state_new_captive_mission_with_gm_params(
                gm, 1, 0u, 0u, 2u, 0u));
            combat_init(entities);
            assert(combat_import_captive_gm_entities(gm, entities));
            assert(entities->num_creatures == 16);
            bool reachable[MAP_HEIGHT][MAP_WIDTH] = {{false}};
            int queue_x[MAP_WIDTH * MAP_HEIGHT];
            int queue_y[MAP_WIDTH * MAP_HEIGHT];
            int head = 0, tail = 0;
            queue_x[tail] = gm->party_x;
            queue_y[tail++] = gm->party_y;
            reachable[gm->party_y][gm->party_x] = true;
            while (head < tail) {
                static const int step_x[4] = {0, 1, 0, -1};
                static const int step_y[4] = {-1, 0, 1, 0};
                int x = queue_x[head], y = queue_y[head++];
                for (int d = 0; d < 4; ++d) {
                    int nx = x + step_x[d], ny = y + step_y[d];
                    CellType next_type = nx >= 0 && nx < MAP_WIDTH &&
                                         ny >= 0 && ny < MAP_HEIGHT
                        ? gm->levels[0].cells[ny][nx].type : CELL_WALL;
                    if (nx < 0 || nx >= MAP_WIDTH || ny < 0 || ny >= MAP_HEIGHT ||
                        reachable[ny][nx] ||
                        (next_type != CELL_FLOOR && next_type != CELL_DOOR))
                        continue;
                    reachable[ny][nx] = true;
                    queue_x[tail] = nx;
                    queue_y[tail++] = ny;
                }
            }
            for (int i = 0; i < entities->num_creatures; ++i) {
                const Creature *creature = &entities->creatures[i];
                const MapCell *cell =
                    &gm->levels[0].cells[creature->y][creature->x];
                assert(creature->type == CREATURE_TYPE20);
                assert(creature->hp > 0 && creature->hp <= 255);
                assert(creature->active && creature->level == 0);
                assert(cell->captive_code == 0x9Eu &&
                       cell->type == CELL_FLOOR && cell->flags == 0x80u);
                assert(combat_cell_occupied(entities, 0,
                                            creature->x, creature->y));
                /* Treat ordinary doors as openable; locked doors remain
                 * barriers so no key requirement is silently assumed. */
                assert(reachable[creature->y][creature->x]);
            }
            static const int attack_dx[4] = {0, 1, 0, -1};
            static const int attack_dy[4] = {-1, 0, 1, 0};
            bool exercised_kill_and_entry = false;
            for (int ci = 0; ci < entities->num_creatures &&
                             !exercised_kill_and_entry; ++ci) {
                Creature *target = &entities->creatures[ci];
                for (int d = 0; d < 4; ++d) {
                    int px = target->x - attack_dx[d];
                    int py = target->y - attack_dy[d];
                    if (px < 0 || px >= MAP_WIDTH || py < 0 || py >= MAP_HEIGHT ||
                        !reachable[py][px] ||
                        gm->levels[0].cells[py][px].type != CELL_FLOOR ||
                        combat_cell_occupied(entities, 0, px, py))
                        continue;
                    gm->party_x = px;
                    gm->party_y = py;
                    gm->party_dir = (Direction)d;
                    int hp_before_tick = 0;
                    for (int di = 0; di < 4; ++di)
                        hp_before_tick += gm->droids[di].hp;
                    combat_tick(entities, gm);
                    int hp_after_tick = 0;
                    for (int di = 0; di < 4; ++di)
                        hp_after_tick += gm->droids[di].hp;
                    assert(hp_after_tick < hp_before_tick);
                    assert(target->active && target->hp > 0);
                    assert(target->x >= 0 && target->x < MAP_WIDTH &&
                           target->y >= 0 && target->y < MAP_HEIGHT);
                    assert(combat_droid_attack(gm, entities, 0));
                    assert(target->hp == 0 && !target->active);
                    assert(!combat_cell_occupied(entities, 0,
                                                 target->x, target->y));
                    assert(game_state_move_party(gm, attack_dx[d],
                                                 attack_dy[d]));
                    assert(gm->party_x == target->x &&
                           gm->party_y == target->y);
                    exercised_kill_and_entry = true;
                    break;
                }
            }
            assert(exercised_kill_and_entry);

            combat_init(entities);
            CreatureList before = *entities;
            gm->levels[0].cells[0][0].captive_code ^= 1u;
            assert(!combat_import_captive_gm_entities(gm, entities));
            assert(memcmp(entities, &before, sizeof(before)) == 0);
            free(entities);
            free(gm);
        }
        {
            GameState *ordinary = calloc(1, sizeof(*ordinary));
            CreatureList *ordinary_entities =
                calloc(1, sizeof(*ordinary_entities));
            assert(ordinary && ordinary_entities);
            test_game_state_init_with_droids(ordinary, GAME_CAPTIVE, 1);
            assert(game_state_new_captive_mission(ordinary, 1));
            DungeonLevel before_level = ordinary->levels[0];
            combat_init(ordinary_entities);
            /* The oracle-backed normal pipeline emits mixed, multi-instance
             * spawn groups. Until their subcell/type semantics are decoded,
             * reject the entire import without changing map or actors. */
            assert(combat_import_captive_gm_entities_checked(
                ordinary, ordinary_entities) == CAPTIVE_IMPORT_MULTIPLE_INSTANCES);
            assert(ordinary_entities->num_creatures == 0);
            assert(memcmp(&ordinary->levels[0], &before_level,
                          sizeof(before_level)) == 0);
            GameState *other_position = malloc(sizeof(*other_position));
            CreatureList *other_entities = calloc(1, sizeof(*other_entities));
            assert(other_position && other_entities);
            *other_position = *ordinary;
            other_position->party_x = ordinary->party_x < MAP_WIDTH / 2 ? MAP_WIDTH - 1 : 0;
            other_position->party_y = ordinary->party_y < MAP_HEIGHT / 2 ? MAP_HEIGHT - 1 : 0;
            size_t unrepresented_groups = 0u;
            CaptiveImportResult single_result = combat_import_captive_native_groups(
                ordinary, ordinary_entities, &unrepresented_groups);
            assert(single_result == CAPTIVE_IMPORT_OK);
            assert(unrepresented_groups > 0u && ordinary_entities->num_creatures > 0);
            bool found_multiple = false;
            uint16_t previous_offset = 0u;
            for (int i = 0; i < ordinary_entities->num_creatures; ++i)
            {
                const Creature *actor = &ordinary_entities->creatures[i];
                assert(actor->captive_group_offset != 0u);
                assert(actor->captive_group_offset >= previous_offset);
                previous_offset = actor->captive_group_offset;
                if (actor->captive_group_instance > 0u)
                    found_multiple = true;
            }
            assert(found_multiple);
            size_t other_omitted = 0u;
            assert(combat_import_captive_native_groups(other_position, other_entities,
                &other_omitted) == CAPTIVE_IMPORT_OK);
            bool selection_changed = ordinary_entities->num_creatures != other_entities->num_creatures;
            for (int i = 0; !selection_changed && i < ordinary_entities->num_creatures; ++i)
                selection_changed = ordinary_entities->creatures[i].captive_group_offset !=
                    other_entities->creatures[i].captive_group_offset;
            if (ordinary_entities->num_creatures == MAX_CREATURES &&
                other_entities->num_creatures == MAX_CREATURES)
                assert(selection_changed);
            assert(ordinary_entities->num_creatures > 64);
            free(other_entities);
            free(other_position);
            free(ordinary_entities);
            free(ordinary);
        }
        GameState *cg3 = calloc(1, sizeof(*cg3));
        assert(cg3 != NULL);
        test_game_state_init_with_droids(cg3, GAME_CAPTIVE, 1);
        assert(game_state_new_captive_mission_with_params(cg3, 1, 0, 1, 1));
        assert(cg3->mission == 1 && cg3->captive_gm_cx == 1 &&
               cg3->captive_gm_dx == 1);
        int original_party_x = cg3->party_x;
        int original_party_y = cg3->party_y;
        assert(!game_state_new_captive_mission_with_params(cg3, 0, 0, 1, 1));
        assert(!game_state_new_captive_mission_with_params(cg3, 11, 0, 1, 1));
        assert(cg3->mission == 1 && cg3->party_x == original_party_x &&
               cg3->party_y == original_party_y);
        free(cg3);
        free(cg); free(cg2);
    }

    puts("All game state tests passed");
    return 0;
}
