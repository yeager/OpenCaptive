#include "captive_direction.h"
#include "combat.h"
#include "captive_actor.h"
#include "captive_combat_math.h"
#include "captive_carried_items.h"
#include "captive_components.h"
#include "game_state.h"
#include "captive_data.h"
#include "creature_stats.h"
#include "spawn.h"
#include "xp_level.h"
#include "inventory.h"
#include "captive_gm_generator.h"
#include "captive_gm_translate.h"
#include "captive_dos_map_load.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t combat_seed;
static const uint8_t *combat_captive_death_module;
static size_t combat_captive_death_module_size;

void combat_captive_set_death_module(const uint8_t *module, size_t size) {
    combat_captive_death_module = module;
    combat_captive_death_module_size = module ? size : 0u;
}
static uint32_t combat_rand(void) {
    return captive_combat_prng(&combat_seed);
}

/* Native combat must resume from the saved dungeon's random stream.
 * The legacy procedural spawner retains its separate compatibility stream. */
static uint32_t combat_game_rand(GameState *gs) {
    if (gs && gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active) {
        uint32_t state = gs->captive_runtime.combat_random;
        uint32_t value = captive_combat_prng(&state);
        gs->captive_runtime.combat_random = (uint16_t)state;
        return value;
    }
    return combat_rand();
}

static bool combat_all_droids_dead(const GameState *gs) {
    if (!gs) return false;
    for (int i = 0; i < 4; ++i)
        if (gs->droids[i].hp > 0) return false;
    return true;
}

/* Use the same packed-component hit continuation as native passage effects.
 * Stage the droid and random state so an unsupported record cannot partially
 * consume the hit. The caller supplies the compatibility attack or poison strength. */
static bool combat_captive_live_component_hit(GameState *gs, CreatureList *actors,
                                                unsigned target, uint16_t strength) {
    const size_t scratch = 0x0e3fu * 16u + 0xa4c5u;
    if (!gs || !actors || target >= 4u || !combat_captive_death_module) return false;
    Droid staged = gs->droids[target];
    size_t block = scratch + captive_combat_scratch_offset((uint8_t)staged.name[2],
                                                            (uint8_t)staged.name[3]);
    if (block > combat_captive_death_module_size ||
        combat_captive_death_module_size - block < 16u) return false;
    uint16_t random = gs->captive_runtime.combat_random;
    bool forced = gs->captive_runtime.forced_component_disable;
    if (!combat_captive_apply_component_hit_pending(&staged, strength, &random,
            combat_captive_death_module + block, &forced)) return false;
    uint32_t previous_xp = gs->droids[target].xp;
    uint32_t updated_xp = staged.xp;
    gs->droids[target] = staged;
    gs->droids[target].xp = previous_xp;
    gs->captive_runtime.combat_random = random;
    gs->captive_runtime.forced_component_disable = forced;
    if (!staged.captive_disabled)
        combat_apply_kill_xp(gs, actors, &gs->droids[target], updated_xp);
    else gs->droids[target].xp = updated_xp;
    combat_captive_resolve_disabled(gs);
    return true;
}

static bool combat_droid_can_act(const GameState *gs, const Droid *droid) {
    if (!gs || !droid) return false;
    if (gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active)
        return game_state_captive_droid_active(droid);
    return droid->hp > 0;
}

/* Stage the compound 98E8 passage effect while the enclosing 8E21
 * instance still occupies its record. Nested deaths can compact later records. */
static bool combat_captive_redraw_passage(GameState *gs, CreatureList *actors,
    uint16_t position, uint16_t protected_offset, uint16_t protected_instance,
    uint8_t death_state) {
    if (!combat_captive_death_module || !gs || !actors) return false;
    typedef struct {
        CaptiveDungeonRuntime runtime;
        CreatureList actors;
        CaptiveGmWork work;
        CaptiveStepRecords records;
        uint8_t map[2048];
    } PassageStage;
    PassageStage *stage = malloc(sizeof(*stage));
    if (!stage) return false;
    stage->runtime = gs->captive_runtime;
    stage->actors = *actors;
    stage->records = gs->captive_step_records;
    if (protected_offset < CAPTIVE_DUNGEON_RECORD_START) { free(stage); return false; }
    size_t header = protected_offset - CAPTIVE_DUNGEON_RECORD_START;
    size_t instance = header + 8u + 8u * protected_instance;
    if (instance >= stage->runtime.schedule.size) { free(stage); return false; }
    stage->runtime.schedule.records[instance] = death_state;
    captive_gm_generate(&stage->work, gs->captive_gm_ax, gs->captive_gm_bx,
                        gs->captive_gm_cx, gs->captive_gm_dx);
    for (unsigned i = 0u; i < 2048u; ++i) {
        const MapCell *cell = &gs->levels[0].cells[i / 64u][i % 64u];
        stage->map[i] = (uint8_t)((cell->captive_code & 0x7fu) | (cell->flags & 0x80u));
        stage->work.b[CAPTIVE_GM_SECOND_MAP + i] = cell->captive_aux;
    }
    CaptiveDeathRewards rewards = {.kills = stage->runtime.schedule.death_count,
                                   .return_result = stage->runtime.return_result};
    CaptivePlacementParty party = {
        .position = (uint16_t)((gs->party_y << 8) | gs->party_x),
        .facing = captive_raw_direction(gs->party_dir)
    };
    memcpy(party.order, gs->captive_party_order, sizeof(party.order));
    for (unsigned i = 0u; i < 4u; ++i) {
        const Droid *d = &gs->droids[i];
        bool active = combat_droid_can_act(gs, d);
        rewards.party[i] = (CaptiveDeathPartySlot){d->xp, active ? 0u : 2u, d->character_values[2]};
        if (!active) party.inactive_mask |= (uint8_t)(1u << i);
    }
    CaptiveDungeonRuntime *r = &stage->runtime;
    CaptivePlacementPartyHit hit = {.module = combat_captive_death_module,
        .module_size = combat_captive_death_module_size, .runtime = r, .party = &party};
    memcpy(hit.droids, gs->droids, sizeof(hit.droids));
    CaptivePlacementPassages p = {
        .records = r->passages, .depth = gs->captive_gm_ax,
        .random_high = (uint8_t)(r->schedule.clock.random_word >> 8u),
        .groups = r->schedule.records, .groups_size = r->schedule.size,
        .dispatch_state = &r->dispatch_state, .selector_random = &r->selector_random,
        .effect_random = &r->effect_random, .feedback = &r->group_feedback,
        .schedule = &r->schedule, .death_rewards = &rewards,
        .remove_instance = captive_dungeon_schedule_remove_instance,
        .redraw_records = &stage->records, .redraw_tables = stage->work.b,
        .redraw_party = &party, .special_selector_mode = &r->special_selector_mode,
        .opening_depth = 1u, .protected_header = header,
        .protected_instance = protected_instance,
        .party_hit = captive_placement_party_hit, .party_hit_context = &hit
    };
    bool ok = captive_cappo_redraw_passage(&r->slots, position, combat_captive_death_module,
        combat_captive_death_module_size, stage->map, &party, &p) &&
        combat_rebind_captive_actors(&stage->actors, &gs->captive_runtime.schedule, &r->schedule);
    if (ok) {
        /* Nested group hits can damage actors that are already materialized. */
        for (int i = 0; i < stage->actors.num_creatures; ++i) {
            Creature *actor = &stage->actors.creatures[i];
            uint8_t species;
            uint16_t hp;
            if (actor->active && actor->captive_group_offset &&
                captive_dungeon_schedule_instance_stats(&r->schedule, actor->captive_group_offset,
                    actor->captive_group_instance, &species, &hp) &&
                species == (unsigned)actor->type && hp < actor->hp) actor->hp = hp;
        }
        r->return_result = rewards.return_result;
        gs->captive_runtime = *r;
        gs->captive_step_records = stage->records;
        *actors = stage->actors;
        captive_placement_commit_party(gs, &hit, &rewards, actors);
        for (unsigned i = 0u; i < 2048u; ++i) {
            MapCell *cell = &gs->levels[0].cells[i / 64u][i % 64u];
            uint8_t code = stage->map[i] & 0x7fu;
            if ((cell->captive_code & 0x7fu) != code) {
                cell->captive_code = (uint8_t)((cell->captive_code & 0x80u) | code);
                cell->type = captive_is_door_code(code) ? CELL_DOOR :
                    captive_gm_output_cell_is_blocked(code) ? CELL_WALL : CELL_FLOOR;
                cell->captive_iris_index = 0u;
                gs->captive_runtime.map_carved = true;
            }
            cell->flags = (uint8_t)((cell->flags & 0x7fu) | (stage->map[i] & 0x80u));
        }
    }
    free(stage);
    return ok;
}

