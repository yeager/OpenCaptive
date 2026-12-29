#include "captive_actor.h"
#include "xp_level.h"
#include "captive_combat_math.h"

#include <limits.h>

void combat_apply_kill_xp(GameState *gs, CreatureList *cl, Droid *recipient,
                          uint32_t new_xp) {
    uint32_t old_xp = recipient->xp;
    recipient->xp = new_xp;
    if (xp_to_display_level(new_xp) <= xp_to_display_level(old_xp)) return;
    if (recipient->hp_max > 0) {
        recipient->hp_max = (recipient->hp_max > INT16_MAX - 10) ?
            INT16_MAX : (int16_t)(recipient->hp_max + 10);
        recipient->hp = recipient->hp_max;
    }
    recipient->energy_max = (recipient->energy_max > INT16_MAX - 5) ?
        INT16_MAX : (int16_t)(recipient->energy_max + 5);
    recipient->energy = recipient->energy_max;
    recipient->captive_energy_fraction = 0u;
    combat_captive_sync_energy(recipient);
    combat_captive_resolve_disabled(gs);
    if (cl) cl->level_up_occurred = true;
}
#include <limits.h>

bool combat_rebind_captive_actors(CreatureList *actors, const CaptiveDungeonSchedule *before,
    const CaptiveDungeonSchedule *after) {
    if (!actors || !before || !after || !before->valid || !after->valid ||
        actors->num_creatures < 0 || actors->num_creatures > MAX_CREATURES) return false;
    CreatureList staged = *actors;
    for (int i = 0; i < staged.num_creatures; ++i) {
        Creature *actor = &staged.creatures[i];
        if (!actor->captive_group_offset) continue;
        uint8_t species;
        if (!captive_dungeon_schedule_instance_species(before, actor->captive_group_offset,
                actor->captive_group_instance, &species) || species != (unsigned)actor->type)
            return false;
        size_t block = ((size_t)actor->captive_group_offset - CAPTIVE_DUNGEON_RECORD_START) / 8u
                     + 1u + actor->captive_group_instance;
        if (block >= (before->size - 4u) / 8u) return false;
        uint16_t origin = before->origin_blocks[block];
        size_t found = SIZE_MAX;
        for (size_t j = 0u; j < (after->size - 4u) / 8u; ++j)
            if (after->origin_blocks[j] == origin) { found = j; break; }
        if (found == SIZE_MAX) {
            actor->active = false;
            actor->hp = actor->respawn_timer = 0;
            actor->captive_group_offset = actor->captive_group_instance = 0u;
            continue;
        }
        bool resolved = false;
        for (size_t at = 0u; at + 4u < after->size;) {
            unsigned length = after->records[at + 2u] | ((unsigned)after->records[at + 3u] << 8u);
            if (length & 0x8000u) break;
            size_t first = at / 8u + 1u, end = (at + length) / 8u;
            if (found >= first && found < end) {
                uint16_t offset = (uint16_t)(CAPTIVE_DUNGEON_RECORD_START + at);
                uint16_t instance = (uint16_t)(found - first);
                if (!captive_dungeon_schedule_instance_species(after, offset, instance, &species) ||
                    species != (unsigned)actor->type) return false;
                actor->captive_group_offset = offset;
                actor->captive_group_instance = instance;
                resolved = true;
                break;
            }
            at += length;
        }
        if (!resolved) return false;
    }
    *actors = staged;
    return true;
}

bool combat_remove_captive_instance(CreatureList *actors, CaptiveDungeonSchedule *schedule,
    uint16_t offset, uint16_t instance, uint16_t position) {
    if (!actors || !schedule || actors->num_creatures < 0 ||
        actors->num_creatures > MAX_CREATURES) return false;
    for (int i = 0; i < actors->num_creatures; ++i) {
        const Creature *actor = &actors->creatures[i];
        uint8_t species;
        if (actor->captive_group_offset &&
            (!captive_dungeon_schedule_instance_species(schedule, actor->captive_group_offset,
                actor->captive_group_instance, &species) || species != (unsigned)actor->type))
            return false;
    }
    CaptiveGroupRemoval removal;
    if (!captive_dungeon_schedule_remove_instance(schedule, offset, instance, position, &removal))
        return false;
    size_t removed_at = CAPTIVE_DUNGEON_RECORD_START + removal.removed_at;
    for (int i = 0; i < actors->num_creatures; ++i) {
        Creature *actor = &actors->creatures[i];
        if (!actor->captive_group_offset) continue;
        if (actor->captive_group_offset == offset) {
            if (actor->captive_group_instance == instance) {
                actor->active = false;
                actor->hp = 0;
                actor->captive_group_offset = actor->captive_group_instance = 0u;
            } else if (actor->captive_group_instance > instance) {
                --actor->captive_group_instance;
            }
        } else if (actor->captive_group_offset > removed_at) {
            actor->captive_group_offset = (uint16_t)(actor->captive_group_offset - removal.removed_bytes);
        }
    }
    return true;
}

