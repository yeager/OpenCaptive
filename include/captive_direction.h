#ifndef CAPTIVE_DIRECTION_H
#define CAPTIVE_DIRECTION_H

#include "game_state.h"

/* CAPPO's raw direction 1 steps toward decreasing map X, and 3 toward
 * increasing X. Native Direction uses increasing X for east. */
static inline unsigned captive_raw_direction(Direction native) {
    return ((unsigned)(-(int)native)) & 3u;
}

#endif
