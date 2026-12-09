#ifndef CAPTIVE_IRIS_H
#define CAPTIVE_IRIS_H

#include "game_state.h"
#include <stdbool.h>

/* Mark the authenticated Mission 0001 iris cell after the native LAND gate
 * has validated the full GM map and the observed first-base coordinates. */
bool captive_iris_mark_first_base(MapCell *cell);

bool captive_iris_is_locked(CellType type);
bool captive_iris_is_open(CellType type);

/* corner order is the original game's row-major button numbering:
 * top-left=0, top-right=1, bottom-left=2, bottom-right=3. The Mission 0001
 * code is TL, BL, TR, BR. */
bool captive_iris_press(MapCell *cell, unsigned corner);

#endif