/* 71FA redirects 30h–32h through the GM quadrant and offset tables.
 * 7237 marks the destination while 8F27 retains the source position. */
static void combat_captive_redraw_redirect(GameState *gs, uint16_t position) {
    CaptiveGmWork *work = malloc(sizeof(*work));
    if (!work) return;
    captive_gm_generate(work, gs->captive_gm_ax, gs->captive_gm_bx,
                        gs->captive_gm_cx, gs->captive_gm_dx);
    uint16_t destination;
    if (captive_combat_redraw_destination(position, work->b, &destination)) {
        MapCell *cell = &gs->levels[0].cells[destination >> 8u][destination & 255u];
        if (captive_combat_drop_marks_tile(cell->captive_code) && !(cell->captive_code & 1u)) {
            cell->captive_code |= 1u;
            gs->captive_runtime.map_carved = true;
        }
    }
    free(work);
}

bool combat_cell_occupied(const CreatureList *cl, int level, int x, int y) {
    if (!cl || cl->num_creatures <= 0) return false;
    int count = cl->num_creatures > MAX_CREATURES ? MAX_CREATURES :
                cl->num_creatures;
    for (int i = 0; i < count; i++) {
        const Creature *c = &cl->creatures[i];
        if (c->active && c->level == level && c->x == x && c->y == y)
            return true;
    }
    return false;
}

bool combat_change_floor_if_clear(GameState *gs, CreatureList *cl,
                                  int direction) {
    if (!gs) return false;
    int level, x, y;
    if (!game_state_floor_destination(gs, direction, &level, &x, &y))
        return false;
    if (combat_cell_occupied(cl, level, x, y)) return false;
    return game_state_change_floor(gs, direction);
}

void combat_init(CreatureList *cl) {
    if (!cl) return;
    memset(cl, 0, sizeof(*cl));
}

static CaptiveImportResult import_captive_groups(GameState *gs, CreatureList *cl,
                                                size_t *unrepresented_groups) {
    if (!gs || !cl || gs->game_type != GAME_CAPTIVE ||
        gs->num_levels != 1 || gs->current_level != 0 ||
        cl->num_creatures != 0)
        return CAPTIVE_IMPORT_INVALID_STATE;

    CaptiveGmWork *work = malloc(sizeof(*work));
    if (!work) return CAPTIVE_IMPORT_INVALID_STATE;
    captive_gm_generate(work, gs->captive_gm_ax, gs->captive_gm_bx,
                        gs->captive_gm_cx, gs->captive_gm_dx);

    /* A live creature import must describe this exact GM map. This keeps the
     * raw entity coordinates from being attached to a different mission/map. */
    for (int y = 0; y < MAP_HEIGHT; ++y) {
        for (int x = 0; x < MAP_WIDTH; ++x) {
            uint8_t expected = work->b[CAPTIVE_GM_OUTPUT_MAP + y * MAP_WIDTH + x];
            uint8_t actual = gs->levels[0].cells[y][x].captive_code;
            if ((actual & 0x7Fu) != (expected & 0x7Fu)) {
                free(work);
                return CAPTIVE_IMPORT_MAP_MISMATCH;
            }
        }
    }

    CaptiveGmSpawnGroup groups[512];
    size_t group_count = 0;
    if (!captive_gm_spawn_groups_decode(work, groups, 512u, &group_count) ||
        (!unrepresented_groups && group_count > MAX_CREATURES)) {
        free(work);
        return CAPTIVE_IMPORT_GROUP_TABLE;
    }

    /* The native display has a bounded actor list. Prefer groups near the
     * landing over distant groups when that list cannot represent them all.
     * The runtime schedule retains the original GM order independently. */
    if (unrepresented_groups) {
        for (size_t i = 1u; i < group_count; ++i) {
            CaptiveGmSpawnGroup group = groups[i];
            int gx = group.packed_position & 0x3fu, gy = group.packed_position >> 8u;
            int distance = abs(gx - gs->party_x) + abs(gy - gs->party_y);
            size_t j = i;
            while (j > 0u) {
                int px = groups[j - 1u].packed_position & 0x3fu;
                int py = groups[j - 1u].packed_position >> 8u;
                if (abs(px - gs->party_x) + abs(py - gs->party_y) <= distance) break;
                groups[j] = groups[j - 1u];
                --j;
            }
            groups[j] = group;
        }
    }

    CreatureList imported = {0};
    int open_x[MAX_CREATURES];
    int open_y[MAX_CREATURES];
    size_t skipped = 0u;
    size_t missing_marker = 0u, blocked = 0u, party = 0u, occupied = 0u;
    size_t invalid_species = 0u, invalid_hp = 0u, capacity = 0u;
    for (size_t i = 0; i < group_count; ++i) {
        CaptiveGmSpawnGroup *group = &groups[i];
        if (group->instance_count != 1u && !unrepresented_groups) {
            free(work);
            return CAPTIVE_IMPORT_MULTIPLE_INSTANCES;
        }
        int x = group->packed_position & 0x3Fu;
        int y = group->packed_position >> 8u;
        MapCell *cell = &gs->levels[0].cells[y][x];
        uint8_t base_code = (uint8_t)(cell->captive_code & 0x7Fu);
        bool wall_spawn = captive_gm_is_wall_spawn_cell(cell);
        if ((cell->captive_code & 0x80u) == 0u ||
            (captive_gm_cell_is_blocked(base_code) && !wall_spawn) ||
            (x == gs->party_x && y == gs->party_y) ||
            combat_cell_occupied(&imported, gs->current_level, x, y)) {
            if (unrepresented_groups) {
                if (!(cell->captive_code & 0x80u)) ++missing_marker;
                else if (captive_gm_cell_is_blocked(base_code) && !wall_spawn) ++blocked;
                else if (x == gs->party_x && y == gs->party_y) ++party;
                else ++occupied;
                ++skipped;
                continue;
            }
            free(work);
            return CAPTIVE_IMPORT_PLACEMENT;
        }

        bool incomplete = false;
        for (uint16_t instance = 0u; instance < group->instance_count; ++instance) {
            CaptiveGmSpawnInstance entity;
            if (imported.num_creatures >= MAX_CREATURES) {
                if (unrepresented_groups) { ++capacity; incomplete = true; break; }
                free(work);
                return CAPTIVE_IMPORT_GROUP_TABLE;
            }
            if (!captive_gm_spawn_instance_decode(work, group, instance, &entity)) {
                free(work);
                return CAPTIVE_IMPORT_INSTANCE;
            }
            if (unrepresented_groups) entity.species_code &= 0x1Fu;
            if (entity.species_code < 1u || entity.species_code > CREATURE_TYPE_COUNT ||
                entity.hit_points == 0u) {
                if (unrepresented_groups) {
                    if (entity.species_code < 1u || entity.species_code > CREATURE_TYPE_COUNT)
                        ++invalid_species;
                    else ++invalid_hp;
                    incomplete = true;
                    continue;
                }
                free(work);
                return CAPTIVE_IMPORT_INSTANCE;
            }
            int actor_index = imported.num_creatures++;
            Creature *creature = &imported.creatures[actor_index];
            init_captive_actor(creature, entity.species_code, entity.hit_points,
                x, y, gs->current_level, group->record_offset, instance);
            open_x[actor_index] = wall_spawn ? -1 : x;
            open_y[actor_index] = y;
        }
        if (incomplete) ++skipped;
    }

    /* Restore GM order among the selected groups. Proximity decides which
     * groups fit, while their relative order remains stable for game ticks
     * and saved actor bindings. */
    if (unrepresented_groups) {
        for (int i = 1; i < imported.num_creatures; ++i) {
            Creature actor = imported.creatures[i];
            int x = open_x[i], y = open_y[i], j = i;
            while (j > 0 && imported.creatures[j - 1].captive_group_offset > actor.captive_group_offset) {
                imported.creatures[j] = imported.creatures[j - 1];
                open_x[j] = open_x[j - 1];
                open_y[j] = open_y[j - 1];
                --j;
            }
            imported.creatures[j] = actor;
            open_x[j] = x;
            open_y[j] = y;
        }
    }

    free(work);
    *cl = imported;
    if (unrepresented_groups) *unrepresented_groups = skipped;
    if (unrepresented_groups && getenv("OPEN_CAPTIVE_TRACE_IMPORT_COUNTS"))
        fprintf(stderr, "Native import counts groups=%zu actors=%d skipped=%zu "
                "missing_marker=%zu blocked=%zu party=%zu occupied=%zu invalid_species=%zu "
                "invalid_hp=%zu capacity=%zu\n",
                group_count, imported.num_creatures, skipped, missing_marker, blocked, party,
                occupied, invalid_species, invalid_hp, capacity);
    for (int i = 0; i < imported.num_creatures; ++i)
        if (open_x[i] >= 0)
            gs->levels[0].cells[open_y[i]][open_x[i]].type = CELL_FLOOR;
    return CAPTIVE_IMPORT_OK;
}

