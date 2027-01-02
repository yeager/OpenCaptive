#ifndef LIBERATION_MODULES_H
#define LIBERATION_MODULES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Runs the self-contained generator modules from the player's own verified
 * copy of Liberation in a small 68000 interpreter: PlotGen (missions, names,
 * clues and newspapers), BuildingGen (interiors) and the name generator
 * inside the game executable. Nothing from those files is stored here. */
typedef struct LiberationModules LiberationModules;

typedef struct { const uint8_t *data; size_t size; } LiberationModuleFile;

typedef struct {
    LiberationModuleFile game;          /* CaptiveII, packed or not */
    LiberationModuleFile plot_gen;
    LiberationModuleFile plot_text;     /* decoded PGE.txt */
    LiberationModuleFile building_gen;  /* optional */
} LiberationModuleFiles;

#define LIBERATION_PLOT_BYTES 0x4000

/* NULL when a file is damaged or the name generator cannot be found. */
LiberationModules *liberation_modules_open(const LiberationModuleFiles *files);
void liberation_modules_close(LiberationModules *modules);

/* kind: 0 city, 1-3 person by origin, 4 shop, 5 bar, 6 office, 7 factory,
 * 8 street. subtype receives the trade number of a business. */
bool liberation_modules_name(LiberationModules *modules, unsigned kind,
                             uint16_t seed, char *out, size_t size,
                             unsigned *subtype);

/* Writes the mission's plot: two building lists, a short one for the easy
 * game and a long one for the hard game, and the text that goes with the
 * chosen difficulty. */
bool liberation_modules_plot(LiberationModules *modules, uint16_t mission,
                             bool hard,
                             uint8_t out[LIBERATION_PLOT_BYTES]);

#endif
