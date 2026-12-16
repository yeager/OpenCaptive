#ifndef CAPTIVE_IRIS_H
#define CAPTIVE_IRIS_H

#include "game_state.h"
#include <stdbool.h>

/* Mark a validated GM iris cell as locked. Opening requires a separately
 * verified button sequence. */
bool captive_iris_mark_locked(MapCell *cell);

bool captive_iris_is_locked(CellType type);
bool captive_iris_is_open(CellType type);

/* corner order is the original game's row-major button numbering:
 * top-left=0, top-right=1, bottom-left=2, bottom-right=3. The Mission 0001
 * code is TL, BL, TR, BR. */
bool captive_iris_press(MapCell *cell, unsigned corner);

/* Apply a panel input to the current level without closing the iris around
 * the party. An occupied iris must remain passable for saving and movement. */
bool captive_iris_press_at(GameState *gs, int x, int y, unsigned corner);

#endif
