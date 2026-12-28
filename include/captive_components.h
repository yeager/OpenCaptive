#ifndef CAPTIVE_COMPONENTS_H
#define CAPTIVE_COMPONENTS_H

#include "game_state.h"
#include <stddef.h>

/* Configure only with the authenticated local CAPPO load module. */
bool combat_captive_configure_components(const uint8_t *module, size_t size);
bool combat_captive_components_ready(void);
bool combat_captive_damage_component(Droid *droid, unsigned start, uint16_t damage);
void combat_captive_sync_energy(Droid *droid);
/* Resolve a newly disabled droid at the party's current map position. */
void combat_captive_resolve_disabled(GameState *gs);

#endif
