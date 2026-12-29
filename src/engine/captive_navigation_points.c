#include "captive_navigation_points.h"

#include <stddef.h>
#include <string.h>

#define CAPPO_A_GENERATED_COUNT 51u
#define CAPPO_GENERATION_RETRY_LIMIT 1048576u

typedef struct {
    uint8_t x;
    uint8_t y;
} CaptiveRawNavigationPoint;

typedef struct {
    uint8_t anchor_x;
    uint8_t anchor_y;
    uint8_t variant;
} CaptiveRawDerivedPoint;

static uint16_t captive_ror16(uint16_t value, unsigned count) {
    while (count-- > 0u)
        value = (uint16_t)((value >> 1) | (value << 15));
    return value;
}

static uint16_t captive_navigation_random(uint16_t *state,
                                          uint16_t *rotated) {
    uint16_t value = (uint16_t)((uint32_t)*state * 0x05E5u + 0x0029u);
    *state = value;
    if (rotated) *rotated = captive_ror16(value, 2u);
    return value;
}

static uint8_t captive_coordinate_table(uint8_t index) {
    /* CAPPO DS:C4A1..C4BF maps 1..31 to n + floor(n/4). */
    return (uint8_t)(index + index / 4u);
}

static bool captive_raw_point_exists(const CaptiveRawNavigationPoint *points,
                                     size_t count, uint8_t x, uint8_t y) {
    for (size_t i = 0; i < count; ++i)
        if (points[i].x == x && points[i].y == y) return true;
    return false;
}

static int16_t captive_signed_word(uint16_t value) {
    return value < 0x8000u ? (int16_t)value
                           : (int16_t)((int32_t)value - 0x10000);
}

static uint16_t captive_world_coordinate(uint8_t coordinate) {
    /* DCE4/DD0F: (2*n - 0x26) * 256, wrapping to a DOS word. */
    int32_t value = ((int32_t)coordinate * 2 - 0x26) * 0x100;
    return (uint16_t)value;
}

static bool same_point(CaptiveNavigationPoint a, CaptiveNavigationPoint b,
                       CaptiveNavigationPointMetadata ma, CaptiveNavigationPointMetadata mb) {
    return a.x == b.x && a.y == b.y && ma.marker_x == mb.marker_x &&
        ma.marker_y == mb.marker_y && ma.type == mb.type;
}

bool captive_navigation_points_same_layout(const CaptiveNavigationPointSets *a,
    const CaptiveNavigationPointSets *b) {
    if (!a || !b || a->reserved_valid != b->reserved_valid ||
        (a->reserved_valid && (a->reserved.x != b->reserved.x ||
                               a->reserved.y != b->reserved.y))) return false;
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
        if (!same_point(a->set_a[i], b->set_a[i], a->metadata_a[i], b->metadata_a[i]))
            return false;
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i)
        if (!same_point(a->set_b[i], b->set_b[i], a->metadata_b[i], b->metadata_b[i]))
            return false;
    return true;
}

bool captive_navigation_points_same_state(const CaptiveNavigationPointSets *a,
    const CaptiveNavigationPointSets *b) {
    if (!captive_navigation_points_same_layout(a, b)) return false;
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
        if (a->metadata_a[i].flags != b->metadata_a[i].flags) return false;
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i)
        if (a->metadata_b[i].flags != b->metadata_b[i].flags) return false;
    return true;
}

bool captive_navigation_points_capture(CaptiveNavigationPointSnapshot *snapshot,
    uint16_t map_seed, const CaptiveNavigationPointSets *points) {
    if (!snapshot || !points) return false;
    CaptiveNavigationPointSnapshot result = {.valid = 1u, .map_seed = map_seed};
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
        result.flags[i] = points->metadata_a[i].flags;
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i)
        result.flags[CAPTIVE_NAVIGATION_POINT_A_COUNT + i] = points->metadata_b[i].flags;
    *snapshot = result;
    return true;
}

bool captive_navigation_points_restore(const CaptiveNavigationPointSnapshot *snapshot,
    const CaptiveNavigationPoint b_displacements[CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT],
    CaptiveNavigationPointSets *points) {
    if (!snapshot || snapshot->valid != 1u || !points) return false;
    CaptiveNavigationPointSets result;
    if (!captive_navigation_points_generate(snapshot->map_seed, b_displacements, &result))
        return false;
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
        result.metadata_a[i].flags = snapshot->flags[i];
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i)
        result.metadata_b[i].flags = snapshot->flags[CAPTIVE_NAVIGATION_POINT_A_COUNT + i];
    *points = result;
    return true;
}

