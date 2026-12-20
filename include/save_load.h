#ifndef SAVE_LOAD_H
#define SAVE_LOAD_H

#include "game_state.h"
#include "combat.h"
#include "puzzle.h"
#include "save_thumbnail.h"

bool save_game(const GameState *gs, const CreatureList *creatures,
               const PuzzleList *puzzles, const char *path);
bool save_game_with_thumbnail(const GameState *gs, const CreatureList *creatures,
                              const PuzzleList *puzzles, const char *path,
                              const uint32_t *framebuffer, int width, int height);
bool load_game(GameState *gs, CreatureList *creatures, PuzzleList *puzzles,
               const char *path);
typedef struct {
    int mission, level, party_x, party_y;
    GameStateMode mode;
    bool has_dungeon;
} CaptiveSaveSummary;

/* Read metadata only after validating the complete save. The output is
 * unchanged when validation fails. */
bool save_game_captive_summary(const char *path, CaptiveSaveSummary *summary);

/* Validate a complete Captive save, including navigation checkpoints. */
bool save_game_is_captive(const char *path);
/* Validate a complete save containing a dungeon. */
bool save_game_is_captive_dungeon(const char *path);

#endif