CaptiveImportResult combat_import_captive_gm_entities_checked(GameState *gs, CreatureList *cl) {
    return import_captive_groups(gs, cl, NULL);
}

CaptiveImportResult combat_import_captive_native_groups(GameState *gs,
    CreatureList *cl, size_t *unrepresented_groups) {
    if (!unrepresented_groups) return CAPTIVE_IMPORT_INVALID_STATE;
    *unrepresented_groups = 0u;
    return import_captive_groups(gs, cl, unrepresented_groups);
}

bool combat_import_captive_gm_entities(GameState *gs, CreatureList *cl) {
    return combat_import_captive_gm_entities_checked(gs, cl) == CAPTIVE_IMPORT_OK;
}

static void combat_spawn_for_level_internal(CreatureList *cl,
                                             const DungeonLevel *lvl,
                                             int level_num, uint32_t seed,
                                             const GameState *avoid_party) {
    if (!cl || !lvl || level_num < 0 || level_num >= MAX_LEVELS) return;
    if (cl->num_creatures < 0) cl->num_creatures = 0;
    if (cl->num_creatures > MAX_CREATURES) return;
    combat_seed = (uint32_t)((uint64_t)seed +
                             (uint64_t)(int64_t)level_num * UINT64_C(3571));

    int difficulty = level_num;
    if (difficulty > 8) difficulty = 8;
    /* Captive increases encounter density by two groups per dungeon level.
     * Keeping this as 3 + level_num silently made the later floors under-
     * populated even though the recovered progression contract is
     * documented as 3 + (level * 2). */
    int num_groups = 3 + level_num * 2;
    if (num_groups > 12) num_groups = 12;

    for (int g = 0; g < num_groups; g++) {
        if (cl->num_creatures >= MAX_CREATURES) break;

        int attempts = 100;
        while (attempts-- > 0) {
            int x = 1 + (combat_rand() % (MAP_WIDTH - 2));
            int y = 1 + (combat_rand() % (MAP_HEIGHT - 2));
            if (lvl->cells[y][x].type != CELL_FLOOR) continue;

            int category = combat_rand() % SPAWN_CATEGORY_COUNT;
            uint8_t direction = combat_rand() % 4;
            uint8_t position = (uint8_t)(x & 0x0F);

            SpawnResult sr = spawn_creatures(category, difficulty, direction,
                                             position, &combat_seed);

            for (int s = 0; s < sr.count; s++) {
                if (cl->num_creatures >= MAX_CREATURES) break;
                int spawn_x = x + (s % 2);
                int spawn_y = y + (s / 2);
                if (spawn_x < 0 || spawn_x >= MAP_WIDTH ||
                    spawn_y < 0 || spawn_y >= MAP_HEIGHT ||
                    lvl->cells[spawn_y][spawn_x].type != CELL_FLOOR ||
                    (avoid_party && level_num == avoid_party->current_level &&
                     spawn_x == avoid_party->party_x &&
                     spawn_y == avoid_party->party_y) ||
                    combat_cell_occupied(cl, level_num, spawn_x, spawn_y))
                    continue;
                SpawnEntry *se = &sr.entries[s];
                Creature *c = &cl->creatures[cl->num_creatures++];
                memset(c, 0, sizeof(*c));

                c->type = (se->creature_type >= 1 &&
                           se->creature_type < CREATURE_COUNT)
                    ? (CreatureType)se->creature_type : CREATURE_ALIEN1;
                c->hp = se->hp;
                c->hp_max = se->hp;
                if (se->creature_type >= 1 &&
                    se->creature_type <= CREATURE_TYPE_COUNT) {
                    const CreatureTypeDef *def =
                        &creature_types[se->creature_type - 1];
                    c->speed = def->speed;
                }
                {
                    /* Compatibility approximation for creature attack stats.
                     * CAPPO.EXE 0x5380 is the weapon/attack bytecode path
                     * that builds the lo/hi damage word; it does not by
                     * itself prove the creature-record damage formula. Keep
                     * this bounded until the enemy attack record and caller
                     * are recovered from the disassembly. */
                    int cat = 0;
                    if (se->creature_type >= 1 &&
                        se->creature_type <= CREATURE_TYPE_COUNT)
                        cat = creature_types[se->creature_type - 1].category;
                    int base = 2 + cat + level_num;
                    if (base > 20) base = 20;
                    int dmg_lo = (base >> 1) | 1;
                    int dmg_hi = base;
                    c->damage_min = (int16_t)(dmg_lo * dmg_hi);
                    c->damage_max = (int16_t)(dmg_lo * dmg_hi + dmg_hi);
                    c->defense = (int16_t)(cat * 2 + level_num);
                    c->range = (cat >= 4) ? 4 + (cat - 4) : 1 + cat / 3;
                }
                c->x = spawn_x;
                c->y = spawn_y;
                c->level = level_num;
                c->active = true;
            }
            break;
        }
    }

    if (level_num >= 3 && cl->num_creatures < MAX_CREATURES) {
        int attempts = 100;
        while (attempts-- > 0) {
            int bx = 1 + (combat_rand() % (MAP_WIDTH - 2));
            int by = 1 + (combat_rand() % (MAP_HEIGHT - 2));
            if (lvl->cells[by][bx].type != CELL_FLOOR) continue;
            if (avoid_party && level_num == avoid_party->current_level &&
                bx == avoid_party->party_x && by == avoid_party->party_y) continue;
            if (combat_cell_occupied(cl, level_num, bx, by)) continue;
            Creature *boss = &cl->creatures[cl->num_creatures++];
            memset(boss, 0, sizeof(*boss));
            boss->type = CREATURE_ALIEN6;
            int16_t bhp = (int16_t)(80 + level_num * 30);
            boss->hp = bhp;
            boss->hp_max = bhp;
            boss->damage_min = (int16_t)(10 + level_num * 4);
            boss->damage_max = (int16_t)(20 + level_num * 6);
            boss->defense = (int16_t)(8 + level_num * 2);
            boss->speed = 6;
            boss->range = 3;
            boss->x = bx;
            boss->y = by;
            boss->level = level_num;
            boss->active = true;
            boss->is_boss = true;
            if (level_num >= 6) boss->status_attack = STATUS_POISON;
            if (level_num >= 9) boss->status_attack |= STATUS_STUN;
            break;
        }
    }
}

void combat_spawn_for_level(CreatureList *cl, const DungeonLevel *lvl,
                            int level_num, uint32_t seed) {
    combat_spawn_for_level_internal(cl, lvl, level_num, seed, NULL);
}

void combat_spawn_for_level_avoiding_party(CreatureList *cl,
                                           const DungeonLevel *lvl,
                                           int level_num, uint32_t seed,
                                           const GameState *gs) {
    if (!gs || gs->current_level < 0 || gs->current_level >= MAX_LEVELS ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT)
        combat_spawn_for_level_internal(cl, lvl, level_num, seed, NULL);
    else
        combat_spawn_for_level_internal(cl, lvl, level_num, seed, gs);
}

static int distance(int x1, int y1, int x2, int y2) {
    int dx = x1 - x2;
    int dy = y1 - y2;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    /* Captive movement and weapon reach are cardinal.  Chebyshev distance
     * incorrectly allowed a melee weapon to hit a diagonal target and made
     * ranged/creature detection extend farther around corners than the
     * documented Manhattan-based combat rules. */
    return dx + dy;
}

static bool blocks_movement_or_sight(CellType cell) {
    return cell == CELL_WALL || cell == CELL_DOOR || cell == CELL_DOOR_LOCKED;
}

static bool combat_respawn_cell_available(const CreatureList *cl,
                                          const GameState *gs,
                                          int creature_index) {
    if (!cl || !gs || creature_index < 0 || creature_index >= cl->num_creatures)
        return false;
    const Creature *candidate = &cl->creatures[creature_index];
    if (candidate->level < 0 || candidate->level >= gs->num_levels ||
        candidate->level >= MAX_LEVELS || candidate->x < 0 ||
        candidate->x >= MAP_WIDTH || candidate->y < 0 ||
        candidate->y >= MAP_HEIGHT)
        return false;
    if (blocks_movement_or_sight(
            gs->levels[candidate->level].cells[candidate->y][candidate->x].type))
        return false;
    if (candidate->level == gs->current_level &&
        candidate->x == gs->party_x && candidate->y == gs->party_y)
        return false;
    for (int i = 0; i < cl->num_creatures && i < MAX_CREATURES; ++i) {
        if (i == creature_index) continue;
        const Creature *other = &cl->creatures[i];
        if (other->active && other->level == candidate->level &&
            other->x == candidate->x && other->y == candidate->y)
            return false;
    }
    return true;
}

