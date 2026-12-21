#ifndef CAPTIVE_IRIS_H
#define CAPTIVE_IRIS_H

#include "game_state.h"
#include <stdbool.h>

/* Mark a validated GM iris cell as locked. Opening requires a separately
 * verified button sequence. */
bool captive_iris_mark_locked(MapCell *cell);

/* Activate indexed GM iris records with matching provenance. Existing input
 * and open states are preserved. Returns the number of matching panels. */
unsigned captive_iris_mark_level(DungeonLevel *level);

bool captive_iris_is_locked(CellType type);
bool captive_iris_is_open(CellType type);
/* Number of distinct buttons currently recorded, including an incorrect
 * sequence. This does not indicate whether the sequence is correct. */
unsigned captive_iris_pressed_count(CellType type);
/* Return the set of pressed corners without revealing the combination order. */
unsigned captive_iris_pressed_mask(const MapCell *cell);
/* CAPPO 7A5A..7AA1 maps canvas coordinates to the four panel corners. */
bool captive_iris_corner_at(int x, int y, unsigned *corner);
/* Inclusive canvas bounds for a corner, ordered left, right, top, bottom. */
bool captive_iris_corner_bounds(unsigned corner, int bounds[4]);

/* Decode the five-bit combination index stored in a CAPPO iris record.
 * The index is split between bits 12..15 and bit 0 of the record word. */
bool captive_iris_sequence_from_record(uint16_t record, uint8_t sequence[4]);
/* Plan the remaining presses for a locked panel. An incorrect partial
 * sequence starts with a repeated button to clear the panel. */
bool captive_iris_input_sequence(const MapCell *cell, uint8_t corners[5], unsigned *count);
/* Restore a panel's code index and partial input from CAPPO's record word. */
bool captive_iris_restore_record(MapCell *cell, uint16_t record, bool open);

/* corner order is the original game's row-major button numbering:
 * top-left=0, top-right=1, bottom-left=2, bottom-right=3. The Mission 0001
 * code is TL, BL, TR, BR. The panel must have a valid imported index. */
bool captive_iris_press(MapCell *cell, unsigned corner);

/* Apply a supplied four-corner permutation. The caller must provide the
 * sequence associated with this iris. Progress remains encoded in CellType. */
bool captive_iris_press_code(MapCell *cell, unsigned corner,
                             const uint8_t sequence[4]);

/* Apply CAPPO's passage redraw record when a live panel opens or closes. */
void captive_iris_apply_open(MapCell *cell, CaptiveStepRecords *records, uint16_t position);

/* Test whether the adjacent iris can be opened and traversed after its
 * animation. The map and passage records are restored before returning. */
bool captive_iris_can_open_for_step(GameState *gs, int dx, int dy);

/* Apply a panel input to the current level without closing the iris around
 * the party. An occupied iris must remain passable for saving and movement. */
bool captive_iris_press_at(GameState *gs, int x, int y, unsigned corner);
bool captive_iris_press_code_at(GameState *gs, int x, int y, unsigned corner,
                                const uint8_t sequence[4]);

#endif
