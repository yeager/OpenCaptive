#ifndef CAPTIVE_MAP_ROUTE_H
#define CAPTIVE_MAP_ROUTE_H

#include "game_state.h"

/* Find a route through currently visible cells. Openable doors may be crossed.
 * The output marks the cells to enter, including linked passage endpoints. */
bool captive_map_route(const GameState *gs, const bool *visible,
                       bool route[MAP_HEIGHT][MAP_WIDTH]);

#endif
