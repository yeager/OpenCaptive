#ifndef CAPTIVE_ACTOR_H
#define CAPTIVE_ACTOR_H

#include "combat.h"
#include "creature_stats.h"
#include "captive_dungeon_schedule.h"
#include <string.h>

/* Compact the schedule and relocate every bound actor in one transaction. */
bool combat_remove_captive_instance(CreatureList *actors, CaptiveDungeonSchedule *schedule,
    uint16_t offset, uint16_t instance, uint16_t position);
bool combat_rebind_captive_actors(CreatureList *actors, const CaptiveDungeonSchedule *before,
    const CaptiveDungeonSchedule *after);

static inline void init_captive_actor(Creature *creature, uint8_t species, uint16_t hp,
    int x, int y, int level, uint16_t offset, uint16_t instance) {
    memset(creature, 0, sizeof(*creature));
    creature->captive_group_offset = offset;
    creature->captive_group_instance = instance;
    creature->type = (CreatureType)species;
    creature->hp = creature->hp_max = (int16_t)hp;
    creature->speed = creature_types[species - 1u].speed;
    creature->x = x;
    creature->y = y;
    creature->level = level;
    creature->active = true;
    /* Compatibility attack stats, pending recovery of CAPPO's attack records. */
    int category = creature_types[species - 1u].category;
    int base = 2 + category + level;
    if (base > 20) base = 20;
    int low = (base >> 1) | 1;
    creature->damage_min = (int16_t)(low * base);
    creature->damage_max = (int16_t)(low * base + base);
    creature->defense = (int16_t)(category * 2 + level);
    creature->range = (uint8_t)(category >= 4 ? category : 1 + category / 3);
}

#endif