static int combat_weapon_range(uint8_t item_id) {
    /* Captive weapon tools list these class ranges: brawling 1, handguns 6,
     * rifles 15, automatics 12, lasers 30, cannons 50 and sprayguns 45.
     * The compact item IDs follow the same class order as CAPPO's item table;
     * the A12/L22/X42 records (36-38) are the corresponding ranged variants.
     * Treating every ranged weapon as range six made the late-game weapons
     * unusable at their original distances. */
    if (item_id >= 13 && item_id <= 17) return 1;
    if (item_id >= 18 && item_id <= 20) return 6;
    if (item_id >= 21 && item_id <= 23) return 15;
    if (item_id >= 24 && item_id <= 26) return 12;
    if (item_id >= 27 && item_id <= 29) return 30;
    if (item_id >= 30 && item_id <= 32) return 50;
    if (item_id >= 33 && item_id <= 35) return 45;
    if (item_id == 36) return 12;
    if (item_id == 37) return 30;
    if (item_id == 38) return 50;
    return 0;
}

static void combat_award_kill_xp(GameState *gs, CreatureList *cl,
                                 const Creature *target) {
    if (!gs || !cl || !target) return;

    /* CAPPO.EXE: XP award path at 0x9621 iterates over the droid roster and
     * awards the kill value to every living droid.  Giving the reward only to
     * the attacking droid made inactive party members permanently lag behind
     * the original shared progression model. */
    for (int i = 0; i < 4; ++i) {
        Droid *recipient = &gs->droids[i];
        if (!combat_droid_can_act(gs, recipient)) continue;

        uint32_t old_xp = recipient->xp;
        uint32_t xp_reward = xp_award((int)target->speed, target->level,
                                      recipient->character_values[2]);
        /* CAPPO's award loop adds the product directly. A zero Wisdom
         * byte therefore leaves XP unchanged. xp_add has a separate
         * minimum-one convention used by other progression paths. */
        uint32_t new_xp = xp_reward ? xp_add(old_xp, xp_reward) : old_xp;
        combat_apply_kill_xp(gs, cl, recipient, new_xp);
    }
}

static void combat_captive_apply_death_reward(GameState *gs, CreatureList *cl,
    uint8_t state, uint8_t flags, uint8_t value) {
    CaptiveDeathRewards rewards = {
        .kills = gs->captive_runtime.schedule.death_count,
        .return_result = gs->captive_runtime.return_result
    };
    for (unsigned i = 0u; i < 4u; ++i) {
        const Droid *d = &gs->droids[i];
        rewards.party[i] = (CaptiveDeathPartySlot){d->xp,
            combat_droid_can_act(gs, d) ? 0u : 2u, d->character_values[2]};
    }
    if (!captive_cappo_death_rewards(&rewards, state, flags, value, gs->captive_gm_ax))
        return;
    gs->captive_runtime.schedule.death_count = rewards.kills;
    gs->captive_runtime.return_result = rewards.return_result;
    for (unsigned i = 0u; i < 4u; ++i)
        if (!rewards.party[i].inactive)
            combat_apply_kill_xp(gs, cl, &gs->droids[i], rewards.party[i].xp);
}

/* Keep the mutable GM instance alive at its current health when its actor
 * leaves the materialized set. Death follows the separate retirement path. */
static bool combat_captive_live_zero(const GameState *gs, const Creature *actor) {
    if (!gs || !actor || actor->hp != 0 || gs->game_type != GAME_CAPTIVE ||
        !gs->captive_runtime_active || !actor->captive_group_offset) return false;
    CaptiveGmSpawnGroup group;
    uint8_t species, retired[511];
    uint16_t hp;
    return captive_dungeon_schedule_group_at(&gs->captive_runtime.schedule,
               actor->captive_group_offset, &group, &species) &&
           actor->captive_group_instance < group.instance_count &&
           captive_dungeon_schedule_retired_instances(&gs->captive_runtime.schedule,
               actor->captive_group_offset, retired, sizeof(retired)) &&
           captive_dungeon_schedule_instance_stats(&gs->captive_runtime.schedule,
               actor->captive_group_offset, actor->captive_group_instance, &species, &hp) &&
           hp == 0u &&
           !retired[actor->captive_group_instance] &&
           species == (unsigned)actor->type;
}

static void combat_captive_record_health(GameState *gs, const Creature *actor) {
    if (!gs || !actor || gs->game_type != GAME_CAPTIVE || !gs->captive_runtime_active ||
        !actor->captive_group_offset || actor->level != 0 ||
        actor->x < 0 || actor->x >= MAP_WIDTH || actor->y < 0 || actor->y >= MAP_HEIGHT)
        return;
    uint8_t species;
    if (captive_dungeon_schedule_instance_species(&gs->captive_runtime.schedule,
            actor->captive_group_offset, actor->captive_group_instance, &species) &&
        species == (unsigned)actor->type)
        (void)captive_dungeon_schedule_update_health(&gs->captive_runtime.schedule,
            actor->captive_group_offset, actor->captive_group_instance,
            (uint16_t)((actor->y << 8) | actor->x), (uint16_t)actor->hp);
}

/* Apply 8D92 to a bound actor. A miss still advances the native random
 * stream. Exact subtraction to zero leaves the instance alive until a
 * subsequent lethal hit. Unbound compatibility actors use the legacy path. */
static bool combat_captive_hit_actor(GameState *gs, CreatureList *cl, Creature *actor,
                                      uint16_t strength) {
    if (!gs || !cl || !actor || gs->game_type != GAME_CAPTIVE ||
        !gs->captive_runtime_active || !actor->captive_group_offset) return false;
    CaptiveDungeonSchedule *schedule = &gs->captive_runtime.schedule;
    CaptiveGmSpawnGroup group;
    uint8_t species;
    uint16_t health;
    if (!captive_dungeon_schedule_group_at(schedule, actor->captive_group_offset, &group, &species) ||
        actor->captive_group_instance >= group.instance_count ||
        !captive_dungeon_schedule_instance_stats(schedule, actor->captive_group_offset,
            actor->captive_group_instance, &species, &health) || species != (unsigned)actor->type)
        return true;
    size_t at = (size_t)actor->captive_group_offset - CAPTIVE_DUNGEON_RECORD_START +
                8u + 8u * actor->captive_group_instance;
    if (at + 8u > schedule->size) return true;
    uint8_t *record = schedule->records + at;
    CaptiveGroupHitState hit = {.state = record[0], .health = health,
                                .random = gs->captive_runtime.combat_random};
    CaptiveGroupHitResult result = captive_cappo_group_hit(&hit, record[4], strength);
    gs->captive_runtime.combat_random = hit.random;
    if (result == CAPTIVE_GROUP_DEATH) {
        actor->hp = 0;
        combat_register_kill(gs, cl, actor);
    } else if (result == CAPTIVE_GROUP_HIT) {
        if (captive_dungeon_schedule_update_health(schedule, actor->captive_group_offset,
                actor->captive_group_instance, group.packed_position, hit.health)) {
            record[0] = hit.state;
            actor->hp = hit.health;
        }
    }
    return true;
}

