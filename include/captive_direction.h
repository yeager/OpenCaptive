#ifndef CAPTIVE_DIRECTION_H
#define CAPTIVE_DIRECTION_H

#include "game_state.h"

/* CAPPO's raw direction 1 steps toward decreasing map X, and 3 toward
 * increasing X. Native Direction uses increasing X for east. */
static inline unsigned captive_raw_direction(Direction native) {
    return ((unsigned)(-(int)native)) & 3u;
}

/* CAPPO masks the runtime marker before dispatching ordinary doors. */
static inline bool captive_is_door_code(uint8_t code) {
    return (code & 0x7Cu) == 0x10u;
}

static inline bool captive_is_open_door_code(uint8_t code) {
    return (code & 0x7Cu) == 0x14u;
}

/* The conversion is its own inverse. Keep raw decoder fields unchanged. */
static inline Direction captive_native_direction(unsigned raw) {
    return (Direction)((0u - raw) & 3u);
}

#endif
