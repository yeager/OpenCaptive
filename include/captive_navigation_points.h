#ifndef CAPTIVE_NAVIGATION_POINTS_H
#define CAPTIVE_NAVIGATION_POINTS_H

#include <stdbool.h>
#include <stdint.h>

#define CAPTIVE_NAVIGATION_POINT_A_COUNT 50u
#define CAPTIVE_NAVIGATION_POINT_B_COUNT 100u
#define CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT 8u
#define CAPTIVE_NAVIGATION_POINT_COUNT (CAPTIVE_NAVIGATION_POINT_A_COUNT + CAPTIVE_NAVIGATION_POINT_B_COUNT)

typedef struct {
    int16_t x;
    int16_t y;
} CaptiveNavigationPoint;

typedef struct {
    uint8_t marker_x;
    uint8_t marker_y;
    uint8_t flags;
    uint8_t type;
} CaptiveNavigationPointMetadata;

typedef struct {
    CaptiveNavigationPoint set_a[CAPTIVE_NAVIGATION_POINT_A_COUNT];
    CaptiveNavigationPoint set_b[CAPTIVE_NAVIGATION_POINT_B_COUNT];
    CaptiveNavigationPointMetadata metadata_a[
        CAPTIVE_NAVIGATION_POINT_A_COUNT];
    CaptiveNavigationPointMetadata metadata_b[
        CAPTIVE_NAVIGATION_POINT_B_COUNT];
    /* CAPPO searches index zero first, but treats it as no selection. */
    CaptiveNavigationPoint reserved;
    bool reserved_valid;
} CaptiveNavigationPointSets;

/* Point coordinates are generated from the map's original seed. Return
 * dispatch can subsequently change the navigation seed and point flags. */
typedef struct {
    uint8_t valid;
    uint16_t map_seed;
    uint8_t flags[CAPTIVE_NAVIGATION_POINT_COUNT];
} CaptiveNavigationPointSnapshot;

/* Compare immutable coordinates and marker identities, ignoring live flags. */
bool captive_navigation_points_same_layout(const CaptiveNavigationPointSets *a,
    const CaptiveNavigationPointSets *b);
/* Compare layout and live flags without comparing structure padding. */
bool captive_navigation_points_same_state(const CaptiveNavigationPointSets *a,
    const CaptiveNavigationPointSets *b);

bool captive_navigation_points_capture(CaptiveNavigationPointSnapshot *snapshot,
    uint16_t map_seed, const CaptiveNavigationPointSets *points);
bool captive_navigation_points_restore(const CaptiveNavigationPointSnapshot *snapshot,
    const CaptiveNavigationPoint b_displacements[CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT],
    CaptiveNavigationPointSets *points);

/* Reproduce CAPPO's mission point and marker initialization. The eight B-set
 * displacement pairs are caller supplied from the local CAPPO runtime at
 * DS:C80A; no original point or vector data is embedded in this module. */
bool captive_navigation_points_generate(
    uint16_t seed,
    const CaptiveNavigationPoint b_displacements[
        CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT],
    CaptiveNavigationPointSets *out);

#endif