void combat_register_kill(GameState *gs, CreatureList *cl,
                          Creature *target) {
    if (!gs || !cl || !target || !target->active || target->hp > 0) return;
    /* Removing a native instance clears its actor binding. Keep the original
     * offset for the GM guard lookup later in this continuation. */
    uint16_t group_offset = target->captive_group_offset;
    bool native_reward = false, native_placement_handled = false;
    uint8_t death_state = 0u, death_flags = 0u, death_value = 0u, death_selector = 0u;
    if (gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active && group_offset) {
        CaptiveGmSpawnGroup group;
        uint8_t species;
        const CaptiveDungeonSchedule *schedule = &gs->captive_runtime.schedule;
        if (captive_dungeon_schedule_group_at(schedule, group_offset, &group, &species)) {
            size_t block = (group_offset - CAPTIVE_DUNGEON_RECORD_START) / 8u;
            if (block < (schedule->size - 4u) / 8u)
                group_offset = (uint16_t)(CAPTIVE_DUNGEON_RECORD_START +
                                          8u * schedule->origin_blocks[block]);
        }
    }

    /* Keep every kill source on the same recovered progression path.  The
     * primary target used to do this inline, while spray splash and grenade
     * kills only flipped active=false and therefore lost all rewards and event
     * state.  The active guard also makes alternate weapon callers idempotent
     * if an already-finalized target is presented again. */
    target->active = false;
    target->respawn_timer = 600;
    if (gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active &&
        target->captive_group_offset && target->level == 0 &&
        target->x >= 0 && target->x < MAP_WIDTH && target->y >= 0 && target->y < MAP_HEIGHT) {
        uint16_t position = (uint16_t)((target->y << 8) | target->x);
        uint8_t species;
        CaptiveGmSpawnGroup group;
        CaptiveDungeonSchedule *schedule = &gs->captive_runtime.schedule;
        bool have_reward = captive_dungeon_schedule_group_at(schedule,
            target->captive_group_offset, &group, &species) &&
            target->captive_group_instance < group.instance_count;
        uint8_t original_state = 0u, redraw_flags = 0u;
        uint16_t header_origin = UINT16_MAX;
        if (have_reward) {
            size_t header = target->captive_group_offset - CAPTIVE_DUNGEON_RECORD_START;
            size_t instance = header + 8u + 8u * target->captive_group_instance;
            header_origin = schedule->origin_blocks[header / 8u];
            original_state = schedule->records[instance];
            redraw_flags = schedule->records[header + 4u];
            death_state = schedule->records[instance];
            if (death_state == 6u || death_state == 8u) ++death_state;
            death_flags = schedule->records[instance - 3u];
            death_value = schedule->records[instance + 5u];
            death_selector = schedule->records[instance + 1u];
        }
        bool removed = false, retired = false;
        bool valid_instance = have_reward && captive_dungeon_schedule_instance_species(schedule,
            target->captive_group_offset, target->captive_group_instance, &species) &&
            species == (unsigned)target->type;
        /* 8E21 awards the death, 8F9B queues placement, and each 8F03
         * redraw runs before 8F96 compacts the enclosing instance. */
        if (valid_instance) {
            combat_captive_apply_death_reward(gs, cl, death_state, death_flags, death_value);
            native_reward = true;
        }
        size_t data = 0x0e3fu * 16u;
        if (valid_instance) {
            CaptiveCappoSpawnPlacement placement;
            uint8_t high;
            if (combat_captive_death_module &&
                combat_captive_death_module_size > data + 0xa163u &&
                captive_cappo_death_placement(combat_captive_death_module,
                    combat_captive_death_module_size, death_state, death_selector,
                    combat_captive_death_module[data + 0xa163u], &placement, &high)) {
                native_placement_handled = true;
                (void)captive_cappo_placement_write(&gs->captive_runtime.slots,
                                                   position, high, &placement);
            }
            static const uint8_t redraw_table[64] = {0};
            CaptiveDeathContinuation continuation;
            if (captive_cappo_death_continuation(redraw_table,
                group.encoded_size, redraw_flags, death_value, gs->captive_gm_ax,
                gs->captive_runtime.effect_random, gs->captive_runtime.selector_random,
                &continuation)) {
                for (unsigned redraw = 0u; redraw < continuation.redraw_count; ++redraw) {
                    MapCell *cell = &gs->levels[0].cells[position >> 8u][position & 255u];
                    uint8_t before = cell->captive_code;
                    if ((before & 0x7eu) == 0x22u) {
                        (void)combat_captive_redraw_passage(gs, cl, position,
                            target->captive_group_offset, target->captive_group_instance,
                            death_state);
                    } else if ((before & 0x7fu) >= 0x30u && (before & 0x7fu) <= 0x32u) {
                        combat_captive_redraw_redirect(gs, position);
                    } else if (captive_cappo_redraw_clear_cell(&cell->captive_code) &&
                               cell->captive_code != before) {
                        gs->captive_runtime.map_carved = true;
                    }
                }
            }
        }
        if (captive_dungeon_schedule_instance_species(schedule, target->captive_group_offset,
                target->captive_group_instance, &species) && species == (unsigned)target->type) {
            removed = combat_remove_captive_instance(cl, schedule, target->captive_group_offset,
                                                     target->captive_group_instance, position);
            if (!removed)
                retired = captive_dungeon_schedule_retire_instance(schedule,
                    target->captive_group_offset, target->captive_group_instance, position);
        }
        if (removed || retired) {
            /* 8F7F runs after redraw. A nested passage can compact an
             * earlier group and replace 8D8B, so resolve the surviving
             * header by its original block after that continuation. */
            if (have_reward && group.instance_count > 1u &&
                gs->captive_runtime.selector_random <= 0x10b8u) {
                for (size_t at = 0u; at + 8u <= schedule->size;) {
                    unsigned length = schedule->records[at + 2u] |
                                      ((unsigned)schedule->records[at + 3u] << 8u);
                    if (length < 16u || (length & 7u) || length > schedule->size - at) break;
                    if (schedule->origin_blocks[at / 8u] == header_origin) {
                        schedule->records[at + 5u] &= 0xf7u;
                        break;
                    }
                    at += length;
                }
            }
            /* A retired native group must not respawn through the legacy
             * combat timer or keep blocking its map cell. */
            target->respawn_timer = 0u;
            if (!captive_dungeon_schedule_position_occupied(&gs->captive_runtime.schedule, position) &&
                !combat_cell_occupied(cl, 0, target->x, target->y)) {
                MapCell *cell = &gs->levels[0].cells[target->y][target->x];
                cell->flags &= 0x7fu;
                if (have_reward && group.instance_count == 1u) {
                    uint8_t raw = cell->captive_code & 0x7fu;
                    if (captive_cappo_death_removed_cell(combat_captive_death_module,
                            combat_captive_death_module_size, original_state,
                            gs->captive_gm_ax, &raw) && raw != cell->captive_code) {
                        cell->captive_code = (uint8_t)((cell->captive_code & 0x80u) | raw);
                        gs->captive_runtime.map_carved = true;
                    }
                }
            }
        }
    }
    cl->creature_killed = true;

    uint32_t score_reward = (uint32_t)(target->hp_max / 2 + 1);
    if (target->is_boss) score_reward += 500U;
    if (UINT32_MAX - gs->score < score_reward)
        gs->score = UINT32_MAX;
    else
        gs->score += score_reward;

    int reward = target->hp_max / 5 + 1;
    if (reward > 0) {
        if (gs->gold > INT_MAX - reward)
            gs->gold = INT_MAX;
        else
            gs->gold += reward;
    }

    if (target->level >= 0 && target->level < gs->num_levels &&
        target->level < MAX_LEVELS && target->x >= 0 && target->x < MAP_WIDTH &&
        target->y >= 0 && target->y < MAP_HEIGHT) {
        MapCell *drop_cell = &gs->levels[target->level].cells[target->y][target->x];
        unsigned clipboard;
        bool guard = false;
        if (gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active &&
            group_offset) {
            CaptiveGmWork *work = malloc(sizeof(*work));
            if (work) {
                captive_gm_generate(work, gs->captive_gm_ax, gs->captive_gm_bx,
                                    gs->captive_gm_cx, gs->captive_gm_dx);
                guard = captive_gm_probe_clipboard_index(work, group_offset,
                                                         &clipboard);
                free(work);
            }
        }
        if (guard) {
            uint8_t id = clipboard ? ITEM_ID_PROBE_CLIPBOARD_1 : ITEM_ID_PROBE_CLIPBOARD_0;
            if (!drop_cell->item_id) {
                target->respawn_timer = 0;
                drop_cell->item_id = id;
            } else if (gs->captive_floor_component_count < CAPTIVE_FLOOR_COMPONENT_CAPACITY) {
                uint8_t raw[4];
                if (captive_carried_item_record(id, raw)) {
                    bool restore_mark = false;
                    for (unsigned i = 0u; i < gs->captive_floor_component_count; ++i) {
                        const CaptiveFloorComponent *other = &gs->captive_floor_components[i];
                        if (other->x == target->x && other->y == target->y)
                            restore_mark = other->restore_mark;
                    }
                    CaptiveFloorComponent *drop =
                        &gs->captive_floor_components[gs->captive_floor_component_count++];
                    drop->x = (uint8_t)target->x;
                    drop->y = (uint8_t)target->y;
                    memcpy(drop->raw, raw, sizeof(raw));
                    drop->restore_mark = restore_mark;
                    target->respawn_timer = 0u;
                }
            }
        }
        else if (!native_placement_handled && drop_cell->item_id == 0 &&
                 (combat_game_rand(gs) % 3) == 0)
            drop_cell->item_id = (uint8_t)(1 + combat_game_rand(gs) % 20);
    }

    if (!native_reward) combat_award_kill_xp(gs, cl, target);
}

