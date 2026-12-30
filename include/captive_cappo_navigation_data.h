#ifndef CAPTIVE_CAPPO_NAVIGATION_DATA_H
#define CAPTIVE_CAPPO_NAVIGATION_DATA_H

#include "captive_dos_map.h"
#include "captive_navigation.h"
#include "captive_navigation_points.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CAPTIVE_CAPPO_NAV_GLYPH_COUNT 37u
#define CAPTIVE_CAPPO_TRANSIT_STEP_THRESHOLD_COUNT \
    CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT

typedef struct {
    uint16_t direction_thresholds[
        CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT];
    /* CAPPO indexes this 64-word sine table in the phase-6 orbit handler.
     * The direction quantizer uses its initial threshold subset. */
    uint16_t orbit_table[CAPTIVE_NAVIGATION_ORBIT_TABLE_COUNT];
    uint16_t step_thresholds[CAPTIVE_CAPPO_TRANSIT_STEP_THRESHOLD_COUNT];
} CaptiveCappoTransitTables;

typedef struct {
    uint32_t current_8_8;
    uint32_t maximum_8_8;
} CaptiveCappoStartingEnergy;

#define CAPTIVE_CAPPO_REVEAL_STYLE_MAX_POINTS 32u
typedef struct {
    size_t point_count;
    CaptiveNavigationPoint points[CAPTIVE_CAPPO_REVEAL_STYLE_MAX_POINTS];
} CaptiveCappoRevealStyle;

/* Decode DCF7's polyline offsets from the authenticated local load module. */
bool captive_cappo_reveal_style_from_module(const uint8_t *module, size_t size,
    CaptiveCappoRevealStyle *style);

typedef struct {
    CaptiveNavigationPoint ship;
    CaptiveNavigationPoint target[8];
    CaptiveNavigationPoint ship_outline[11];
    CaptiveNavigationPoint landing_outline[14];
    uint16_t rotation[CAPTIVE_NAVIGATION_ORBIT_TABLE_COUNT];
    uint8_t palette_index;
    bool outline_valid;
    bool landing_outline_valid;
    bool valid;
} CaptiveCappoFlightStyle;

/* CFDE draws the ship and, during phases 1 and 2, the target from C532/C536. */
bool captive_cappo_flight_style_from_module(const uint8_t *module, size_t size,
    CaptiveCappoFlightStyle *style);

/* Decode the four initial energy pairs from the authenticated local EXE.
 * Values retain CAPPO's eight fractional bits. */
bool captive_cappo_starting_energy_from_exe(
    const uint8_t *packed_exe, size_t packed_size,
    CaptiveCappoStartingEnergy energy[4]);

/* Read 49C8/4B42's starting inventory records from the authenticated load
 * module. These are native packed records, independent of UI item IDs. */
bool captive_cappo_starting_components_from_module(
    const uint8_t *module, size_t size, uint8_t components[4][10][4]);

/* D710's fixed label and D29B's fractional dot advance. */
typedef struct {
    char text[16];
    uint32_t advance_16_16;
    int16_t offset_x, offset_y;
    uint8_t palette_index;
    bool square;
    bool valid;
} CaptiveCappoFixedLabel;
typedef CaptiveCappoFixedLabel CaptiveCappoScale5Label;

bool captive_cappo_scale5_label_from_exe(
    const uint8_t *packed_exe, size_t packed_size, CaptiveCappoScale5Label *label);
bool captive_cappo_scale4_label_from_exe(
    const uint8_t *packed_exe, size_t packed_size, CaptiveCappoFixedLabel *label);

bool captive_cappo_label_tables_from_exe(
    const uint8_t *packed_exe, size_t packed_size,
    CaptiveNavigationLabelTables *tables);

typedef struct {
    char glyph;
    bool valid;
    size_t point_count;
    CaptiveDosNavigationPoint points[CAPTIVE_DOS_NAV_GLYPH_POINT_MAX];
} CaptiveCappoNavigationGlyph;

/* Scale-2 D710 labels use different drawing styles for the two point sets. */
typedef struct {
    CaptiveNavigationLabelTables tables;
    CaptiveCappoNavigationGlyph glyphs[CAPTIVE_CAPPO_NAV_GLYPH_COUNT];
    /* D21E uses styles 0, 2 and 4. Style 4 is in glyphs above. */
    CaptiveCappoNavigationGlyph coordinate_glyphs[2][CAPTIVE_CAPPO_NAV_GLYPH_COUNT];
    uint32_t coordinate_advance[3];
    char mission_title[32];
    bool coordinate_valid;
    uint32_t advance[2];
    uint16_t center_scale[2];
    int16_t offset_y[2];
    uint8_t palette_index;
    uint8_t point_palette[2];
    bool valid;
} CaptiveCappoNavigationLabels;

bool captive_cappo_navigation_labels_from_exe(
    const uint8_t *packed_exe, size_t packed_size,
    CaptiveCappoNavigationLabels *labels);

/* Read the authentic navigation seed and B-point displacement vectors from
 * the player's local CAPPO.EXE v1.06. The executable is unpacked in memory;
 * no executable or extracted data is written to disk. */
bool captive_cappo_navigation_data_from_exe(
    const uint8_t *packed_exe, size_t packed_size, uint16_t *seed,
    CaptiveNavigationPoint b_displacements[
        CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT]);

/* Copy the authenticated LZEXE load module into caller-owned memory. This is
 * intended for read-only analysis tools; gameplay decoders keep using the
 * in-memory accessors above and do not write extracted game data to disk. */
bool captive_cappo_load_module_from_exe(const uint8_t *packed_exe,
                                        size_t packed_size,
                                        uint8_t **module,
                                        size_t *module_size);

/* Permanent CAPPO holomap drawing parameters from the same authenticated
 * load module. These are static inputs; live marker metadata and view state
 * still come from the mission runtime. */
bool captive_cappo_navigation_render_data_from_exe(
    const uint8_t *packed_exe, size_t packed_size,
    CaptiveDosNavigationCallbacks *set_a_callbacks,
    CaptiveDosNavigationCallbacks *set_b_callbacks,
    uint8_t pixel_masks[8],
    CaptiveDosNavigationRelativePoint eight_point_pattern[8],
    uint16_t six_point_pattern[CAPTIVE_DOS_NAV_SIX_POINT_PATTERN_COUNT],
    uint16_t symmetric_patterns[CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_SET_COUNT]
                              [CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_MAX_COUNT]);

/* Read CAPPO's direction and movement thresholds from the authenticated local
 * EXE in memory. The original words are not persisted or copied into source. */
bool captive_cappo_navigation_transit_tables_from_exe(
    const uint8_t *packed_exe, size_t packed_size,
    CaptiveCappoTransitTables *tables);

/* Decode CAPPO's original vector alphabet directly from the authenticated
 * local EXE in memory. style_offset is the runtime DS:C446 selector captured
 * from CAPPO; no extracted vectors or executable bytes are written to disk. */
bool captive_cappo_navigation_glyphs_from_exe(
    const uint8_t *packed_exe, size_t packed_size, uint16_t style_offset,
    CaptiveCappoNavigationGlyph glyphs[CAPTIVE_CAPPO_NAV_GLYPH_COUNT]);

#endif