bool combat_materialize_captive_group(CreatureList *cl,
    const CaptiveDungeonSchedule *schedule, uint16_t offset) {
    CaptiveGmSpawnGroup group;
    uint8_t first;
    if (!cl || cl->num_creatures < 0 || cl->num_creatures > MAX_CREATURES ||
        !captive_dungeon_schedule_group_at(schedule, offset, &group, &first)) return false;
    int x = group.packed_position & 255u, y = group.packed_position >> 8u;
    if (x >= MAP_WIDTH || y >= MAP_HEIGHT) return false;
    bool present[511u] = {false};
    uint8_t retired[511u];
    if (group.instance_count > sizeof(present) / sizeof(present[0])) return false;
    if (!captive_dungeon_schedule_retired_instances(schedule, offset, retired, sizeof(retired)))
        return false;
    for (int i = 0; i < cl->num_creatures; ++i) {
        const Creature *actor = &cl->creatures[i];
        if (actor->captive_group_offset != offset) continue;
        uint16_t instance = actor->captive_group_instance, hp;
        uint8_t species;
        if (instance >= group.instance_count || present[instance] ||
            !captive_dungeon_schedule_instance_stats(schedule, offset, instance, &species, &hp) ||
            species != (unsigned)actor->type ||
            (actor->active && (actor->level != 0 || actor->x != x || actor->y != y))) return false;
        present[instance] = true;
    }
    /* Preflight capacity and all records before modifying the list. */
    size_t needed = 0u;
    for (uint16_t i = 0u; i < group.instance_count; ++i) {
        uint8_t species;
        uint16_t hp, initial_hp;
        if (!captive_dungeon_schedule_instance_stats(schedule, offset, i, &species, &hp) ||
            !captive_dungeon_schedule_initial_health(schedule, offset, i, &initial_hp))
            return false;
        if (!present[i] && species >= 1u && species <= CREATURE_TYPE_COUNT &&
            !retired[i] && (hp > 0u || initial_hp > 0u)) ++needed;
    }
    /* Native deaths retire their binding without a respawn timer. Reuse
     * those entries so a long dungeon session cannot exhaust the actor list
     * merely by killing and materializing groups repeatedly. */
    size_t reusable = 0u;
    for (int i = 0; i < cl->num_creatures; ++i) {
        const Creature *actor = &cl->creatures[i];
        if (!actor->active && !actor->hp && !actor->respawn_timer &&
            !actor->captive_group_offset) ++reusable;
    }
    if (needed > reusable + (size_t)(MAX_CREATURES - cl->num_creatures)) return false;
    if (needed) {
        for (int i = 0; i < cl->num_creatures; ++i) {
            const Creature *actor = &cl->creatures[i];
            if (!actor->active || actor->level != 0 || actor->x != x || actor->y != y ||
                actor->captive_group_offset == offset) continue;
            CaptiveGmSpawnGroup other;
            uint8_t species;
            if (!actor->captive_group_offset ||
                !captive_dungeon_schedule_group_at(schedule, actor->captive_group_offset,
                    &other, &species) || other.packed_position != group.packed_position ||
                !captive_dungeon_schedule_instance_species(schedule, actor->captive_group_offset,
                    actor->captive_group_instance, &species) || species != (unsigned)actor->type)
                return false;
        }
    }
    int reuse_index = 0;
    for (uint16_t i = 0u; i < group.instance_count; ++i) {
        uint8_t species;
        uint16_t hp, initial_hp;
        if (!captive_dungeon_schedule_instance_stats(schedule, offset, i, &species, &hp) ||
            !captive_dungeon_schedule_initial_health(schedule, offset, i, &initial_hp))
            return false;
        if (present[i] || species < 1u || species > CREATURE_TYPE_COUNT ||
            retired[i] || (!hp && !initial_hp)) continue;
        while (reuse_index < cl->num_creatures) {
            const Creature *old = &cl->creatures[reuse_index];
            if (!old->active && !old->hp && !old->respawn_timer &&
                !old->captive_group_offset) break;
            ++reuse_index;
        }
        Creature *actor = reuse_index < cl->num_creatures
            ? &cl->creatures[reuse_index++] : &cl->creatures[cl->num_creatures++];
        init_captive_actor(actor, species, hp, x, y, 0, offset, i);
        if (initial_hp >= hp) actor->hp_max = initial_hp;
    }
    return true;
}

/* 8933 calls 8C3D for each matching active droid. All writes here are
 * staged by the scan, including the component random stream. */
bool captive_placement_party_hit(void *context, uint8_t selector, uint16_t damage_word,
    uint8_t source_type, uint8_t source_variant, CaptiveDeathRewards *rewards) {
    CaptivePlacementPartyHit *hit = context;
    uint8_t order[4], matches;
    const size_t scratch = 0x0e3fu * 16u + 0xa4c5u;
    if (!hit || !hit->module || !hit->party || !hit->runtime || !rewards ||
        !captive_cappo_party_selection(hit->module, hit->module_size,
            hit->party->facing, hit->party->order, selector, hit->party->inactive_mask,
            order, &matches)) return false;
    unsigned count = 0u;
    for (unsigned i = 0u; i < 4u; ++i) if (matches & (1u << i)) ++count;
    if (!count) return false;
    uint16_t strength = captive_combat_party_strength(damage_word, count);
    for (unsigned i = 0u; i < 4u; ++i) {
        if (!(matches & (1u << i))) continue;
        Droid *d = &hit->droids[i];
        d->xp = rewards->party[i].xp;
        size_t block = scratch + captive_combat_scratch_offset(source_type, source_variant);
        if (block > hit->module_size || hit->module_size - block < 16u ||
            !combat_captive_apply_component_hit_source(d, strength,
                &hit->runtime->combat_random, hit->module + block,
                &hit->runtime->forced_component_disable, source_type, source_variant)) return false;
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
void captive_placement_commit_party(GameState *gs, const CaptivePlacementPartyHit *hit,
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
    /* Forced component transfers can also occur while a droid stays active. */
    if (newly_disabled || gs->droids[0].captive_pending_drop_mask ||
        gs->droids[1].captive_pending_drop_mask || gs->droids[2].captive_pending_drop_mask ||
        gs->droids[3].captive_pending_drop_mask) combat_captive_resolve_disabled(gs);
}