bool combat_throw_grenade(GameState *gs, CreatureList *cl,
                          const ItemDatabase *db) {
    if (cl) {
        cl->creature_killed = false;
        cl->level_up_occurred = false;
    }
    if (!gs || !cl || !db || gs->game_type != GAME_CAPTIVE ||
        gs->current_level < 0 || gs->current_level >= gs->num_levels ||
        gs->current_level >= MAX_LEVELS ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT ||
        gs->party_dir < DIR_NORTH || gs->party_dir > DIR_WEST ||
        gs->selected_droid < 0 || gs->selected_droid >= 4 ||
        cl->num_creatures < 0)
        return false;

    Droid *droid = &gs->droids[gs->selected_droid];
    /* A destroyed droid cannot perform an alternate weapon action. */
    if (!combat_droid_can_act(gs, droid)) return false;

    int grenade_slot = -1;
    for (int slot = 0; slot < 10; ++slot) {
        uint8_t item_id = droid->items[slot];
        if (item_id == 60 || item_id == 61) {
            grenade_slot = slot;
            break;
        }
    }
    if (grenade_slot < 0) return false;

    const Item *grenade = item_db_get(db, droid->items[grenade_slot]);
    /* The item database is the authority for real Captive ordnance.  Do not
     * consume an item or invent fallback damage when a supplied database is
     * incomplete; callers can then report the data problem and preserve the
     * player's inventory. */
    if (!grenade || grenade->category != ITEM_GRENADE ||
        grenade->damage_min < 0 || grenade->damage_max < grenade->damage_min)
        return false;
    int64_t damage_sum = (int64_t)grenade->damage_min + grenade->damage_max;
    int damage = (int)(damage_sum / 2);
    if (damage < 1) damage = 1;
    droid->items[grenade_slot] = 0;

    const int forward_x[4] = {0, 1, 0, -1};
    const int forward_y[4] = {-1, 0, 1, 0};
    int target_x = gs->party_x + forward_x[gs->party_dir] * 2;
    int target_y = gs->party_y + forward_y[gs->party_dir] * 2;
    int creature_count = cl->num_creatures > MAX_CREATURES ? MAX_CREATURES :
                         cl->num_creatures;
    for (int i = 0; i < creature_count; ++i) {
        Creature *target = &cl->creatures[i];
        if (!target->active || target->level != gs->current_level ||
            (target->hp <= 0 && !combat_captive_live_zero(gs, target))) continue;
        int distance = abs(target->x - target_x) + abs(target->y - target_y);
        if (distance > 2) continue;
        if (combat_captive_hit_actor(gs, cl, target, (uint16_t)(damage > UINT16_MAX ?
                UINT16_MAX : damage) | 1u)) continue;
        int effective = damage - target->defense / 3;
        if (effective < 1) effective = 1;
        if (effective > target->hp || (effective == target->hp &&
            !(gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active &&
              target->captive_group_offset))) {
            target->hp = 0;
            combat_register_kill(gs, cl, target);
        } else {
            target->hp = (uint16_t)(target->hp - effective);
            combat_captive_record_health(gs, target);
        }
    }
    return true;
}

static bool combat_is_weapon_id(uint8_t item_id) {
    return item_id >= 13 && item_id <= 38;
}

static bool combat_item_is_weapon(const Item *item) {
    if (!item) return false;
    switch (item->category) {
        case ITEM_WEAPON_MELEE:
        case ITEM_WEAPON_HANDGUN:
        case ITEM_WEAPON_RIFLE:
        case ITEM_WEAPON_AUTO:
        case ITEM_WEAPON_LASER:
        case ITEM_WEAPON_CANNON:
        case ITEM_WEAPON_SPRAY:
            return true;
        default:
            return false;
    }
}

static bool combat_has_line_of_sight(const GameState *gs,
                                     int x0, int y0, int x1, int y1) {
    if (!gs || gs->current_level < 0 || gs->current_level >= gs->num_levels ||
        gs->current_level >= MAX_LEVELS)
        return false;
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int sx = x0 < x1 ? 1 : -1;
    int dy = -(y1 > y0 ? y1 - y0 : y0 - y1);
    int sy = y0 < y1 ? 1 : -1;
    int error = dx + dy;
    int x = x0, y = y0;

    while (x != x1 || y != y1) {
        int twice_error = error * 2;
        int old_x = x;
        int old_y = y;
        if (twice_error >= dy) { error += dy; x += sx; }
        if (twice_error <= dx) { error += dx; y += sy; }
        if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT ||
            blocks_movement_or_sight(gs->levels[gs->current_level].cells[y][x].type))
            return false;
        /* A diagonal step cannot see through the corner formed by two
         * blocking cells.  Without this check the target at (x+1,y+1) was
         * visible even when both (x+1,y) and (x,y+1) were closed. */
        if (x != old_x && y != old_y) {
            CellType side_a = gs->levels[gs->current_level].cells[old_y][x].type;
            CellType side_b = gs->levels[gs->current_level].cells[y][old_x].type;
            if (blocks_movement_or_sight(side_a) &&
                blocks_movement_or_sight(side_b)) return false;
        }
        if (x == x1 && y == y1) break;
    }
    return true;
}

