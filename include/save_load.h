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
/* Validate a complete Captive save, including navigation checkpoints. */
bool save_game_is_captive(const char *path);
/* Validate a complete save containing a dungeon. */
bool save_game_is_captive_dungeon(const char *path);

#endif
