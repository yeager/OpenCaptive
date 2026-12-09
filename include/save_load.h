#ifndef SAVE_LOAD_H
#define SAVE_LOAD_H

#include "game_state.h"
#include "combat.h"
#include "puzzle.h"
#include "save_thumbnail.h"

bool save_game(const GameState *gs, const CreatureList *creatures,
               const PuzzleList *puzzles, const char *path);
bool load_game(GameState *gs, CreatureList *creatures, PuzzleList *puzzles,
               const char *path);
/* Check whether the file header describes a Captive dungeon save that the
 * loader can attempt to restore, without generating its map. */
bool save_game_is_captive_dungeon(const char *path);

#endif