bool captive_navigation_points_generate(
    uint16_t seed,
    const CaptiveNavigationPoint b_displacements[
        CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT],
    CaptiveNavigationPointSets *out) {
    if (!b_displacements || !out) return false;

    const uint16_t mission_seed = seed;
    CaptiveRawNavigationPoint raw_a[CAPPO_A_GENERATED_COUNT];
    CaptiveRawDerivedPoint raw_b[CAPTIVE_NAVIGATION_POINT_B_COUNT];
    size_t a_count = 0;
    size_t b_count = 0;
    uint16_t random_bits;

    /* DD8D advances twice before clearing its output and drawing set A. */
    captive_navigation_random(&seed, NULL);
    captive_navigation_random(&seed, NULL);

    for (unsigned attempt = 0;
         a_count < CAPPO_A_GENERATED_COUNT &&
         attempt < CAPPO_GENERATION_RETRY_LIMIT;
         ++attempt) {
        captive_navigation_random(&seed, &random_bits);
        uint8_t x_index = (uint8_t)(random_bits & 0x1Fu);
        uint8_t y_index = (uint8_t)((random_bits >> 5) & 0x1Fu);
        if (x_index == 0u || y_index == 0u) continue;

        uint8_t x = captive_coordinate_table(x_index);
        uint8_t y = captive_coordinate_table(y_index);
        if (captive_raw_point_exists(raw_a, a_count, x, y)) continue;
        raw_a[a_count++] = (CaptiveRawNavigationPoint){x, y};
    }
    if (a_count != CAPPO_A_GENERATED_COUNT) return false;

    for (unsigned attempt = 0;
         b_count < CAPTIVE_NAVIGATION_POINT_B_COUNT &&
         attempt < CAPPO_GENERATION_RETRY_LIMIT;
         ++attempt) {
        captive_navigation_random(&seed, &random_bits);
        uint8_t a_index = (uint8_t)(((uint32_t)random_bits * 50u) >> 16);
        uint8_t variant = (uint8_t)(random_bits & 7u);
        const CaptiveRawNavigationPoint anchor = raw_a[a_index + 1u];
        bool duplicate = false;
        for (size_t i = 0; i < b_count; ++i) {
            if (raw_b[i].anchor_x == anchor.x &&
                raw_b[i].anchor_y == anchor.y &&
                raw_b[i].variant == variant) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) {
            continue;
        }
        raw_b[b_count++] = (CaptiveRawDerivedPoint){
            .anchor_x = anchor.x,
            .anchor_y = anchor.y,
            .variant = variant,
        };
    }
    if (b_count != CAPTIVE_NAVIGATION_POINT_B_COUNT) return false;

    memset(out, 0, sizeof(*out));
    out->reserved = (CaptiveNavigationPoint){
        captive_signed_word(captive_world_coordinate(raw_a[0].x)),
        captive_signed_word(captive_world_coordinate(raw_a[0].y))};
    out->reserved_valid = true;

    /* DD47 stores the variant in the high byte of the second word and the
     * anchor's Y coordinate in its low byte. Preserve that split explicitly
     * while converting the 100 records through DD0F. */
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i) {
        uint16_t x = captive_world_coordinate(raw_a[i + 1u].x);
        uint16_t y = captive_world_coordinate(raw_a[i + 1u].y);
        out->set_a[i] = (CaptiveNavigationPoint){
            captive_signed_word(x), captive_signed_word(y)};
    }

    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i) {
        uint16_t x = captive_world_coordinate(raw_b[i].anchor_x);
        uint16_t y = captive_world_coordinate(raw_b[i].anchor_y);
        uint8_t variant = raw_b[i].variant;
        x = (uint16_t)(x + (uint16_t)b_displacements[variant].x);
        y = (uint16_t)(y + (uint16_t)b_displacements[variant].y);
        out->set_b[i] = (CaptiveNavigationPoint){
            captive_signed_word(x), captive_signed_word(y)};
    }

    /* D85E assigns the ten marker types after the point sets are created.
     * The runtime starts with empty metadata records, then D892 fills marker
     * offsets from the same random stream. Keep only the resulting semantic
     * fields; no executable bytes or extracted tables are retained. */
    memset(out->metadata_a, 0, sizeof(out->metadata_a));
    memset(out->metadata_b, 0, sizeof(out->metadata_b));
    for (uint8_t marker_type = 1u; marker_type <= 10u; ++marker_type) {
        bool assigned = false;
        for (unsigned attempt = 0; attempt < CAPPO_GENERATION_RETRY_LIMIT;
             ++attempt) {
            uint16_t selected = 0u;
            /* D85E tests the original seed on each attempt. A zero seed
             * initially selects entry zero, then collisions draw from DA90. */
            if (mission_seed != 0u || marker_type != 1u || attempt != 0u) {
                uint16_t random = captive_navigation_random(&seed, NULL);
                selected = (uint16_t)(((uint32_t)random * 150u) >> 16);
            }
            CaptiveNavigationPointMetadata *metadata =
                selected < CAPTIVE_NAVIGATION_POINT_A_COUNT
                    ? &out->metadata_a[selected]
                    : &out->metadata_b[
                          selected - CAPTIVE_NAVIGATION_POINT_A_COUNT];
            if (metadata->type != 0u) continue;
            metadata->type = marker_type;
            assigned = true;
            break;
        }
        if (!assigned) return false;
    }

    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i) {
        uint16_t random = captive_navigation_random(&seed, NULL);
        out->metadata_a[i].marker_x = (uint8_t)(random & 0x1Fu);
        out->metadata_a[i].marker_y = (uint8_t)((random >> 5) & 0x1Fu);
    }
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i) {
        uint16_t random = captive_navigation_random(&seed, NULL);
        out->metadata_b[i].marker_x = (uint8_t)((random & 0x0Fu) + 7u);
        out->metadata_b[i].marker_y =
            (uint8_t)(((random >> 5) & 0x0Fu) + 7u);
    }
    return true;
}
