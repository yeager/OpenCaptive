#ifndef CAPTIVE_COMPONENTS_H
#define CAPTIVE_COMPONENTS_H

#include "game_state.h"
#include <stddef.h>

/* Configure only with the authenticated local CAPPO load module. */
bool combat_captive_configure_components(const uint8_t *module, size_t size);
bool combat_captive_components_ready(void);
typedef bool (*CaptivePassageRedraw)(GameState *gs, uint8_t source, uint8_t selector);
void combat_captive_set_passage_redraw(CaptivePassageRedraw redraw);
typedef bool (*CaptiveDropTables)(const GameState *gs, uint8_t quadrant[16], uint16_t directions[8]);
void combat_captive_set_drop_tables(CaptiveDropTables tables);
bool combat_captive_damage_component(Droid *droid, unsigned start, uint16_t damage);
/* Apply 8C3D. The pending variant carries DS:92AE between droid hits. */
bool combat_captive_apply_component_hit(Droid *droid, uint16_t strength,
    uint16_t *random, const uint8_t scratch[16]);
bool combat_captive_apply_component_hit_pending(Droid *droid, uint16_t strength,
    uint16_t *random, const uint8_t scratch[16], bool *forced_disable);
bool combat_captive_apply_component_hit_source(Droid *droid, uint16_t strength,
    uint16_t *random, const uint8_t scratch[16], bool *forced_disable,
    uint8_t source_type, uint8_t source_variant);
void combat_captive_sync_energy(Droid *droid);
/* Update the packed energy record without triggering the 8D69 damage check. */
void combat_captive_store_energy(Droid *droid);
/* Apply the CAPPO 7F42 movement drain to an initialized droid. */
bool combat_captive_move_energy(Droid *droid);
/* Resolve 7EED when the party's carried weight has a native representation. */
bool combat_captive_movement_delay(const GameState *gs, unsigned *delay);
/* Apply CAPPO's energy values when an inventory record is installed or fixed. */
bool combat_captive_apply_component_energy(Droid *droid, const uint8_t raw[4]);
/* Prepare a copy of an energy record for transfer using its owner's live energy. */
bool combat_captive_prepare_energy_transfer(const Droid *droid, uint8_t raw[4]);
void combat_captive_refresh_component_energy(Droid *droid);
/* Place one carried native component at the party position. Failure leaves
 * the inventory record intact. */
bool combat_captive_drop_inventory_component(GameState *gs, unsigned droid, unsigned slot);
bool combat_captive_drop_carried_extra(GameState *gs, unsigned droid, unsigned slot);
/* Resolve a newly disabled droid at the party's current map position. */
void combat_captive_resolve_disabled(GameState *gs);

#endif