void combat_tick(CreatureList *cl, GameState *gs) {
    if (!cl || !gs || gs->current_level < 0 ||
        gs->current_level >= gs->num_levels || gs->current_level >= MAX_LEVELS ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT) return;

    for (int di = 0; di < 4; di++) {
        Droid *d = &gs->droids[di];
        bool native_components = gs->game_type == GAME_CAPTIVE &&
            gs->captive_runtime_active && combat_captive_components_ready() &&
            d->captive_components_valid;
        if (native_components ? !game_state_captive_droid_active(d) : d->hp <= 0)
            continue;
        if (d->poison_timer > 0) {
            d->poison_timer--;
            int pdmg = 2;
            if (native_components) {
                (void)combat_captive_live_component_hit(gs, cl, (unsigned)di,
                                                         (uint16_t)pdmg);
            } else {
                if (pdmg >= d->hp) d->hp = 0;
                else d->hp -= (int16_t)pdmg;
                if (d->hp <= 0 && combat_all_droids_dead(gs))
                    gs->mode = STATE_GAMEOVER;
            }
        }
        if (d->stun_timer > 0) d->stun_timer--;
        if (d->poison_timer == 0) d->status &= ~STATUS_POISON;
        if (d->stun_timer == 0) d->status &= ~STATUS_STUN;
    }
    int creature_count = cl->num_creatures;
    if (creature_count < 0) creature_count = 0;
    if (creature_count > MAX_CREATURES) creature_count = MAX_CREATURES;
    cl->attack_occurred = false;
    for (int i = 0; i < creature_count; i++) {
        Creature *c = &cl->creatures[i];
        /* Respawn timers are world timers, not viewport timers.  Process
         * inactive creatures on every level before limiting combat AI to the
         * currently visible level; otherwise a killed creature on another
         * floor never respawns while the party is away. */
        if (c->level < 0 || c->level >= gs->num_levels ||
            c->level >= MAX_LEVELS)
            continue;
        if (c->x < 0 || c->x >= MAP_WIDTH || c->y < 0 || c->y >= MAP_HEIGHT)
            continue;
        if (c->active && c->hp <= 0 && !combat_captive_live_zero(gs, c)) {
            /* Damage can be applied by callers outside the weapon path.
             * Bound actors must retire their schedule entry before the
             * generic respawn logic sees them. */
            if (gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active &&
                c->captive_group_offset) {
                combat_register_kill(gs, cl, c);
                if (!c->active) continue;
            }
            c->active = false;
            if (c->respawn_timer == 0) c->respawn_timer = 600;
        }
        if (!c->active) {
            if (c->respawn_timer > 0) {
                c->respawn_timer--;
                if (c->respawn_timer == 0) {
                    /* Keep the recovered 600-tick respawn cadence, but do not
                     * materialize an alien inside the party or another active
                     * creature.  A blocked original cell is retried on the
                     * next world tick instead of creating an overlapping
                     * runtime entity or losing the respawn permanently. */
                    if (c->hp_max > 0 &&
                        combat_respawn_cell_available(cl, gs, i)) {
                        c->hp = c->hp_max;
                        c->active = true;
                        c->alerted = false;
                        c->cooldown = 0;
                    } else {
                        c->respawn_timer = 1;
                    }
                }
            }
            continue;
        }
        if (c->level != gs->current_level) continue;

        int dist = distance(c->x, c->y, gs->party_x, gs->party_y);

        if (dist <= c->range + 2) c->alerted = true;
        if (!c->alerted) continue;

        if (c->cooldown > 0) { c->cooldown--; continue; }

        if (dist <= c->range && combat_has_line_of_sight(gs, c->x, c->y,
                                                          gs->party_x, gs->party_y)) {
            bool native_components = gs->game_type == GAME_CAPTIVE &&
                gs->captive_runtime_active && c->captive_group_offset &&
                combat_captive_components_ready();
            int living = 0;
            for (int di = 0; di < 4; di++)
                if (native_components ? (gs->droids[di].captive_components_valid &&
                    game_state_captive_droid_active(&gs->droids[di])) :
                    gs->droids[di].hp > 0) living++;
            if (living == 0) continue;
            int target_pick = combat_game_rand(gs) % living;
            int target = 0;
            for (int di = 0; di < 4; di++) {
                if (native_components ? (!gs->droids[di].captive_components_valid ||
                    !game_state_captive_droid_active(&gs->droids[di])) :
                    gs->droids[di].hp <= 0) continue;
                if (target_pick-- == 0) {
                    target = di;
                    break;
                }
            }
            Droid *d = &gs->droids[target];
            int damage_min = c->damage_min;
            int damage_max = c->damage_max;
            int64_t damage_range64 = (int64_t)damage_max - damage_min + 1;
            if (damage_min < 0 || damage_max < damage_min || damage_range64 <= 0)
                continue;
            uint32_t damage_range = damage_range64 > UINT32_MAX
                ? UINT32_MAX : (uint32_t)damage_range64;
            int damage = damage_min + (int)(combat_game_rand(gs) % damage_range);
            if (damage < 1) damage = 1;
            if (gs->difficulty == 0) damage = damage * 2 / 3;
            else if (gs->difficulty == 2) damage = damage * 3 / 2;
            if (damage < 1) damage = 1;
            if (native_components) {
                uint16_t amount = damage > UINT16_MAX ? UINT16_MAX : (uint16_t)damage;
                if (!combat_captive_live_component_hit(gs, cl, (unsigned)target, amount)) {
                    c->cooldown = c->speed;
                    continue;
                }
            } else {
                /* The runtime shield is a first-line damage sink.  Do not apply
                 * body-part wear until damage has passed through it; otherwise a
                 * fully charged shield still damages armor on every hit. */
                if (d->shield != 0 && d->shield_hp > 0) {
                    if (damage <= d->shield_hp) {
                        d->shield_hp -= (int16_t)damage;
                        damage = 0;
                    } else {
                        damage -= d->shield_hp;
                        d->shield_hp = 0;
                    }
                }
                if (damage > 0) {
                    int part = combat_game_rand(gs) % 6;
                    if (d->body_parts[part] != 0 && d->body_part_hp[part] > 0) {
                        int armor_reduce = d->body_part_hp[part] / 32;
                        if (armor_reduce > 0) damage -= armor_reduce;
                        if (damage < 1) damage = 1;
                        int part_dmg = damage / 4;
                        if (part_dmg < 1) part_dmg = 1;
                        if (part_dmg >= d->body_part_hp[part])
                            d->body_part_hp[part] = 0;
                        else
                            d->body_part_hp[part] -= (uint8_t)part_dmg;
                    }
                }
                if (damage > 0) {
                    if (damage >= d->hp)
                        d->hp = 0;
                    else
                        d->hp = (int16_t)(d->hp - damage);
                }
            }
            if (c->status_attack & STATUS_POISON) {
                d->status |= STATUS_POISON;
                if (d->poison_timer < 10) d->poison_timer = 10;
            }
            if (c->status_attack & STATUS_STUN) {
                d->status |= STATUS_STUN;
                if (d->stun_timer < 5) d->stun_timer = 5;
            }
            if (c->status_attack & STATUS_DRAIN) {
                int drain = damage > 0 ? damage / 2 : 5;
                if (drain > d->energy) d->energy = 0;
                else d->energy -= (int16_t)drain;
                if (!d->energy) d->captive_energy_fraction = 0u;
                combat_captive_sync_energy(d);
                combat_captive_resolve_disabled(gs);
            }
            if (!native_components && combat_all_droids_dead(gs)) gs->mode = STATE_GAMEOVER;
            c->cooldown = c->speed;
            cl->last_attack_damage = damage;
            cl->last_attack_target = target;
            cl->attack_occurred = true;
        } else if (!(gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active &&
                     c->captive_group_offset)) {
            int move_dx = 0, move_dy = 0;
            int dx_to_party = gs->party_x - c->x;
            int dy_to_party = gs->party_y - c->y;
            /* Captive movement is cardinal.  Choosing one axis also keeps a
             * pursuer from cutting diagonally through a blocked corner. */
            if (dx_to_party != 0 &&
                (dy_to_party == 0 || abs(dx_to_party) >= abs(dy_to_party)))
                move_dx = dx_to_party > 0 ? 1 : -1;
            else if (dy_to_party != 0)
                move_dy = dy_to_party > 0 ? 1 : -1;

            int nx = c->x + move_dx;
            int ny = c->y + move_dy;
            bool wall_blocked = (nx < 0 || nx >= MAP_WIDTH || ny < 0 || ny >= MAP_HEIGHT ||
                blocks_movement_or_sight(gs->levels[gs->current_level].cells[ny][nx].type));
            if (wall_blocked) {
                int alt_dx = 0, alt_dy = 0;
                if (move_dx != 0) alt_dy = dy_to_party > 0 ? 1 : (dy_to_party < 0 ? -1 : 1);
                else alt_dx = dx_to_party > 0 ? 1 : (dx_to_party < 0 ? -1 : 1);
                nx = c->x + alt_dx;
                ny = c->y + alt_dy;
                if (nx < 0 || nx >= MAP_WIDTH || ny < 0 || ny >= MAP_HEIGHT ||
                    blocks_movement_or_sight(gs->levels[gs->current_level].cells[ny][nx].type)) {
                    nx = c->x; ny = c->y;
                }
            }
            if (nx != c->x || ny != c->y) {
                bool blocked = nx == gs->party_x && ny == gs->party_y;
                for (int j = 0; j < creature_count && !blocked; j++) {
                    if (j != i && cl->creatures[j].active &&
                        cl->creatures[j].level == gs->current_level &&
                        cl->creatures[j].x == nx && cl->creatures[j].y == ny)
                        blocked = true;
                }
                if (!blocked) { c->x = nx; c->y = ny; }
            }
            c->cooldown = c->speed / 2;
        }
    }
}

bool combat_native_tick(CreatureList *cl, GameState *gs) {
    if (!cl || !gs || gs->game_type != GAME_CAPTIVE ||
        !gs->captive_runtime_active || gs->mode != STATE_GAME || gs->paused ||
        gs->tick % 10u != 0u) return false;
    /* The native scheduler owns bound group movement. combat_tick already
     * excludes those groups from its legacy pursuit path. */
    combat_tick(cl, gs);
    return true;
}

typedef struct {
    uint16_t encoded_damage;
    int damage;
    int range;
    bool spray;
} CombatWeaponChoice;

static bool combat_item_weapon_choice(const ItemDatabase *db, uint8_t item_id,
                                      CombatWeaponChoice *choice) {
    if (!db || !choice || !combat_is_weapon_id(item_id)) return false;
    const Item *item = item_db_get(db, item_id);
    /* Numeric IDs are only lookup keys.  A malformed database must not turn
     * an armor or tool record into a weapon merely because it occupies a
     * weapon ID slot. */
    if (!combat_item_is_weapon(item) || item->damage_min < 0 ||
        item->damage_min > UINT8_MAX ||
        item->damage_max < 0 || item->damage_max > UINT8_MAX)
        return false;
    uint8_t lo = (uint8_t)item->damage_min;
    uint8_t hi = (uint8_t)item->damage_max;
    choice->encoded_damage = (uint16_t)lo | ((uint16_t)hi << 8);
    choice->damage = (int)lo * (int)hi;
    choice->range = combat_weapon_range(item_id);
    choice->spray = item_id >= 33 && item_id <= 35;
    return choice->range > 0;
}

#define COMBAT_WEAPON_IDS_MAX (2u + CAPTIVE_COMBAT_SLOT_COUNT + CAPTIVE_CARRIED_SLOT_COUNT)

static unsigned combat_droid_weapon_ids(const GameState *gs, const Droid *d,
                                         const ItemDatabase *db, uint8_t *ids) {
    unsigned count = 0u;
    for (unsigned w = 0u; w < 2u; ++w)
        if (combat_is_weapon_id(d->weapons[w])) ids[count++] = d->weapons[w];
    if (db && gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active &&
        d->captive_components_valid) {
        for (unsigned slot = 0u; slot < CAPTIVE_COMBAT_SLOT_COUNT; ++slot) {
            uint8_t id = captive_carried_weapon_id(d->captive_components[slot]);
            if (id && !d->items[slot]) ids[count++] = id;
        }
        for (unsigned slot = 0u; slot < CAPTIVE_CARRIED_SLOT_COUNT; ++slot) {
            uint8_t id = captive_carried_weapon_id(d->captive_carried_extra[slot]);
            if (id) ids[count++] = id;
        }
    }
    return count;
}

