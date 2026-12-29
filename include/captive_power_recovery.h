#ifndef CAPTIVE_POWER_RECOVERY_H
#define CAPTIVE_POWER_RECOVERY_H

#include "game_state.h"
#include "inventory.h"

/* Find a usable battery in party order for the depleted-power prompt. */
/* Slots 0..9 are inventory entries. Slot 10+n addresses carried_extra[n]. */
bool game_state_captive_power_recovery_target(const GameState *gs,
    const ItemDatabase *db, int *droid, int *slot);

#endif