bool combat_droid_can_fire(const GameState *gs, int droid_idx, const ItemDatabase *db) {
    if (!gs || droid_idx < 0 || droid_idx >= 4) return false;
    const Droid *d = &gs->droids[droid_idx];
    if (!combat_droid_can_act(gs, d) || d->stun_timer > 0 || d->energy < 3) return false;
    uint8_t ids[COMBAT_WEAPON_IDS_MAX];
    unsigned count = combat_droid_weapon_ids(gs, d, db, ids);
    for (unsigned i = 0u; i < count; ++i) {
        CombatWeaponChoice choice;
        if (db ? combat_item_weapon_choice(db, ids[i], &choice) : combat_weapon_range(ids[i]) > 0)
            return true;
    }
    return false;
}

bool combat_droid_attack_with_items(GameState *gs, CreatureList *cl,
                                    int droid_idx, const ItemDatabase *db) {
    /* These flags describe the current attack, not the last successful one.
     * Clear them before validation so callers cannot observe a stale kill or
     * level-up event after a miss or a non-lethal shot. */
    if (cl) {
        cl->creature_killed = false;
        cl->level_up_occurred = false;
    }
    if (!gs || !cl || droid_idx < 0 || droid_idx >= 4 ||
        gs->current_level < 0 || gs->current_level >= gs->num_levels ||
        gs->current_level >= MAX_LEVELS ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT ||
        gs->party_dir < DIR_NORTH || gs->party_dir > DIR_WEST) return false;
    int creature_count = cl->num_creatures;
    if (creature_count < 0) creature_count = 0;
    if (creature_count > MAX_CREATURES) creature_count = MAX_CREATURES;
    Droid *d = &gs->droids[droid_idx];
    if (!combat_droid_can_act(gs, d)) return false;
    if (d->stun_timer > 0) return false;

    /* Resolve carried catalogue weapons without discarding their records.
     * The additional carried bank must be usable without a manual swap. */
    uint8_t weapon_ids[COMBAT_WEAPON_IDS_MAX];
    unsigned weapon_count = combat_droid_weapon_ids(gs, d, db, weapon_ids);
    if (!weapon_count) return false;

    int fwd_x = (int[]){0,1,0,-1}[gs->party_dir];
    int fwd_y = (int[]){-1,0,1,0}[gs->party_dir];
    int attack_range = 0;
    for (unsigned w = 0u; w < weapon_count; ++w) {
        int weapon_range = 0;
        if (db) {
            CombatWeaponChoice choice;
            if (combat_item_weapon_choice(db, weapon_ids[w], &choice))
                weapon_range = choice.range;
        } else weapon_range = combat_weapon_range(weapon_ids[w]);
        if (weapon_range > attack_range) attack_range = weapon_range;
    }
    if (attack_range == 0) return false;

    Creature *target = NULL;
    int best_dist = 9999;

    for (int i = 0; i < creature_count; i++) {
        Creature *c = &cl->creatures[i];
        if (!c->active || c->level != gs->current_level ||
            (c->hp <= 0 && !combat_captive_live_zero(gs, c)) ||
            c->hp_max <= 0 ||
            c->x < 0 || c->x >= MAP_WIDTH || c->y < 0 || c->y >= MAP_HEIGHT)
            continue;

        int dx = c->x - gs->party_x;
        int dy = c->y - gs->party_y;

        int dot = dx * fwd_x + dy * fwd_y;
        if (dot <= 0) continue;
        /* Native projectiles advance one cardinal map direction. A nearby
         * off-axis actor must not intercept a shot aimed down the corridor. */
        if (gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active &&
            ((fwd_x && dy != 0) || (fwd_y && dx != 0))) continue;

        int dist = distance(c->x, c->y, gs->party_x, gs->party_y);
        if (dist < best_dist && dist <= attack_range &&
            combat_has_line_of_sight(gs, gs->party_x, gs->party_y, c->x, c->y)) {
            best_dist = dist;
            target = c;
        }
    }

    if (!target) return false;

    CombatWeaponChoice selected_weapon = {0};
    if (db) {
        bool found_weapon = false;
        for (unsigned w = 0u; w < weapon_count; ++w) {
            CombatWeaponChoice choice;
            if (!combat_item_weapon_choice(db, weapon_ids[w], &choice) ||
                best_dist > choice.range)
                continue;
            if (!found_weapon || choice.damage > selected_weapon.damage ||
                (choice.damage == selected_weapon.damage &&
                 choice.encoded_damage > selected_weapon.encoded_damage)) {
                selected_weapon = choice;
                found_weapon = true;
            }
        }
        if (!found_weapon) return false;
    }

    if (d->energy < 3) return false;
    d->energy -= 3;
    combat_captive_sync_energy(d);
    combat_captive_resolve_disabled(gs);

    /* CAPPO 93F4/93FC returns an unsigned word, including its FFFDh
     * overflow sentinel. Keep that value unsigned through damage application. */
    uint16_t dmg_word = db ? selected_weapon.encoded_damage : d->weapon_damage;
    int base_damage = captive_combat_scaled_damage(dmg_word);
    int damage = base_damage - target->defense / 2;
    if (damage < 1) damage = 1;

    if (!combat_captive_hit_actor(gs, cl, target, (uint16_t)base_damage | 1u)) {
        bool lethal = damage >= target->hp;
        target->hp = lethal ? 0u : (uint16_t)(target->hp - damage);
        if (lethal) combat_register_kill(gs, cl, target);
        else combat_captive_record_health(gs, target);
    }

    bool is_spray = db ? selected_weapon.spray : false;
    if (!db) {
        for (int w = 0; w < 2; w++) {
            uint8_t wid = d->weapons[w];
            if (wid >= 33 && wid <= 35) { is_spray = true; break; }
        }
    }
    if (is_spray) {
        for (int i = 0; i < creature_count; i++) {
            Creature *c = &cl->creatures[i];
            if (c == target || !c->active || c->level != gs->current_level ||
                (c->hp <= 0 && !combat_captive_live_zero(gs, c))) continue;
            int cdist = distance(c->x, c->y, target->x, target->y);
            if (cdist > 2) continue;
            int splash = base_damage / 3 - c->defense / 4;
            if (splash < 1) splash = 1;
            if (combat_captive_hit_actor(gs, cl, c, (uint16_t)(base_damage / 3) | 1u))
                continue;
            if (splash >= c->hp) {
                c->hp = 0;
                combat_register_kill(gs, cl, c);
            } else {
                c->hp = (uint16_t)(c->hp - splash);
                combat_captive_record_health(gs, c);
            }
        }
    }

    return true;
}

bool combat_droid_attack(GameState *gs, CreatureList *cl, int droid_idx) {
    return combat_droid_attack_with_items(gs, cl, droid_idx, NULL);
}

void combat_interact(GameState *gs, const void *item_db_ptr) {
    if (!gs || gs->current_level < 0 || gs->current_level >= gs->num_levels ||
        gs->current_level >= MAX_LEVELS ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT ||
        gs->party_dir < DIR_NORTH || gs->party_dir > DIR_WEST) return;
    const ItemDatabase *idb = (const ItemDatabase *)item_db_ptr;
    int fwd_x = (int[]){0,1,0,-1}[gs->party_dir];
    int fwd_y = (int[]){-1,0,1,0}[gs->party_dir];
    int tx = gs->party_x + fwd_x;
    int ty = gs->party_y + fwd_y;

    if (tx < 0 || tx >= MAP_WIDTH || ty < 0 || ty >= MAP_HEIGHT) return;

    DungeonLevel *lvl = &gs->levels[gs->current_level];
    MapCell *cell = &lvl->cells[ty][tx];

    switch (cell->type) {
        case CELL_DOOR:
            /* GM's 0x22 door translator stores its four orientations as
             * unmarked output codes 0x10..0x13. CAPPO's cell dispatcher only
             * accepts the interaction when (cell_code - facing) & 3 == 0. */
            if (gs->game_type == GAME_CAPTIVE &&
                captive_is_door_code(cell->captive_code) &&
                captive_raw_direction(gs->party_dir) != (cell->captive_code & 0x03u))
                break;
            cell->type = CELL_FLOOR;
            break;
        case CELL_DOOR_LOCKED:
            if (idb) {
                for (int di = 0; di < 4; di++) {
                    for (int si = 0; si < 10; si++) {
                        if (gs->droids[di].items[si] != 0) {
                            const Item *ki = item_db_get(idb, gs->droids[di].items[si]);
                            if (ki && ki->category == ITEM_KEY) {
                                gs->droids[di].items[si] = 0;
                                cell->type = CELL_FLOOR;
                                return;
                            }
                        }
                    }
                }
            }
            break;
        case CELL_GENERATOR:
            cell->type = CELL_FLOOR;
            if (gs->generators_destroyed < INT_MAX)
                gs->generators_destroyed++;
            if (gs->generators_destroyed >= gs->generators_total)
                game_state_complete_mission(gs);
            break;
        case CELL_TERMINAL:
            gs->mode = STATE_TERMINAL;
            break;
        default:
            break;
    }
}
