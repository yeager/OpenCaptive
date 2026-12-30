#include "holamap.h"
#include "captive_navigation_grid.h"
#include "dos_vga_reference.h"
#include "pl5_decoder.h"

#include <string.h>
#include <stdlib.h>

#define CAPPO_NAVIGATION_CURSOR_X 72u
#define CAPPO_NAVIGATION_CURSOR_Y 56u
#define CAPPO_NAVIGATION_WORK_LEFT CAPTIVE_NAVIGATION_FRAME_LEFT
#define CAPPO_NAVIGATION_WORK_TOP CAPTIVE_NAVIGATION_FRAME_TOP
#define CAPPO_NAVIGATION_WORK_WIDTH 144u
#define CAPPO_NAVIGATION_WORK_HEIGHT 112u

static int32_t holamap_arithmetic_shift(int32_t signed_value,
                                       uint16_t shift) {
    if (signed_value >= 0) return signed_value >> shift;
    int32_t divisor = (int32_t)1 << shift;
    return -((-signed_value + divisor - 1) / divisor);
}

static int32_t holamap_fixed_high_word(uint32_t value) {
    uint16_t high = (uint16_t)(value >> 16);
    return (high & 0x8000u) ? (int32_t)high - 0x10000 : (int32_t)high;
}

static void holamap_normalize_cursor(Holamap *hm) {
    hm->navigation.x = captive_navigation_cursor_normalize(
        hm->navigation.x, CAPPO_NAVIGATION_CURSOR_X, hm->navigation.scale);
    hm->navigation.y = captive_navigation_cursor_normalize(
        hm->navigation.y, CAPPO_NAVIGATION_CURSOR_Y, hm->navigation.scale);
}

/* Desktop drag and centering can move many pixels at once. Saturate the
 * displacement before the DOS word shift so a large drag cannot wrap. */
static uint16_t holamap_offset_cursor(uint16_t cursor, uint16_t center,
                                       uint16_t scale, int delta) {
    uint16_t raw = (uint16_t)(cursor - center);
    int32_t relative = raw < 0x8000u ? (int32_t)raw : (int32_t)raw - 0x10000;
    int32_t limit = 0x2800 >> scale;
    relative += delta;
    if (relative < -limit) relative = -limit;
    if (relative > limit) relative = limit;
    return (uint16_t)(center + relative);
}

typedef struct { int dx, dy, sx, sy; } CaptiveIconCopy;

static bool captive_copy_control_icons(uint32_t *framebuffer, int width, int height,
                                       const uint32_t *icons,
                                       const CaptiveIconCopy *buttons, size_t count) {
    if (!framebuffer || !icons || width != DOS_VGA_FRAME_WIDTH ||
        height != DOS_VGA_FRAME_HEIGHT) return false;
    for (size_t i = 0; i < count; ++i)
        for (int row = 0; row < 18; ++row)
            memcpy(framebuffer + (buttons[i].dy + row) * width + buttons[i].dx,
                   icons + (buttons[i].sy + row) * width + buttons[i].sx,
                   18u * sizeof(*framebuffer));
    return true;
}

bool holamap_draw_navigation_icons(uint32_t *framebuffer, int width, int height,
                                    const uint32_t *icons) {
    /* Source rectangles matched against the original CAPPO navigation
     * screen. Copy complete buttons, including their dark outlines. */
    static const CaptiveIconCopy buttons[] = {
        {193, 65, 161, 19}, {218, 65, 90, 0}, {242, 65, 154, 102},
        {193, 85, 185, 0},                    {242, 85, 234, 0},
        {193, 105, 137, 0}, {218, 105, 210, 0}, {242, 105, 258, 0},
    };
    return captive_copy_control_icons(framebuffer, width, height, icons, buttons,
                                       sizeof(buttons) / sizeof(buttons[0]));
}

bool holamap_draw_dungeon_control_icons(uint32_t *framebuffer, int width,
                                          int height, const uint32_t *icons) {
    /* The dungeon uses diagonal turn arrows in the top corners. The four
     * cardinal arrows share their source rectangles with the holomap. */
    static const CaptiveIconCopy buttons[] = {
        {193, 65, 65, 0}, {218, 65, 90, 0}, {242, 65, 114, 0},
        {193, 85, 185, 0}, {242, 85, 234, 0}, {218, 105, 210, 0},
        {218, 85, 170, 156}, /* center interaction */
        {265, 105, 161, 0}, /* save/load disk */
        {289, 125, 281, 0}, /* sleep */
        {289, 145, 281, 19} /* hand */
    };
    return captive_copy_control_icons(framebuffer, width, height, icons, buttons,
                                       sizeof(buttons) / sizeof(buttons[0]));
}

bool holamap_draw_dungeon_party_controls(uint32_t *framebuffer, int width, int height,
    const uint32_t *icons, const uint8_t health[4], const uint8_t energy[4],
    int selected_slot) {
    if (!framebuffer || !icons || !health || !energy ||
        width != DOS_VGA_FRAME_WIDTH || height != DOS_VGA_FRAME_HEIGHT) return false;
    static const int source_x[4] = {65, 113, 89, 137};
    for (int slot = 0; slot < 4; ++slot) {
        int dx = 265 + (slot & 1) * 24, dy = 65 + (slot / 2) * 20;
        for (int y = 0; y < 18; ++y)
            memcpy(framebuffer + (dy + y) * width + dx,
                   icons + (19 + y) * width + source_x[slot], 18u * sizeof(*icons));
        /* The original control uses two recessed, two-tone bars. */
        const uint8_t lengths[2] = {health[slot], energy[slot]};
        uint32_t brown = icons[30 * width + 186];
        for (int bar = 0; bar < 2; ++bar) {
            int by = dy + 9 + bar * 5;
            for (int x = 0; x < 16; ++x) {
                size_t at = (size_t)by * (size_t)width + (size_t)(dx + 1 + x);
                framebuffer[at - (size_t)width] = 0xff000000u;
                framebuffer[at] = x < lengths[bar] ? 0xffffffffu : 0xff000000u;
                framebuffer[at + (size_t)width] = x < lengths[bar] ? brown : 0xff000000u;
                framebuffer[at + (size_t)width * 2u] = 0xff000000u;
            }
        }
        if (slot == selected_slot)
            for (int y = 0; y < 4; ++y)
                memcpy(framebuffer + (dy + y) * width + dx,
                       icons + (62 + y) * width + 257, 18u * sizeof(*icons));
    }
    return true;
}

void holamap_set_shell(Holamap *hm, const uint32_t *pixels) {
    if (hm) hm->shell_pixels = pixels;
}

void holamap_init(Holamap *hm, uint32_t mission_seed) {
    if (!hm) return;
    memset(hm, 0, sizeof(*hm));
    hm->seed = mission_seed;
    hm->discovery_mask = 1u;
    hm->cursor_x = HOLAMAP_WIDTH / 2;
    hm->cursor_y = HOLAMAP_HEIGHT / 2;
    hm->flight_target_index = UINT16_MAX;
    /* The opening CAPPO map has C442=FF and C444=96. Zooms 6–8
     * retain these values until another style writes them. */
    hm->navigation_symbol_mode = 0xFFu;
    hm->navigation_symbol_limit = 0x96u;
    /* CAPPO initializes each 16.16 ship coordinate to 0x00008000. */
    hm->ship_world_x_16_16 = 0x00008000u;
    hm->ship_world_y_16_16 = 0x00008000u;
    hm->ship_heading = 0x0040u;
    /* No reference-frame selector: screenshots are not map zoom states. */
    hm->navigation = (CaptiveDosNavigationState){
        .scale = 8,
        .x = 0x48,
        .y = 0x38,
        .marker_enabled = true,
        .marker_mask = 1u,
    };
}

bool holamap_contains_map_pixel(int canvas_x, int canvas_y) {
    return canvas_x >= CAPPO_NAVIGATION_WORK_LEFT &&
        canvas_x < CAPPO_NAVIGATION_WORK_LEFT + (int)CAPPO_NAVIGATION_WORK_WIDTH &&
        canvas_y >= CAPPO_NAVIGATION_WORK_TOP &&
        canvas_y < CAPPO_NAVIGATION_WORK_TOP + (int)CAPPO_NAVIGATION_WORK_HEIGHT;
}

bool holamap_center_map_pixel(Holamap *hm, int canvas_x, int canvas_y) {
    if (!hm || hm->navigation.scale > 8u ||
        !holamap_contains_map_pixel(canvas_x, canvas_y)) return false;
    int dx = (int)CAPPO_NAVIGATION_CURSOR_X - (canvas_x - CAPPO_NAVIGATION_WORK_LEFT);
    int dy = (int)CAPPO_NAVIGATION_CURSOR_Y - (canvas_y - CAPPO_NAVIGATION_WORK_TOP);
    /* A desktop click can center an individual map pixel. Keyboard and
     * drag input retain their four-pixel steps. */
    hm->navigation.x = holamap_offset_cursor(hm->navigation.x,
        CAPPO_NAVIGATION_CURSOR_X, hm->navigation.scale, dx);
    hm->navigation.y = holamap_offset_cursor(hm->navigation.y,
        CAPPO_NAVIGATION_CURSOR_Y, hm->navigation.scale, dy);
    holamap_normalize_cursor(hm);
    hm->focused_discovery = 0u;
    hm->flight_target_index = UINT16_MAX;
    return true;
}

bool holamap_drag_pan(Holamap *hm, int dx, int dy) {
    if (!hm || hm->navigation.scale > 8u || dx < -4096 || dx > 4096 ||
        dy < -4096 || dy > 4096 || dx % 4 || dy % 4) return false;
    if (!dx && !dy) return true;
    hm->navigation.x = holamap_offset_cursor(hm->navigation.x,
        CAPPO_NAVIGATION_CURSOR_X, hm->navigation.scale, -dx);
    hm->navigation.y = holamap_offset_cursor(hm->navigation.y,
        CAPPO_NAVIGATION_CURSOR_Y, hm->navigation.scale, -dy);
    holamap_normalize_cursor(hm);
    hm->focused_discovery = 0u;
    hm->flight_target_index = UINT16_MAX;
    return true;
}

bool holamap_drag_begin(HolamapDrag *drag, int x, int y) {
    if (!drag || !holamap_contains_map_pixel(x, y)) return false;
    *drag = (HolamapDrag){.active = true, .x = x, .y = y};
    return true;
}

void holamap_drag_update(Holamap *hm, HolamapDrag *drag, int x, int y) {
    if (!hm || !drag || !drag->active || x < 0 || y < 0 ||
        x >= DOS_VGA_FRAME_WIDTH || y >= DOS_VGA_FRAME_HEIGHT) return;
    int qx = ((x - drag->x) / 4) * 4;
    int qy = ((y - drag->y) / 4) * 4;
    if (qx || qy) drag->dragged = true;
    if (drag->dragged && holamap_drag_pan(hm, qx - drag->applied_x,
                                          qy - drag->applied_y)) {
        drag->applied_x = qx;
        drag->applied_y = qy;
    }
}

bool holamap_drag_end(Holamap *hm, HolamapDrag *drag, bool on_canvas, int x, int y) {
    if (!drag || !drag->active) return false;
    if (on_canvas) holamap_drag_update(hm, drag, x, y);
    bool click = on_canvas && holamap_contains_map_pixel(x, y) && !drag->dragged;
    drag->active = false;
    return click;
}

bool holamap_route_discovered(const Holamap *hm, uint16_t route) {
    if (!hm || !hm->navigation_points_valid || route > CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT)
        return false;
    uint8_t type;
    if (!route) type = hm->navigation_points.reserved_valid ? 11u : 0u;
    else if (route <= CAPTIVE_NAVIGATION_POINT_A_COUNT)
        type = hm->navigation_points.metadata_a[route - 1u].type;
    else
        type = hm->navigation_points.metadata_b[
            route - CAPTIVE_NAVIGATION_POINT_A_COUNT - 1u].type;
    return captive_navigation_marker_discovered(hm->discovery_mask, type);
}

void holamap_set_discovery_mask(Holamap *hm, uint16_t mask) {
    if (!hm) return;
    hm->discovery_mask = (uint16_t)(mask & 0x07FFu);
    hm->navigation.marker_mask = hm->discovery_mask;
    if (hm->focused_discovery &&
        !captive_navigation_marker_discovered(hm->discovery_mask,
                                              hm->focused_discovery))
        hm->focused_discovery = 0u;
    /* A restored or reduced discovery mask can invalidate an accepted
     * destination even when the cursor has not moved. */
    uint16_t route = hm->flight_target_index;
    if (route != UINT16_MAX && !holamap_route_discovered(hm, route))
        hm->flight_target_index = UINT16_MAX;
}

void holamap_set_navigation_points(
    Holamap *hm, const CaptiveNavigationPointSets *points) {
    if (!hm || !points) return;
    hm->navigation_points = *points;
    hm->focused_discovery = 0u;
    hm->navigation_points_valid = true;
    hm->flight_target_index = UINT16_MAX;
}

void holamap_set_reference_navigation_points(
    Holamap *hm, const CaptiveNavigationPointSets *points) {
    if (!hm || !points) return;
    hm->reference_navigation_points = *points;
    hm->reference_navigation_points_valid = true;
}

void holamap_set_scale4_label(Holamap *hm, const CaptiveCappoFixedLabel *label) {
    if (!hm || !label || !label->valid || !label->advance_16_16 ||
        !memchr(label->text, 0, sizeof(label->text)) ||
        label->palette_index >= PL5_COLORS) return;
    hm->scale4_label = *label;
}

void holamap_set_navigation_labels(Holamap *hm,
                                   const CaptiveCappoNavigationLabels *labels) {
    if (!hm) return;
    hm->navigation_labels = labels && labels->valid &&
        labels->palette_index < PL5_COLORS &&
        labels->point_palette[0] < PL5_COLORS &&
        labels->point_palette[1] < PL5_COLORS ? labels : NULL;
}

void holamap_set_eight_point_pattern(
    Holamap *hm, const CaptiveDosNavigationRelativePoint pattern[8]) {
    if (!hm || !pattern) return;
    memcpy(hm->eight_point_pattern, pattern,
           sizeof(hm->eight_point_pattern));
    hm->eight_point_pattern_valid = true;
}

void holamap_set_six_point_pattern(
    Holamap *hm,
    const uint16_t pattern[CAPTIVE_DOS_NAV_SIX_POINT_PATTERN_COUNT]) {
    if (!hm || !pattern) return;
    memcpy(hm->six_point_pattern, pattern, sizeof(hm->six_point_pattern));
    hm->six_point_pattern_valid = true;
}

void holamap_set_symmetric_patterns(
    Holamap *hm,
    const uint16_t patterns[CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_SET_COUNT]
                           [CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_MAX_COUNT]) {
    if (!hm || !patterns) return;
    memcpy(hm->symmetric_patterns, patterns, sizeof(hm->symmetric_patterns));
    hm->symmetric_patterns_valid = true;
}

static bool holamap_lookup_point(const Holamap *hm, uint16_t *point_index);
static bool holamap_projected_pixel(const CaptiveDosNavigationScreenPoint *p,
                                    int *x, int *y);

bool holamap_route_point_under_cursor(const Holamap *hm,
                                      uint16_t *point_index) {
    uint16_t index;
    if (!point_index || !holamap_lookup_point(hm, &index)) return false;
    uint8_t type = 11u;
    if (index && index <= CAPTIVE_NAVIGATION_POINT_A_COUNT)
        type = hm->navigation_points.metadata_a[index - 1u].type;
    else if (index)
        type = hm->navigation_points.metadata_b[index - CAPTIVE_NAVIGATION_POINT_A_COUNT - 1u].type;
    if (!captive_navigation_marker_discovered(hm->discovery_mask, type)) return false;
    *point_index = index;
    return true;
}

static int32_t holamap_signed_word(uint16_t value) {
    return value < 0x8000u ? (int32_t)value : (int32_t)value - 0x10000;
}

/* D50B shifts a DOS word before D521 clamps it. */
static int32_t holamap_cursor_world(uint16_t cursor, uint16_t center,
                                     uint16_t scale) {
    uint16_t delta = (uint16_t)(cursor - center);
    uint16_t shifted = (uint16_t)((uint32_t)delta << scale);
    int32_t world = holamap_signed_word(shifted);
    if (world < -0x2800) return -0x2800;
    if (world > 0x2800) return 0x2800;
    return world;
}

static int16_t holamap_cappo_point_coordinate(uint16_t cursor,
                                             uint16_t center,
                                             uint16_t scale) {
    int32_t world = holamap_cursor_world(cursor, center, scale);

    uint16_t value = (uint16_t)(world - 0x100);
    value = (uint16_t)(0u - value);
    uint16_t base = (uint16_t)(value & 0xFE00u);
    uint16_t remainder = (uint16_t)(value - base);
    if (remainder <= 0x50u ||
        (remainder > 0x70u && remainder <= 0xC0u) ||
        (remainder > 0x140u && remainder <= 0x190u) ||
        remainder > 0x1B0u)
        return (int16_t)-0x8000;
    if (remainder <= 0x70u)
        base = (uint16_t)(base - 0xA0u);
    else if (remainder > 0x190u)
        base = (uint16_t)(base + 0xA0u);
    return (int16_t)holamap_signed_word(base);
}

/* CAPPO converts the cursor to a quantized world coordinate before
 * searching its point table. A projected pixel alone can match a different
 * point at coarse zoom. */
static bool holamap_lookup_point(const Holamap *hm, uint16_t *point_index) {
    if (!hm || !point_index || !hm->navigation_points_valid ||
        hm->navigation.scale > 8u) return false;
    int16_t x = holamap_cappo_point_coordinate(
        hm->navigation.x, CAPPO_NAVIGATION_CURSOR_X, hm->navigation.scale);
    int16_t y = holamap_cappo_point_coordinate(
        hm->navigation.y, CAPPO_NAVIGATION_CURSOR_Y, hm->navigation.scale);
    if (hm->navigation_points.reserved_valid &&
        hm->navigation_points.reserved.x == x &&
        hm->navigation_points.reserved.y == y) {
        *point_index = 0u;
        return true;
    }
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i) {
        if (hm->navigation_points.set_a[i].x == x &&
            hm->navigation_points.set_a[i].y == y) {
            *point_index = (uint16_t)(i + 1u);
            return true;
        }
    }
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i) {
        if (hm->navigation_points.set_b[i].x == x &&
            hm->navigation_points.set_b[i].y == y) {
            *point_index = (uint16_t)(i + CAPTIVE_NAVIGATION_POINT_A_COUNT + 1u);
            return true;
        }
    }
    return false;
}

bool holamap_landing_target_under_cursor(const Holamap *hm,
                                          uint16_t *point_index) {
    uint16_t resolved_index;
    if (!point_index || !holamap_lookup_point(hm, &resolved_index) || !resolved_index) return false;
    bool a = resolved_index <= CAPTIVE_NAVIGATION_POINT_A_COUNT;
    size_t i = a ? resolved_index - 1u
                 : resolved_index - CAPTIVE_NAVIGATION_POINT_A_COUNT - 1u;
    CaptiveNavigationPoint point = a ? hm->navigation_points.set_a[i]
                                     : hm->navigation_points.set_b[i];
    CaptiveNavigationPointMetadata metadata = a
        ? hm->navigation_points.metadata_a[i] : hm->navigation_points.metadata_b[i];
    if (!captive_navigation_marker_discovered(hm->discovery_mask, metadata.type))
        return false;

    int32_t cursor_world_x = holamap_cursor_world(
        hm->navigation.x, CAPPO_NAVIGATION_CURSOR_X, hm->navigation.scale);
    int32_t cursor_world_y = holamap_cursor_world(
        hm->navigation.y, CAPPO_NAVIGATION_CURSOR_Y, hm->navigation.scale);

    /* DDEF's residual is an unsigned 16-bit value. Its small <=8 comparison
     * deliberately rejects negative-side wraparound instead of treating it
     * as a close Euclidean distance. */
    int32_t marker_x = (int32_t)metadata.marker_x - 0x0F;
    int32_t marker_y = (int32_t)metadata.marker_y - 0x0F;
    if (resolved_index <= 0x32u) {
        marker_x *= 2;
        marker_y *= 2;
    }
    uint16_t residual_x = (uint16_t)((int32_t)point.x + marker_x +
                                     cursor_world_x + 4);
    uint16_t residual_y = (uint16_t)((int32_t)point.y + marker_y +
                                     cursor_world_y + 4);
    if (residual_x > 8u || residual_y > 8u)
        return false;
    *point_index = resolved_index;
    return true;
}

bool holamap_landing_point_under_cursor(const Holamap *hm,
                                        uint16_t point_index) {
    uint16_t resolved;
    return holamap_landing_target_under_cursor(hm, &resolved) &&
           resolved == point_index;
}

bool holamap_landing_label(const Holamap *hm, char name[16],
                            uint8_t *level, bool *has_level) {
    uint16_t index;
    if (!hm || !name || !level || !has_level || !hm->navigation_labels ||
        hm->seed > UINT16_MAX || !holamap_landing_target_under_cursor(hm, &index))
        return false;
    bool a = index <= CAPTIVE_NAVIGATION_POINT_A_COUNT;
    size_t i = a ? index - 1u : index - CAPTIVE_NAVIGATION_POINT_A_COUNT - 1u;
    CaptiveNavigationPointMetadata marker = a
        ? hm->navigation_points.metadata_a[i] : hm->navigation_points.metadata_b[i];
    /* D64D passes 0x96 minus the one-based point index to D681.
     * D60F suppresses the level label for a point with flag bit 1. */
    if (!captive_navigation_label_generate(&hm->navigation_labels->tables,
            (uint16_t)hm->seed, (uint16_t)(0x96u - index), name))
        return false;
    *level = (uint8_t)(marker.type - 1u);
    *has_level = (marker.flags & 2u) == 0u;
    return true;
}

bool holamap_target_label(const Holamap *hm, HolamapTargetLabel *label) {
    uint16_t index;
    if (!label || !holamap_route_point_under_cursor(hm, &index)) return false;
    HolamapTargetLabel result = {0};
    if (!index) {
        /* D5E8 selects the station label for the reserved point. */
        result.kind = HOLAMAP_TARGET_STATION;
    } else {
        if (!holamap_landing_label(hm, result.name, &result.level, &result.has_level))
            return false;
        /* D5EC switches to the moon prefix after the first 50 points. */
        result.kind = index <= CAPTIVE_NAVIGATION_POINT_A_COUNT
            ? HOLAMAP_TARGET_PLANET : HOLAMAP_TARGET_MOON;
    }
    *label = result;
    return true;
}

/* Panning changes each offset by four. Keep a focused view on that same
 * input lattice so subsequent keyboard movement can reach nearby cells. */
static uint16_t holamap_nearest_pan_offset(uint16_t current, int32_t target) {
    int32_t delta = target - holamap_signed_word(current);
    int32_t steps = (delta + (delta < 0 ? -2 : 2)) / 4;
    return (uint16_t)(current + steps * 4);
}

static bool holamap_focus_reserved_axis(uint16_t center, uint16_t old,
    uint16_t scale, int16_t point, uint16_t *result);

bool holamap_focus_discovery(Holamap *hm, uint8_t marker_type) {
    if (!hm || !hm->navigation_points_valid || hm->navigation.scale > 8u ||
        !captive_navigation_marker_discovered(hm->discovery_mask, marker_type))
        return false;
    if (marker_type == 11u) {
        if (!hm->navigation_points.reserved_valid) return false;
        Holamap candidate = *hm;
        uint16_t scale = candidate.navigation.scale, resolved;
        if (!holamap_focus_reserved_axis(CAPPO_NAVIGATION_CURSOR_X, candidate.navigation.x,
                scale, candidate.navigation_points.reserved.x, &candidate.navigation.x) ||
            !holamap_focus_reserved_axis(CAPPO_NAVIGATION_CURSOR_Y, candidate.navigation.y,
                scale, candidate.navigation_points.reserved.y, &candidate.navigation.y) ||
            !holamap_route_point_under_cursor(&candidate, &resolved) || resolved) return false;
        candidate.focused_discovery = marker_type;
        candidate.flight_target_index = UINT16_MAX;
        *hm = candidate;
        return true;
    }
    bool have_fallback = false;
    uint16_t fallback_x = 0u, fallback_y = 0u;
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT; ++i) {
        bool a = i < CAPTIVE_NAVIGATION_POINT_A_COUNT;
        size_t index = a ? i : i - CAPTIVE_NAVIGATION_POINT_A_COUNT;
        CaptiveNavigationPoint p = a ? hm->navigation_points.set_a[index]
                                     : hm->navigation_points.set_b[index];
        CaptiveNavigationPointMetadata m = a ? hm->navigation_points.metadata_a[index]
                                            : hm->navigation_points.metadata_b[index];
        if (m.type != marker_type) continue;
        /* At maximum zoom require a real landing target. Mouse centering can
         * reach cells outside the keyboard lattice, and overlapping points
         * can make a marker impossible to select. */
        if (hm->navigation.scale == 0u) {
            Holamap candidate = *hm;
            if (!holamap_focus_landing_route(&candidate, (uint16_t)(i + 1u))) continue;
            candidate.focused_discovery = marker_type;
            candidate.flight_target_index = UINT16_MAX;
            *hm = candidate;
            return true;
        }
        int32_t factor = i + 1u <= 0x32u ? 2 : 1;
        int32_t wx = -(int32_t)p.x - ((int32_t)m.marker_x - 15) * factor - 4;
        int32_t wy = -(int32_t)p.y - ((int32_t)m.marker_y - 15) * factor - 4;
        int32_t step = (int32_t)1 << hm->navigation.scale;
        uint16_t old_x = hm->navigation.x, old_y = hm->navigation.y;
        for (int32_t rx = 0; rx <= 8; ++rx) {
            int32_t x = wx + rx;
            if (x < -0x2800 || x > 0x2800 || x % step) continue;
            for (int32_t ry = 0; ry <= 8; ++ry) {
                int32_t y = wy + ry;
                if (y < -0x2800 || y > 0x2800 || y % step) continue;
                uint16_t candidate_x = (uint16_t)(CAPPO_NAVIGATION_CURSOR_X + x / step);
                uint16_t candidate_y = (uint16_t)(CAPPO_NAVIGATION_CURSOR_Y + y / step);
                if (((uint16_t)(candidate_x - old_x) & 3u) ||
                    ((uint16_t)(candidate_y - old_y) & 3u)) continue;
                hm->navigation.x = candidate_x;
                hm->navigation.y = candidate_y;
                uint16_t resolved;
                if (holamap_landing_target_under_cursor(hm, &resolved) && resolved == i + 1u) {
                    hm->focused_discovery = marker_type;
                    hm->flight_target_index = UINT16_MAX;
                    return true;
                }
            }
        }
        hm->navigation.x = old_x;
        hm->navigation.y = old_y;
        /* At coarse zoom a marker need not land on a selectable cursor cell.
         * Center its nearest screen pixel so zooming can refine the view. */
        if (wx < -0x2800 || wx > 0x2800 || wy < -0x2800 || wy > 0x2800)
            continue;
        int32_t dx = (wx + (wx < 0 ? -step / 2 : step / 2)) / step;
        int32_t dy = (wy + (wy < 0 ? -step / 2 : step / 2)) / step;
        /* Keep the first coarse position, but continue looking for a
         * selectable point of this type. An earlier point can be hidden
         * by a coordinate match in the other point set. */
        if (!have_fallback) {
            fallback_x = holamap_nearest_pan_offset(old_x,
                (int32_t)CAPPO_NAVIGATION_CURSOR_X + dx);
            fallback_y = holamap_nearest_pan_offset(old_y,
                (int32_t)CAPPO_NAVIGATION_CURSOR_Y + dy);
            have_fallback = true;
        }
    }
    if (!have_fallback) return false;
    hm->navigation.x = fallback_x;
    hm->navigation.y = fallback_y;
    /* Rounding to the input lattice can overshoot the map boundary by a
     * pixel when the current offset is not aligned with the cursor. */
    holamap_normalize_cursor(hm);
    hm->focused_discovery = marker_type;
    hm->flight_target_index = UINT16_MAX;
    return true;
}

/* Select a cursor position on the current keyboard pan lattice where
 * possible. CAPPO quantizes world coordinates into point cells. */
static bool holamap_focus_reserved_axis(uint16_t center, uint16_t old,
    uint16_t scale, int16_t point, uint16_t *result) {
    if (!result || scale > 8u || point == INT16_MIN) return false;
    int32_t limit = 0x2800 >> scale;
    for (unsigned pass = 0u; pass < 2u; ++pass) {
        bool found = false;
        int32_t best_distance = INT32_MAX;
        for (int32_t offset = -limit; offset <= limit; ++offset) {
            uint16_t cursor = (uint16_t)(center + offset);
            if (pass == 0u && ((uint16_t)(cursor - old) & 3u)) continue;
            if (holamap_cappo_point_coordinate(cursor, center, scale) != point) continue;
            int32_t distance = offset * (1 << scale) + (int32_t)point;
            if (distance < 0) distance = -distance;
            if (distance < best_distance) {
                best_distance = distance;
                *result = cursor;
                found = true;
            }
        }
        if (found) return true;
    }
    return false;
}

bool holamap_focus_landing_route(Holamap *hm, uint16_t point_index) {
    if (!hm || !hm->navigation_points_valid || hm->navigation.scale > 8u ||
        point_index > CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT)
        return false;
    if (!point_index) {
        if (!hm->navigation_points.reserved_valid ||
            !captive_navigation_marker_discovered(hm->discovery_mask, 11u)) return false;
        Holamap candidate = *hm;
        candidate.focused_discovery = 0u;
        while (candidate.navigation.scale) holamap_zoom_in(&candidate);
        uint16_t resolved;
        if (!holamap_focus_reserved_axis(CAPPO_NAVIGATION_CURSOR_X, candidate.navigation.x,
                0u, candidate.navigation_points.reserved.x, &candidate.navigation.x) ||
            !holamap_focus_reserved_axis(CAPPO_NAVIGATION_CURSOR_Y, candidate.navigation.y,
                0u, candidate.navigation_points.reserved.y, &candidate.navigation.y) ||
            !holamap_lookup_point(&candidate, &resolved) || resolved)
            return false;
        if (candidate.flight_target_index != point_index)
            candidate.flight_target_index = UINT16_MAX;
        *hm = candidate;
        return true;
    }
    bool a = point_index <= CAPTIVE_NAVIGATION_POINT_A_COUNT;
    size_t i = a ? point_index - 1u
                 : point_index - CAPTIVE_NAVIGATION_POINT_A_COUNT - 1u;
    CaptiveNavigationPoint p = a ? hm->navigation_points.set_a[i]
                                 : hm->navigation_points.set_b[i];
    CaptiveNavigationPointMetadata m = a ? hm->navigation_points.metadata_a[i]
                                         : hm->navigation_points.metadata_b[i];
    if (!captive_navigation_marker_discovered(hm->discovery_mask, m.type))
        return false;

    /* Zoom using the normal controls, preserving the keyboard pan lattice.
     * The DDEF gate accepts an unsigned residual from 0 through 8. */
    Holamap candidate = *hm;
    candidate.focused_discovery = 0u;
    while (candidate.navigation.scale) holamap_zoom_in(&candidate);
    uint16_t old_x = candidate.navigation.x, old_y = candidate.navigation.y;
    int factor = a ? 2 : 1;
    int32_t wx = -(int32_t)p.x - ((int32_t)m.marker_x - 15) * factor - 4;
    int32_t wy = -(int32_t)p.y - ((int32_t)m.marker_y - 15) * factor - 4;
    /* Prefer the keyboard pan lattice. If it misses the narrow landing
     * window, use the same validated position reachable by centering with
     * the mouse. Both passes must satisfy the original landing gate. */
    for (unsigned pass = 0; pass < 2u; ++pass) {
        for (int32_t rx = 0; rx <= 8; ++rx) {
            int32_t x = wx + rx;
            if (x < -0x2800 || x > 0x2800) continue;
            uint16_t cx = (uint16_t)(CAPPO_NAVIGATION_CURSOR_X + x);
            if (pass == 0u && ((uint16_t)(cx - old_x) & 3u)) continue;
            for (int32_t ry = 0; ry <= 8; ++ry) {
                int32_t y = wy + ry;
                if (y < -0x2800 || y > 0x2800) continue;
                uint16_t cy = (uint16_t)(CAPPO_NAVIGATION_CURSOR_Y + y);
                if (pass == 0u && ((uint16_t)(cy - old_y) & 3u)) continue;
                candidate.navigation.x = cx;
                candidate.navigation.y = cy;
                if (holamap_landing_point_under_cursor(&candidate, point_index)) {
                    /* A newly focused point must not display the old flight
                     * target. Refocusing the current target keeps it visible. */
                    if (candidate.flight_target_index != point_index)
                        candidate.flight_target_index = UINT16_MAX;
                    *hm = candidate;
                    return true;
                }
            }
        }
    }
    return false;
}

bool holamap_pick_landing_route(const Holamap *hm, int canvas_x, int canvas_y,
                                uint16_t *point_index) {
    if (!hm || !point_index || !hm->navigation_points_valid ||
        !holamap_contains_map_pixel(canvas_x, canvas_y) || hm->navigation.scale > 8u)
        return false;
    int best_distance = 26;
    uint16_t best = UINT16_MAX;
    /* Ordinary markers take precedence when two projected points coincide. */
    for (unsigned index = 1u; index <= CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT; ++index) {
        bool a = index <= CAPTIVE_NAVIGATION_POINT_A_COUNT;
        size_t i = a ? index - 1u
                     : index - CAPTIVE_NAVIGATION_POINT_A_COUNT - 1u;
        CaptiveNavigationPoint p = a ? hm->navigation_points.set_a[i] : hm->navigation_points.set_b[i];
        uint8_t type = a ? hm->navigation_points.metadata_a[i].type
                         : hm->navigation_points.metadata_b[i].type;
        if (!captive_navigation_marker_discovered(hm->discovery_mask, type)) continue;
        CaptiveDosNavigationMapPoint point = {.world_x = p.x, .world_y = p.y};
        CaptiveDosNavigationScreenPoint projected;
        int x, y;
        if (!captive_dos_navigation_points_project(&point, 1u, &hm->navigation,
                &projected, 1u) || !holamap_projected_pixel(&projected, &x, &y)) continue;
        int dx = x - canvas_x, dy = y - canvas_y;
        int distance = dx * dx + dy * dy;
        if (distance >= best_distance) continue;
        Holamap candidate = *hm;
        if (!holamap_focus_landing_route(&candidate, (uint16_t)index)) continue;
        best_distance = distance;
        best = (uint16_t)index;
    }
    if (hm->navigation_points.reserved_valid &&
        captive_navigation_marker_discovered(hm->discovery_mask, 11u)) {
        CaptiveDosNavigationMapPoint point = {
            .world_x = hm->navigation_points.reserved.x,
            .world_y = hm->navigation_points.reserved.y};
        CaptiveDosNavigationScreenPoint projected;
        int x, y;
        if (captive_dos_navigation_points_project(&point, 1u, &hm->navigation,
                &projected, 1u) && holamap_projected_pixel(&projected, &x, &y)) {
            int dx = x - canvas_x, dy = y - canvas_y;
            int distance = dx * dx + dy * dy;
            Holamap candidate = *hm;
            if (distance < best_distance && holamap_focus_landing_route(&candidate, 0u))
                best = 0u;
        }
    }
    if (best == UINT16_MAX) return false;
    *point_index = best;
    return true;
}

bool holamap_prepare_landing_view(Holamap *hm, uint16_t point_index) {
    if (!hm || point_index > CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT) return false;
    Holamap candidate = *hm;
    uint16_t resolved;
    if (candidate.navigation.scale != 0u ||
        !holamap_route_point_under_cursor(&candidate, &resolved) || resolved != point_index ||
        (point_index && !holamap_landing_point_under_cursor(&candidate, point_index))) {
        if (!holamap_focus_landing_route(&candidate, point_index)) return false;
    }
    if (!holamap_route_point_under_cursor(&candidate, &resolved) || resolved != point_index ||
        (point_index && !holamap_landing_point_under_cursor(&candidate, point_index)))
        return false;
    candidate.flight_target_index = point_index;
    *hm = candidate;
    return true;
}

bool holamap_focus_next_route(Holamap *hm, uint16_t after, bool reverse,
                              uint16_t *point_index) {
    if (!hm || !point_index || after > CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT)
        return false;
    unsigned index = after;
    for (unsigned count = 0u; count <= CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT; ++count) {
        if (reverse)
            index = index == 0u ? CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT : index - 1u;
        else
            index = index >= CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT ? 0u : index + 1u;
        /* Point zero is the final discovery and has no ordinary marker record. */
        if (!index && !captive_navigation_marker_discovered(hm->discovery_mask, 11u))
            continue;
        if (holamap_focus_landing_route(hm, (uint16_t)index)) {
            hm->flight_target_index = UINT16_MAX;
            /* The reserved destination is unique across zoom levels. */
            if (!index) hm->focused_discovery = 11u;
            *point_index = (uint16_t)index;
            return true;
        }
    }
    return false;
}


bool holamap_set_flight_target(Holamap *hm) {
    if (!hm) return false;
    /* A rejected Orbit action must not leave a previously selected route
     * active after the player has panned the cursor away from its point. */
    hm->flight_target_index = UINT16_MAX;
    uint16_t point_index;
    if (!holamap_route_point_under_cursor(hm, &point_index)) return false;
    hm->flight_target_index = point_index;
    hm->focused_discovery = 0u;
    return true;
}

static uint16_t captive_sar_word(uint16_t value, unsigned shift) {
    while (shift-- > 0) {
        value = (uint16_t)((value >> 1) | (value & 0x8000U));
    }
    return value;
}

static uint16_t captive_zoom_about(uint16_t value, uint16_t center,
                                   bool zoom_in) {
    uint16_t relative = (uint16_t)(value - center);
    if (zoom_in) {
        /* CAPPO shifts the map point spread left as the scale decreases. */
        relative = (uint16_t)(relative << 1);
    } else {
        /* The original 16-bit routine adds one before arithmetic SAR 1. */
        relative = (uint16_t)(relative + 1U);
        relative = captive_sar_word(relative, 1);
    }
    return (uint16_t)(relative + center);
}

static void holamap_set_observed_symbol_gate(Holamap *hm) {
    switch (hm->navigation.scale) {
        case 0u:
        case 1u:
        case 3u:
            hm->navigation_symbol_mode = 0xFFU;
            hm->navigation_symbol_limit = 0x97U;
            break;
        case 2u:
            hm->navigation_symbol_mode = 0xFFU;
            hm->navigation_symbol_limit = 0x1FU;
            break;
        case 4u:
        case 5u:
            hm->navigation_symbol_mode = 0xFFU;
            hm->navigation_symbol_limit = 0x96U;
            break;
        default:
            break;
    }
}

void holamap_restore_view(Holamap *hm, uint16_t scale, uint16_t x, uint16_t y,
                          bool symbols_valid, uint8_t symbol_mode,
                          uint16_t symbol_limit) {
    if (!hm || scale > 8u) return;
    hm->navigation.scale = scale;
    hm->navigation.x = x;
    hm->navigation.y = y;
    /* Older or externally edited saves can contain offsets outside the map.
     * Restore them through the same bounds used by the navigation controls. */
    holamap_normalize_cursor(hm);
    hm->focused_discovery = 0u;
    hm->flight_target_index = UINT16_MAX;
    hm->navigation_symbol_mode = 0xFFu;
    hm->navigation_symbol_limit = 0x96u;
    holamap_set_observed_symbol_gate(hm);
    if (symbols_valid && captive_navigation_symbol_gate_valid(symbol_mode, symbol_limit)) {
        hm->navigation_symbol_mode = symbol_mode;
        hm->navigation_symbol_limit = symbol_limit;
    }
}

void holamap_apply_navigation_action(Holamap *hm,
                                     CaptiveNavigationAction action) {
    if (!hm) return;
    CaptiveDosNavigationState *view = &hm->navigation;
    if (action == CAPTIVE_NAV_ACTION_LEFT || action == CAPTIVE_NAV_ACTION_RIGHT ||
        action == CAPTIVE_NAV_ACTION_UP || action == CAPTIVE_NAV_ACTION_DOWN) {
        hm->focused_discovery = 0u;
        hm->flight_target_index = UINT16_MAX;
    }
    switch (action) {
        /* CAPPO keeps its screen cursor fixed and pans the world transform in
         * the inverse direction. Same-session probes measured these signs. */
        case CAPTIVE_NAV_ACTION_LEFT:
            view->x = (uint16_t)(view->x + 4U);
            holamap_normalize_cursor(hm);
            return;
        case CAPTIVE_NAV_ACTION_RIGHT:
            view->x = (uint16_t)(view->x - 4U);
            holamap_normalize_cursor(hm);
            return;
        case CAPTIVE_NAV_ACTION_UP:
            view->y = (uint16_t)(view->y + 4U);
            holamap_normalize_cursor(hm);
            return;
        case CAPTIVE_NAV_ACTION_DOWN:
            view->y = (uint16_t)(view->y - 4U);
            holamap_normalize_cursor(hm);
            return;
        case CAPTIVE_NAV_ACTION_ZOOM_IN:
            if (view->scale == 0U || view->scale > 8U) return;
            view->scale--;
            view->x = captive_zoom_about(view->x, 0x48U, true);
            view->y = captive_zoom_about(view->y, 0x38U, true);
            holamap_normalize_cursor(hm);
            holamap_set_observed_symbol_gate(hm);
            if (hm->focused_discovery &&
                !holamap_focus_discovery(hm, hm->focused_discovery))
                hm->focused_discovery = 0u;
            return;
        case CAPTIVE_NAV_ACTION_ZOOM_OUT:
            if (view->scale >= 8U) return;
            view->scale++;
            view->x = captive_zoom_about(view->x, 0x48U, false);
            view->y = captive_zoom_about(view->y, 0x38U, false);
            holamap_normalize_cursor(hm);
            holamap_set_observed_symbol_gate(hm);
            if (hm->focused_discovery &&
                !holamap_focus_discovery(hm, hm->focused_discovery))
                hm->focused_discovery = 0u;
            return;
        default:
            return;
    }
}

void holamap_zoom_in(Holamap *hm) {
    holamap_apply_navigation_action(hm, CAPTIVE_NAV_ACTION_ZOOM_IN);
}

void holamap_zoom_out(Holamap *hm) {
    holamap_apply_navigation_action(hm, CAPTIVE_NAV_ACTION_ZOOM_OUT);
}

void holamap_set_reference_frame(Holamap *hm, const uint8_t *rgba,
                                 int width, int height) {
    if (!hm) return;
    hm->reference_rgba = rgba;
    hm->reference_width = width;
    hm->reference_height = height;
}

void holamap_render_reference_frame(const uint8_t *rgba, int reference_width,
                                    int reference_height, uint32_t *framebuffer,
                                    int fb_width, int fb_height) {
    if (!rgba || !framebuffer || reference_width <= 0 || reference_height <= 0 ||
        fb_width <= 0 || fb_height <= 0)
        return;
    for (int y = 0; y < fb_height; ++y) {
        int sy = (int)((long long)y * reference_height / fb_height);
        if (sy >= reference_height) sy = reference_height - 1;
        for (int x = 0; x < fb_width; ++x) {
            int sx = (int)((long long)x * reference_width / fb_width);
            if (sx >= reference_width) sx = reference_width - 1;
            const uint8_t *p = rgba +
                ((size_t)sy * (size_t)reference_width + (size_t)sx) * 4U;
            framebuffer[(size_t)y * (size_t)fb_width + (size_t)x] =
                ((uint32_t)p[3] << 24) | ((uint32_t)p[0] << 16) |
                ((uint32_t)p[1] << 8) | (uint32_t)p[2];
        }
    }
}

void holamap_move_cursor(Holamap *hm, int dx, int dy) {
    if (!hm) return;
    int x = hm->cursor_x + dx;
    int y = hm->cursor_y + dy;
    if (x < 0) x = 0;
    if (x >= HOLAMAP_WIDTH) x = HOLAMAP_WIDTH - 1;
    if (y < 0) y = 0;
    if (y >= HOLAMAP_HEIGHT) y = HOLAMAP_HEIGHT - 1;
    hm->cursor_x = x;
    hm->cursor_y = y;
}

bool holamap_set_cursor_from_frame(Holamap *hm, int frame_x, int frame_y) {
    /* These bounds are the map rectangle in the authenticated
     * local holamap-initial.png / holamap-target.png captures.
     * CAPPO's 256x128 cursor space is scaled into that original panel; no
     * surface, base, or target data is inferred by this conversion. */
    const int map_left = 28;
    const int map_top = 65;
    const int map_right = 180;
    const int map_bottom = 165;
    if (!hm || frame_x < map_left || frame_x >= map_right ||
        frame_y < map_top || frame_y >= map_bottom)
        return false;
    int x = (frame_x - map_left) * HOLAMAP_WIDTH /
            (map_right - map_left);
    int y = (frame_y - map_top) * HOLAMAP_HEIGHT /
            (map_bottom - map_top);
    if (x >= HOLAMAP_WIDTH) x = HOLAMAP_WIDTH - 1;
    if (y >= HOLAMAP_HEIGHT) y = HOLAMAP_HEIGHT - 1;
    hm->cursor_x = x;
    hm->cursor_y = y;
    return true;
}

void holamap_center_cursor(Holamap *hm) {
    if (!hm) return;
    hm->focused_discovery = 0u;
    /* CAPPO DC85 negates the ship coordinates, arithmetic-shifts by the
     * current scale, then adds its fixed cursor position (72,56). */
    int32_t ship_x = holamap_fixed_high_word(hm->ship_world_x_16_16);
    int32_t ship_y = holamap_fixed_high_word(hm->ship_world_y_16_16);
    uint16_t neg_x_bits = (uint16_t)(0u - (uint16_t)ship_x);
    uint16_t neg_y_bits = (uint16_t)(0u - (uint16_t)ship_y);
    int32_t neg_x = (neg_x_bits & 0x8000u)
        ? (int32_t)neg_x_bits - 0x10000 : (int32_t)neg_x_bits;
    int32_t neg_y = (neg_y_bits & 0x8000u)
        ? (int32_t)neg_y_bits - 0x10000 : (int32_t)neg_y_bits;
    uint16_t shift = hm->navigation.scale;
    if (shift > 8u) return;
    uint16_t projected_x = (uint16_t)(holamap_arithmetic_shift(
        neg_x, shift) + (int32_t)CAPPO_NAVIGATION_CURSOR_X);
    uint16_t projected_y = (uint16_t)(holamap_arithmetic_shift(
        neg_y, shift) + (int32_t)CAPPO_NAVIGATION_CURSOR_Y);
    hm->navigation.x = projected_x;
    hm->navigation.y = projected_y;
    /* Centering can project an orbital position outside the navigable map.
     * Keep the resulting view within the same bounds as restored views. */
    holamap_normalize_cursor(hm);
    hm->flight_target_index = UINT16_MAX;
}

void holamap_reveal_base(Holamap *hm, int base_idx) {
    if (hm && base_idx >= 0 && base_idx < hm->num_bases &&
        base_idx < HOLAMAP_MAX_BASES)
        hm->bases[base_idx].revealed = true;
}

static uint32_t holamap_reference_pixel(const Holamap *hm, int x, int y) {
    if (!hm->reference_rgba) return 0xff000000u;
    const uint8_t *pixel = hm->reference_rgba +
        ((size_t)y * (size_t)hm->reference_width + (size_t)x) * 4U;
    return ((uint32_t)pixel[3] << 24) | ((uint32_t)pixel[0] << 16) |
           ((uint32_t)pixel[1] << 8) | pixel[2];
}

static bool holamap_projected_pixel(const CaptiveDosNavigationScreenPoint *p,
                                    int *x, int *y) {
    if (!p || !x || !y || !p->visible ||
        p->x >= CAPPO_NAVIGATION_WORK_WIDTH ||
        p->y >= CAPPO_NAVIGATION_WORK_HEIGHT)
        return false;
    *x = CAPPO_NAVIGATION_WORK_LEFT + (int)p->x;
    *y = CAPPO_NAVIGATION_WORK_TOP + (int)p->y;
    return true;
}

static void holamap_draw_work_point(uint32_t *framebuffer, int fb_width,
                                    int fb_height, uint16_t x, uint16_t y,
                                    uint32_t color) {
    if (x >= CAPPO_NAVIGATION_WORK_WIDTH ||
        y >= CAPPO_NAVIGATION_WORK_HEIGHT)
        return;
    int frame_x = CAPPO_NAVIGATION_WORK_LEFT + (int)x;
    int frame_y = CAPPO_NAVIGATION_WORK_TOP + (int)y;
    if (frame_x < 0 || frame_x >= fb_width ||
        frame_y < 0 || frame_y >= fb_height)
        return;
    framebuffer[(size_t)frame_y * (size_t)fb_width +
                (size_t)frame_x] = color;
}

/* Native mouse affordance for the reserved destination. CAPPO has no
 * ordinary marker record for this point. Keep the indicator separate from
 * the original point rendering and only show it after discovery. */
static void holamap_draw_reserved_destination(const Holamap *hm,
    uint32_t *framebuffer, int width, int height) {
    if (!hm->navigation_points_valid || !hm->navigation_points.reserved_valid ||
        hm->navigation.scale > 8u ||
        !captive_navigation_marker_discovered(hm->discovery_mask, 11u) ||
        width != DOS_VGA_FRAME_WIDTH || height != DOS_VGA_FRAME_HEIGHT) return;
    CaptiveDosNavigationMapPoint point = {
        .world_x = hm->navigation_points.reserved.x,
        .world_y = hm->navigation_points.reserved.y};
    CaptiveDosNavigationScreenPoint projected;
    if (!captive_dos_navigation_points_project(&point, 1u, &hm->navigation,
            &projected, 1u) || !projected.visible) return;
    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx)
            if (abs(dx) + abs(dy) == 2 || (!dx && !dy))
                holamap_draw_work_point(framebuffer, width, height,
                    (uint16_t)(projected.x + dx), (uint16_t)(projected.y + dy),
                    pl5_default_palette[31]);
}

static void holamap_draw_flight_shape(const Holamap *hm,
    const CaptiveNavigationPoint *shape, size_t count, int16_t world_x,
    int16_t world_y, uint32_t color, uint32_t *framebuffer, int width, int height) {
    uint16_t x = (uint16_t)(holamap_arithmetic_shift(world_x, hm->navigation.scale) +
                            hm->navigation.x);
    uint16_t y = (uint16_t)(holamap_arithmetic_shift(world_y, hm->navigation.scale) +
                            hm->navigation.y);
    for (size_t i = 0; i < count; ++i)
        holamap_draw_work_point(framebuffer, width, height,
            (uint16_t)(x + shape[i].x), (uint16_t)(y + shape[i].y), color);
}

typedef struct {
    uint32_t *pixels;
    int width, height;
} HolamapShipSurface;

static void holamap_ship_pixel(uint16_t x, uint16_t y, void *context) {
    HolamapShipSurface *surface = context;
    holamap_draw_work_point(surface->pixels, surface->width, surface->height,
                            x, y, pl5_default_palette[31]);
}

static int32_t holamap_rotation_component(const CaptiveCappoFlightStyle *style,
                                           uint16_t heading) {
    int32_t value = (int16_t)style->rotation[(heading & 0x7Eu) / 2u];
    return heading & 0x80u ? -value : value;
}

static int16_t holamap_rotated_word(int64_t value) {
    /* DE71/DF04 shift the signed product twice and take its high word. */
    uint32_t bits = (uint32_t)value << 2u;
    return (int16_t)(bits >> 16u);
}

static void holamap_draw_rotated_outline(const Holamap *hm,
    const CaptiveCappoFlightStyle *style, const CaptiveNavigationPoint *outline,
    size_t count, uint32_t x, uint32_t y, uint16_t heading,
    uint32_t *pixels, int width, int height) {
    int32_t sine = holamap_rotation_component(style, heading);
    int32_t cosine = holamap_rotation_component(style, (uint16_t)(heading + 0x40u));
    uint16_t last_x = 0u, last_y = 0u;
    HolamapShipSurface surface = {pixels, width, height};
    for (size_t i = 0; i < count; ++i) {
        int32_t ox = outline[i].x, oy = outline[i].y;
        uint16_t world_x = (uint16_t)((x >> 16u) +
            holamap_rotated_word((int64_t)cosine * oy - (int64_t)sine * ox));
        uint16_t world_y = (uint16_t)((y >> 16u) +
            holamap_rotated_word((int64_t)sine * oy + (int64_t)cosine * ox));
        uint16_t px = (uint16_t)(holamap_arithmetic_shift((int16_t)world_x,
            hm->navigation.scale) + hm->navigation.x);
        uint16_t py = (uint16_t)(holamap_arithmetic_shift((int16_t)world_y,
            hm->navigation.scale) + hm->navigation.y);
        if (i) captive_navigation_reveal_line(last_x, last_y, px, py,
                                               holamap_ship_pixel, &surface);
        last_x = px;
        last_y = py;
    }
}

void holamap_render_landing_motion(const Holamap *hm,
    const CaptiveCappoFlightStyle *style, const CaptiveNavigationLandingMotion *motion,
    uint16_t heading, uint32_t *pixels, int width, int height) {
    if (!hm || !style || !style->landing_outline_valid || !motion || !pixels ||
        (motion->state != 1u && motion->state != 4u) ||
        width != DOS_VGA_FRAME_WIDTH || height != DOS_VGA_FRAME_HEIGHT ||
        hm->navigation.scale > 8u) return;
    holamap_draw_rotated_outline(hm, style, style->landing_outline, 14u,
        motion->x, motion->y, heading, pixels, width, height);
}

void holamap_render_flight_markers(const Holamap *hm,
    const CaptiveCappoFlightStyle *style, const CaptiveNavigationFlight *flight,
    uint32_t *framebuffer, int width, int height) {
    if (!hm || !style || !style->valid || style->palette_index >= PL5_COLORS ||
        !framebuffer || width != DOS_VGA_FRAME_WIDTH || height != DOS_VGA_FRAME_HEIGHT ||
        hm->navigation.scale > 8u) return;
    uint32_t color = pl5_default_palette[style->palette_index];
    if (style->outline_valid) {
        /* CFDE plots the ship's center with D009 before DCA8 draws its outline. */
        holamap_draw_flight_shape(hm, &style->ship, 1u,
            (int16_t)(hm->ship_world_x_16_16 >> 16u),
            (int16_t)(hm->ship_world_y_16_16 >> 16u),
            pl5_default_palette[10], framebuffer, width, height);
    } else
        holamap_draw_flight_shape(hm, &style->ship, 1u,
            (int16_t)(hm->ship_world_x_16_16 >> 16u),
            (int16_t)(hm->ship_world_y_16_16 >> 16u), color, framebuffer, width, height);
    if (flight && flight->active && (flight->phase == 1u || flight->phase == 2u))
        holamap_draw_flight_shape(hm, style->target, 8u, flight->target_x,
            flight->target_y, style->outline_valid ? pl5_default_palette[10] : color,
            framebuffer, width, height);
    if (style->outline_valid)
        holamap_draw_rotated_outline(hm, style, style->ship_outline, 11u,
            hm->ship_world_x_16_16, hm->ship_world_y_16_16, hm->ship_heading,
            framebuffer, width, height);
}

static void holamap_native_background(const Holamap *hm, uint32_t *framebuffer,
                                      int width, int height) {
    if (hm->shell_pixels && width == DOS_VGA_FRAME_WIDTH && height == DOS_VGA_FRAME_HEIGHT) {
        memcpy(framebuffer, hm->shell_pixels, (size_t)width * (size_t)height * sizeof(*framebuffer));
        /* GAMESCRN contains credits in the map window. Keep the console
         * frames above it, including their lower rows at y=28..54. */
        for (int y = CAPPO_NAVIGATION_WORK_TOP;
             y < CAPPO_NAVIGATION_WORK_TOP + (int)CAPPO_NAVIGATION_WORK_HEIGHT; ++y)
            for (int x = CAPPO_NAVIGATION_WORK_LEFT;
                 x < CAPPO_NAVIGATION_WORK_LEFT + (int)CAPPO_NAVIGATION_WORK_WIDTH; ++x)
                framebuffer[y * width + x] = 0xff000000u;
        return;
    }
    for (size_t i = 0; i < (size_t)width * (size_t)height; ++i)
        framebuffer[i] = 0xff000000u;
    const uint32_t border = 0xff405060u;
    for (int x = CAPPO_NAVIGATION_WORK_LEFT - 1; x <= CAPPO_NAVIGATION_WORK_LEFT + 144; ++x) {
        framebuffer[(CAPPO_NAVIGATION_WORK_TOP - 1) * width + x] = border;
        framebuffer[(CAPPO_NAVIGATION_WORK_TOP + 112) * width + x] = border;
    }
    for (int y = CAPPO_NAVIGATION_WORK_TOP; y < CAPPO_NAVIGATION_WORK_TOP + 112; ++y) {
        framebuffer[y * width + CAPPO_NAVIGATION_WORK_LEFT - 1] = border;
        framebuffer[y * width + CAPPO_NAVIGATION_WORK_LEFT + 144] = border;
    }
}

/* Changed views replace the map window while retaining the surrounding
 * console. Use the same clearing for both symbol renderers. */
static void holamap_clear_navigation_window(uint32_t *framebuffer, int width) {
    for (unsigned y = 0; y < CAPPO_NAVIGATION_WORK_HEIGHT; ++y)
        for (unsigned x = 0; x < CAPPO_NAVIGATION_WORK_WIDTH; ++x)
            framebuffer[(y + CAPPO_NAVIGATION_WORK_TOP) * width +
                        x + CAPPO_NAVIGATION_WORK_LEFT] = pl5_default_palette[16];
}

static void holamap_native_cursor(uint32_t *framebuffer, int width) {
    /* D01D draws the eight pixels of C512 around the fixed map cursor. */
    static const int cursor[][2] = {
        {0,-2}, {0,-1}, {-2,0}, {-1,0}, {1,0}, {2,0}, {0,1}, {0,2}
    };
    for (size_t i = 0; i < sizeof(cursor) / sizeof(cursor[0]); ++i)
        holamap_draw_work_point(framebuffer, width, DOS_VGA_FRAME_HEIGHT,
            (uint16_t)(72 + cursor[i][0]), (uint16_t)(56 + cursor[i][1]),
            pl5_default_palette[14]);
}

typedef struct {
    uint32_t *framebuffer;
    int width, height;
} HolamapRevealSurface;

static void holamap_reveal_pixel(uint16_t x, uint16_t y, void *context) {
    HolamapRevealSurface *surface = context;
    holamap_draw_work_point(surface->framebuffer, surface->width, surface->height,
                            x, y, pl5_default_palette[31]);
}

void holamap_render_probe_reveal(const Holamap *hm,
    const CaptiveNavigationReveal *reveal, const CaptiveCappoRevealStyle *style,
    uint32_t *framebuffer, int fb_width, int fb_height) {
    if (!hm || !reveal || !reveal->active || !style || style->point_count < 2u ||
        style->point_count > CAPTIVE_CAPPO_REVEAL_STYLE_MAX_POINTS || !framebuffer ||
        fb_width <= 0 || fb_height <= 0 || hm->navigation.scale > 8u) return;
    HolamapRevealSurface surface = {framebuffer, fb_width, fb_height};
    uint16_t last_x = 0u, last_y = 0u;
    for (size_t i = 0; i < style->point_count; ++i) {
        uint16_t x, y;
        if (!captive_navigation_reveal_project(reveal, (uint8_t)hm->navigation.scale,
                hm->navigation.x, hm->navigation.y, (uint16_t)style->points[i].x,
                (uint16_t)style->points[i].y, &x, &y)) return;
        if (i) captive_navigation_reveal_line(last_x, last_y, x, y,
                                              holamap_reveal_pixel, &surface);
        last_x = x;
        last_y = y;
    }
}

static void holamap_draw_symmetric_symbol(
    uint32_t *framebuffer, int fb_width, int fb_height,
    int32_t origin_x, int32_t origin_y, const uint16_t *pattern,
    size_t pattern_count, uint32_t color) {
    if (origin_x < -80 || origin_x > 223 ||
        origin_y < -110 || origin_y > 181)
        return;
    for (size_t si = 0; si < pattern_count; ++si) {
        int32_t offset = pattern[si];
        const int32_t plots[8][2] = {
            {origin_x + (int32_t)si, origin_y + offset},
            {origin_x - (int32_t)si, origin_y - offset},
            {origin_x - offset, origin_y + (int32_t)si},
            {origin_x + offset, origin_y - (int32_t)si},
            {origin_x + (int32_t)si, origin_y - offset},
            {origin_x - (int32_t)si, origin_y + offset},
            {origin_x - offset, origin_y - (int32_t)si},
            {origin_x + offset, origin_y + (int32_t)si},
        };
        for (size_t vector = 0; vector < 8u; ++vector)
            if (plots[vector][0] >= 0 && plots[vector][0] < 144 &&
                plots[vector][1] >= 0 && plots[vector][1] < 112)
                holamap_draw_work_point(
                    framebuffer, fb_width, fb_height,
                    (uint16_t)plots[vector][0],
                    (uint16_t)plots[vector][1], color);
    }
}

static void holamap_draw_coordinate_symbol(const Holamap *hm,
    uint32_t *framebuffer, int width, int height, uint16_t x, uint16_t y,
    uint32_t color) {
    int16_t sx = (int16_t)x, sy = (int16_t)y;
    if (sx < -16 || sx > 159 || sy < -16 || sy > 127) return;
    for (size_t p = 0; p < CAPTIVE_DOS_NAV_SYMMETRIC_SCALE4_PATTERN_COUNT; ++p)
        holamap_draw_work_point(framebuffer, width, height,
            (uint16_t)(x + hm->symmetric_patterns[3][2u * p]),
            (uint16_t)(y + hm->symmetric_patterns[3][2u * p + 1u]), color);
}

static void holamap_draw_fixed_label(const CaptiveCappoFixedLabel *label, uint32_t *framebuffer,
                                      int width, int height,
                                      uint16_t x, uint16_t y) {
    uint32_t position = (uint32_t)(uint16_t)(x + label->offset_x) << 16u;
    uint16_t row = (uint16_t)(y + label->offset_y);
    uint32_t color = pl5_default_palette[label->palette_index];
    /* D338 falls through to D348 for the fourth pixel of the square. */
    for (size_t i = 0; i < sizeof(label->text) && label->text[i]; ++i) {
        if (label->text[i] != ' ') {
            uint16_t column = (uint16_t)(position >> 16u);
            holamap_draw_work_point(framebuffer, width, height, column, row, color);
            if (label->square) {
                holamap_draw_work_point(framebuffer, width, height, (uint16_t)(column - 1u), row, color);
                holamap_draw_work_point(framebuffer, width, height, (uint16_t)(column - 1u), (uint16_t)(row - 1u), color);
                holamap_draw_work_point(framebuffer, width, height, column, (uint16_t)(row - 1u), color);
            }
        }
        position += label->advance_16_16;
    }
}

static void holamap_draw_scale2_label(const Holamap *hm, uint32_t *framebuffer,
                                      int width, int height, uint16_t x,
                                      uint16_t y, size_t set) {
    const CaptiveCappoNavigationLabels *labels = hm->navigation_labels;
    char text[16];
    int16_t origin_x = (int16_t)x, origin_y = (int16_t)y;
    if (origin_x < -80 || origin_x > 223 || origin_y < -110 || origin_y > 181 ||
        !labels || set > 1u || hm->seed > UINT16_MAX ||
        !captive_navigation_label_generate(&labels->tables, (uint16_t)hm->seed,
                                            set == 0u ? 0x95u : 0x63u, text)) return;
    size_t length = strlen(text);
    if (!length) return;
    uint16_t center = (uint16_t)((uint16_t)((length - 1u) *
                                    labels->center_scale[set]) >> 3u);
    uint32_t position = (uint32_t)(uint16_t)(x - center) << 16u;
    uint16_t row = (uint16_t)(y + labels->offset_y[set]);
    uint32_t color = pl5_default_palette[labels->palette_index];
    for (size_t i = 0; i < length; ++i) {
        uint16_t column = (uint16_t)(position >> 16u);
        if (text[i] != ' ') {
            if (set == 1u) {
                holamap_draw_work_point(framebuffer, width, height, column, row, color);
                holamap_draw_work_point(framebuffer, width, height,
                                        (uint16_t)(column - 1u), row, color);
                holamap_draw_work_point(framebuffer, width, height,
                                        (uint16_t)(column - 1u),
                                        (uint16_t)(row - 1u), color);
                holamap_draw_work_point(framebuffer, width, height,
                                        column, (uint16_t)(row - 1u), color);
            } else {
                for (size_t g = 0; g < CAPTIVE_CAPPO_NAV_GLYPH_COUNT; ++g) {
                    const CaptiveCappoNavigationGlyph *glyph = &labels->glyphs[g];
                    if (glyph->glyph != text[i] || !glyph->valid) continue;
                    for (size_t p = 0; p < glyph->point_count &&
                         p < CAPTIVE_DOS_NAV_GLYPH_POINT_MAX; ++p)
                        holamap_draw_work_point(framebuffer, width, height,
                            (uint16_t)(column + glyph->points[p].x),
                            (uint16_t)(row + glyph->points[p].y), color);
                    break;
                }
            }
        }
        position += labels->advance[set];
    }
}

/* Reference PNGs may contain the captured VGA color with display scaling. */
static bool holamap_grid_color(uint32_t color) {
    if (color == pl5_default_palette[20]) return true;
    unsigned r = (color >> 16) & 255u;
    unsigned g = (color >> 8) & 255u;
    unsigned b = color & 255u;
    return r >= 60u && r <= 145u && g >= 30u && g <= 100u &&
           b >= 15u && b <= 65u && r > g && g > b;
}

/* D21E updates the mission number in the C920 title and draws the title. */
static void holamap_draw_coordinate_label(const Holamap *hm,
    uint32_t *framebuffer, int width, int height) {
    const CaptiveCappoNavigationLabels *labels = hm->navigation_labels;
    if (hm->navigation.scale < 6u || hm->navigation.scale > 8u ||
        !labels || !labels->coordinate_valid || hm->seed > UINT16_MAX)
        return;
    if (hm->reference_rgba && hm->navigation.scale == 8u &&
        hm->navigation.x == 72u && hm->navigation.y == 56u && hm->seed == 0u)
        return;
    unsigned style = hm->navigation.scale - 6u;
    int32_t shift = holamap_arithmetic_shift(-0x2e00, hm->navigation.scale);
    uint16_t x = (uint16_t)(hm->navigation.x + shift);
    uint16_t y = (uint16_t)(hm->navigation.y + shift);
    if ((int16_t)y < -15 || (int16_t)y > 137) return;
    uint32_t position = (uint32_t)x << 16u;
    uint16_t value = (uint16_t)(hm->seed + 1u);
    static const unsigned divisors[4] = {1000u, 100u, 10u, 1u};
    const CaptiveCappoNavigationGlyph *glyphs = style < 2u
        ? labels->coordinate_glyphs[style] : labels->glyphs;
    char title[sizeof(labels->mission_title)];
    memcpy(title, labels->mission_title, sizeof(title));
    title[sizeof(title) - 1u] = '\0';
    for (unsigned digit = 0; digit < 4u; ++digit) {
        unsigned count = 0;
        while (value < 0x8000u && value >= divisors[digit]) {
            value = (uint16_t)(value - divisors[digit]);
            ++count;
        }
        title[16u + digit] = (char)(0x30u + count);
    }
    for (size_t letter = 0; title[letter]; ++letter) {
        char ch = title[letter];
        for (size_t i = 0; i < CAPTIVE_CAPPO_NAV_GLYPH_COUNT; ++i) {
            const CaptiveCappoNavigationGlyph *glyph = &glyphs[i];
            if (!glyph->valid || glyph->glyph != ch) continue;
            uint16_t column = (uint16_t)(position >> 16u);
            for (size_t p = 0; p < glyph->point_count; ++p)
                holamap_draw_work_point(framebuffer, width, height,
                    (uint16_t)(column + glyph->points[p].x),
                    (uint16_t)(y + glyph->points[p].y), pl5_default_palette[17]);
            break;
        }
        position += labels->coordinate_advance[style];
    }
}

static void holamap_render_navigation_grid(const Holamap *hm,
    uint32_t *framebuffer, int fb_width) {
    if (hm->reference_rgba) {
        /* Remove the opening D21E label before composing the current view.
         * At scales 0 through 5 the original omits it entirely. */
        if (hm->navigation.scale != 8u || hm->navigation.x != 72u ||
            hm->navigation.y != 56u || hm->seed != 0u || hm->discovery_mask != 1u) {
            for (int y = 62; y <= 66; ++y)
                for (int x = 57; x <= 155; ++x) {
                    size_t at = (size_t)y * (size_t)fb_width + (size_t)x;
                    uint32_t color = framebuffer[at];
                    unsigned red = (color >> 16) & 255u;
                    unsigned green = (color >> 8) & 255u;
                    unsigned blue = color & 255u;
                    if (red >= 128u && red == green && green == blue)
                        framebuffer[at] = pl5_default_palette[16];
                }
        }
        /* The VGA screen contains static artwork beneath the navigation grid.
         * Remove the opening grid at its original positions, preserving the
         * surrounding artwork, then draw the grid for the current transform. */
        uint32_t grid[CAPTIVE_NAVIGATION_GRID_WIDTH * CAPTIVE_NAVIGATION_GRID_HEIGHT] = {0};
        captive_navigation_grid_draw(grid, CAPTIVE_NAVIGATION_GRID_WIDTH, 8u, 72u, 56u, 1u);
        for (unsigned y = 0; y < CAPTIVE_NAVIGATION_GRID_HEIGHT; ++y)
            for (unsigned x = 0; x < CAPTIVE_NAVIGATION_GRID_WIDTH; ++x) {
                size_t at = (size_t)(y + CAPPO_NAVIGATION_WORK_TOP) * (size_t)fb_width +
                            x + CAPPO_NAVIGATION_WORK_LEFT;
                if (grid[y * CAPTIVE_NAVIGATION_GRID_WIDTH + x] &&
                    holamap_grid_color(framebuffer[at]))
                    framebuffer[at] = pl5_default_palette[16];
            }
    }
    if (!hm->reference_rgba) {
        captive_navigation_grid_draw(framebuffer + CAPPO_NAVIGATION_WORK_TOP * fb_width +
                                    CAPPO_NAVIGATION_WORK_LEFT, (size_t)fb_width,
                                    hm->navigation.scale, hm->navigation.x,
                                    hm->navigation.y, pl5_default_palette[20]);
        return;
    }
    uint32_t current[CAPTIVE_NAVIGATION_GRID_WIDTH * CAPTIVE_NAVIGATION_GRID_HEIGHT] = {0};
    captive_navigation_grid_draw(current, CAPTIVE_NAVIGATION_GRID_WIDTH,
        hm->navigation.scale, hm->navigation.x, hm->navigation.y, 1u);
    for (unsigned y = 0; y < CAPTIVE_NAVIGATION_GRID_HEIGHT; ++y)
        for (unsigned x = 0; x < CAPTIVE_NAVIGATION_GRID_WIDTH; ++x) {
            if (!current[y * CAPTIVE_NAVIGATION_GRID_WIDTH + x]) continue;
            size_t at = (size_t)(y + CAPPO_NAVIGATION_WORK_TOP) * (size_t)fb_width +
                        x + CAPPO_NAVIGATION_WORK_LEFT;
            /* The cursor and other overlays are above the grid. */
            uint32_t color = framebuffer[at];
            unsigned r = (color >> 16) & 255u;
            unsigned g = (color >> 8) & 255u;
            unsigned b = color & 255u;
            if (r <= 24u && g <= 24u && b <= 24u)
                framebuffer[at] = pl5_default_palette[20];
        }
}

bool holamap_render_navigation_points(const Holamap *hm,
                                             uint32_t *framebuffer,
                                             int fb_width, int fb_height) {
    bool scale0124 = hm && hm->symmetric_patterns_valid &&
                     (hm->navigation.scale != 1u ||
                      hm->six_point_pattern_valid) &&
                     hm->navigation_symbol_mode == 0xFFU &&
                     ((hm->navigation.scale == 0u &&
                       hm->navigation_symbol_limit == 0x97U) ||
                      (hm->navigation.scale == 1u &&
                       hm->navigation_symbol_limit == 0x97U) ||
                      (hm->navigation.scale == 2u &&
                       (hm->navigation_symbol_limit == 0x1FU ||
                        hm->navigation_symbol_limit == 0x97U)) ||
                      (hm->navigation.scale == 4u &&
                       hm->navigation_symbol_limit == 0x96U));
    bool scale3 = hm && hm->navigation.scale == 3u &&
                  (hm->six_point_pattern_valid || hm->eight_point_pattern_valid) &&
                  hm->navigation_symbol_mode != 0u &&
                  hm->navigation_symbol_limit == 0x97u;
    bool scale5 = hm && hm->navigation.scale == 5u &&
                  hm->eight_point_pattern_valid &&
                  hm->navigation_symbol_mode == 0xFFu &&
                  hm->navigation_symbol_limit == 0x96u;
    if (!hm || !framebuffer || !hm->navigation_points_valid ||
        ((!scale0124 && !scale3 && !scale5) &&
         (hm->navigation.scale < 6u || hm->navigation.scale > 8u)) ||
        ((hm->navigation.scale == 0u || hm->navigation.scale == 1u ||
          hm->navigation.scale == 2u ||
          hm->navigation.scale == 4u) && !scale0124) ||
        (hm->navigation.scale == 3u && !scale3) ||
        (hm->navigation.scale == 5u && !scale5) ||
        hm->reference_width != DOS_VGA_FRAME_WIDTH ||
        hm->reference_height != DOS_VGA_FRAME_HEIGHT ||
        fb_width != DOS_VGA_FRAME_WIDTH || fb_height != DOS_VGA_FRAME_HEIGHT ||
        (hm->reference_rgba && hm->discovery_mask == 1u &&
         hm->navigation.scale == 8u && hm->navigation.x == 0x48u &&
         hm->navigation.y == 0x38u &&
         (!hm->reference_navigation_points_valid ||
          memcmp(&hm->navigation_points, &hm->reference_navigation_points,
                 sizeof(hm->navigation_points)) == 0)))
        return false;

    CaptiveDosNavigationMapPoint points[CAPTIVE_NAVIGATION_POINT_A_COUNT];
    CaptiveDosNavigationMapPoint reference_points[CAPTIVE_NAVIGATION_POINT_A_COUNT];
    const CaptiveNavigationPointSets *reference = hm->reference_navigation_points_valid
        ? &hm->reference_navigation_points : &hm->navigation_points;
    CaptiveDosNavigationScreenPoint opening[CAPTIVE_NAVIGATION_POINT_A_COUNT];
    CaptiveDosNavigationScreenPoint current[CAPTIVE_NAVIGATION_POINT_A_COUNT];
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i) {
        points[i] = (CaptiveDosNavigationMapPoint){
            .world_x = hm->navigation_points.set_a[i].x,
            .world_y = hm->navigation_points.set_a[i].y,
            .marker_type = 0,
        };
        reference_points[i] = (CaptiveDosNavigationMapPoint){
            .world_x = reference->set_a[i].x,
            .world_y = reference->set_a[i].y,
            .marker_type = 0,
        };
    }
    const CaptiveDosNavigationState opening_view = {
        .scale = 8u, .x = 0x48u, .y = 0x38u,
    };
    if (!captive_dos_navigation_points_project(
            reference_points, CAPTIVE_NAVIGATION_POINT_A_COUNT, &opening_view,
            opening, CAPTIVE_NAVIGATION_POINT_A_COUNT) ||
        !captive_dos_navigation_points_project(
            points, CAPTIVE_NAVIGATION_POINT_A_COUNT, &hm->navigation,
            current, CAPTIVE_NAVIGATION_POINT_A_COUNT))
        return false;

    /* Scale 2 also supports D710's C444=0x1F label continuation.
     * The other supported symbol scales return before label drawing. */
    uint32_t point_colors[CAPTIVE_NAVIGATION_POINT_A_COUNT];
    uint32_t fallback_color = 0;
    bool fallback_has_color = false;
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i) {
        int x, y;
        point_colors[i] = 0;
        if (!holamap_projected_pixel(&opening[i], &x, &y) || !hm->reference_rgba) continue;
        uint32_t color = holamap_reference_pixel(hm, x, y);
        /* Black is a valid VGA pixel. Keep it as a fallback when every
         * opening point is black, while preferring a visible color when
         * one is available. Zero remains the missing-color sentinel. */
        point_colors[i] = color;
        if (!fallback_color) fallback_color = color;
        if ((color & 0x00FFFFFFu) != 0 && !fallback_has_color) {
            fallback_color = color;
            fallback_has_color = true;
        }
    }
    /* The opening image supplies the erase colors. The point passes use
     * CAPPO's palette table independently of the pixels in that image. */
    bool source_palette = hm->navigation_labels &&
                          hm->navigation_labels->point_palette[0] < 32u &&
                          hm->navigation_labels->point_palette[1] < 32u;
    if (source_palette) {
        fallback_color = pl5_default_palette[
            hm->navigation_labels->point_palette[0]];
        for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
            point_colors[i] = fallback_color;
    }
    if (!hm->reference_rgba && !source_palette) fallback_color = 0xffaaaaaau;
    if (hm->navigation.scale == 2u && hm->navigation_labels) {
        for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
            point_colors[i] = fallback_color;
    }
    if (!fallback_color) return false;

    if (hm->reference_rgba) {
        holamap_render_reference_frame(hm->reference_rgba, hm->reference_width,
                                       hm->reference_height, framebuffer,
                                       fb_width, fb_height);
        /* Scales 6 and 7 retain underlying opening pixels in live comparisons.
         * Other changed views replace the map work window. */
        bool centered = hm->navigation.x == 72u && hm->navigation.y == 56u &&
                        hm->seed == 0u && hm->discovery_mask == 1u;
        if (hm->navigation.scale != 6u && hm->navigation.scale != 7u &&
            !(centered && hm->navigation.scale == 8u)) {
            holamap_clear_navigation_window(framebuffer, fb_width);
        }
    } else {
        /* Native navigation remains usable without an optional capture. */
        holamap_native_background(hm, framebuffer, fb_width, fb_height);
    }

    /* Opening point callbacks plot at the projected origins. Clear their
     * pixels before drawing the current grid and symbols. */
    if (hm->reference_rgba) {
        for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i) {
            int x, y;
            if (!holamap_projected_pixel(&opening[i], &x, &y)) continue;
            uint32_t color = holamap_reference_pixel(hm, x, y);
            if ((!source_palette && color != pl5_default_palette[20]) ||
                color == pl5_default_palette[17] || color == pl5_default_palette[31])
                framebuffer[(size_t)y * (size_t)fb_width + (size_t)x] =
                    pl5_default_palette[16];
        }
    }
    if (hm->reference_rgba && hm->navigation.scale >= 6u)
        for (int y = 109; y <= 113; ++y)
            for (int x = 102; x <= 106; ++x) {
                size_t at = (size_t)y * (size_t)fb_width + (size_t)x;
                if (framebuffer[at] == pl5_default_palette[14] ||
                    framebuffer[at] == pl5_default_palette[31])
                    framebuffer[at] = pl5_default_palette[16];
            }
    holamap_render_navigation_grid(hm, framebuffer, fb_width);
    holamap_draw_coordinate_label(hm, framebuffer, fb_width, fb_height);

    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i) {
        uint32_t color = point_colors[i] ? point_colors[i] : fallback_color;
        if (scale0124) {
            size_t set, count;
            if (hm->navigation.scale == 0u) {
                set = 0u;
                count = CAPTIVE_DOS_NAV_SYMMETRIC_SCALE0_PATTERN_COUNT;
            } else if (hm->navigation.scale == 1u) {
                set = 1u;
                count = CAPTIVE_DOS_NAV_SYMMETRIC_SCALE1_PATTERN_COUNT;
            } else if (hm->navigation.scale == 2u) {
                set = 2u;
                count = CAPTIVE_DOS_NAV_SYMMETRIC_SCALE2_PATTERN_COUNT;
            } else {
                set = 3u;
                count = CAPTIVE_DOS_NAV_SYMMETRIC_SCALE4_PATTERN_COUNT;
            }
            if (hm->navigation.scale == 4u) {
                /* D456 passes twenty consecutive coordinate pairs to D3DF.
                 * The other symbol callbacks use D3F2's symmetry instead. */
                int16_t x = (int16_t)current[i].x, y = (int16_t)current[i].y;
                holamap_draw_coordinate_symbol(hm, framebuffer, fb_width, fb_height,
                                               current[i].x, current[i].y, color);
                if (hm->scale4_label.valid && x >= -16 && x <= 159 && y >= -16 && y <= 127)
                    holamap_draw_fixed_label(&hm->scale4_label, framebuffer,
                        fb_width, fb_height, current[i].x, current[i].y);
            } else {
                holamap_draw_symmetric_symbol(
                    framebuffer, fb_width, fb_height,
                    (int16_t)current[i].x, (int16_t)current[i].y,
                    hm->symmetric_patterns[set], count, color);
            }
            if (hm->navigation.scale == 2u &&
                (int16_t)current[i].x >= -80 && (int16_t)current[i].x <= 223 &&
                (int16_t)current[i].y >= -110 && (int16_t)current[i].y <= 181) {
                /* The first point pass uses C442=0 and D710's scale-2
                 * metadata pixel before drawing the label. */
                CaptiveNavigationPointMetadata meta = hm->navigation_points.metadata_a[i];
                int16_t dx = (int16_t)holamap_arithmetic_shift(
                    (int32_t)(meta.marker_x & 31u) * 2 - 30, 2);
                int16_t dy = (int16_t)holamap_arithmetic_shift(
                    (int32_t)(meta.marker_y & 31u) * 2 - 30, 2);
                holamap_draw_work_point(framebuffer, fb_width, fb_height,
                    (uint16_t)(current[i].x + dx), (uint16_t)(current[i].y + dy), color);
                holamap_draw_scale2_label(hm, framebuffer, fb_width, fb_height,
                                         current[i].x, current[i].y, 0u);
            }
            continue;
        }
        if (scale5) {
            int16_t origin_x = (int16_t)current[i].x;
            int16_t origin_y = (int16_t)current[i].y;
            if (origin_x < -16 || origin_x > 159 ||
                origin_y <= -16 || origin_y > 127) continue;
            for (size_t vector = 0; vector < 8u; ++vector)
                holamap_draw_work_point(framebuffer, fb_width, fb_height,
                    (uint16_t)(current[i].x + hm->eight_point_pattern[vector].dx),
                    (uint16_t)(current[i].y + hm->eight_point_pattern[vector].dy),
                    color);
            /* The A pass runs with C442 cleared (CDE4). D3C7 enters
             * D710 with BX=10, which skips the label in that mode. The
             * final C442 value in a dump belongs to the later B pass. */
            continue;
        }
        if (scale3) {
            if (!hm->six_point_pattern_valid) {
                holamap_draw_work_point(framebuffer, fb_width, fb_height,
                                        current[i].x, current[i].y, color);
                continue;
            }
            int16_t origin_x = (int16_t)current[i].x;
            int16_t origin_y = (int16_t)current[i].y;
            if (origin_x < -16 || origin_x > 159 ||
                origin_y < -16 || origin_y > 127)
                continue;
            for (uint16_t si = 0; si <= 5u; ++si) {
                uint16_t offset = hm->six_point_pattern[si];
                const uint16_t x = current[i].x;
                const uint16_t y = current[i].y;
                const uint16_t plots[8][2] = {
                    {(uint16_t)(x + si), (uint16_t)(y + offset)},
                    {(uint16_t)(x - si), (uint16_t)(y - offset)},
                    {(uint16_t)(x - offset), (uint16_t)(y + si)},
                    {(uint16_t)(x + offset), (uint16_t)(y - si)},
                    {(uint16_t)(x + si), (uint16_t)(y - offset)},
                    {(uint16_t)(x - si), (uint16_t)(y + offset)},
                    {(uint16_t)(x - offset), (uint16_t)(y - si)},
                    {(uint16_t)(x + offset), (uint16_t)(y + si)},
                };
                for (size_t vector = 0; vector < 8u; ++vector)
                    holamap_draw_work_point(framebuffer, fb_width, fb_height,
                                            plots[vector][0], plots[vector][1],
                                            color);
            }
            continue;
        }
        int x, y;
        if (hm->navigation.scale != 6u &&
            !holamap_projected_pixel(&current[i], &x, &y)) continue;
        holamap_draw_work_point(framebuffer, fb_width, fb_height,
                                current[i].x, current[i].y, color);
        if (hm->navigation.scale == 6u) {
            holamap_draw_work_point(framebuffer, fb_width, fb_height,
                                    (uint16_t)(current[i].x - 1u),
                                    current[i].y, color);
            holamap_draw_work_point(framebuffer, fb_width, fb_height,
                                    (uint16_t)(current[i].x - 1u),
                                    (uint16_t)(current[i].y - 1u), color);
            holamap_draw_work_point(framebuffer, fb_width, fb_height,
                                    current[i].x, (uint16_t)(current[i].y - 1u), color);
        }
        /* CF26 plots enabled discovery markers after the point callback. */
        if (hm->navigation.marker_enabled && captive_navigation_marker_discovered(
                hm->navigation.marker_mask, hm->navigation_points.metadata_a[i].type))
            holamap_draw_work_point(framebuffer, fb_width, fb_height,
                                   current[i].x, current[i].y,
                                   pl5_default_palette[0x1Fu]);
    }
    if (scale0124 || scale3 || scale5 || hm->navigation.scale >= 6u) {
        uint32_t set_b_color = source_palette
            ? pl5_default_palette[hm->navigation_labels->point_palette[1]]
            : fallback_color;
        CaptiveDosNavigationMapPoint set_b[CAPTIVE_NAVIGATION_POINT_B_COUNT];
        CaptiveDosNavigationScreenPoint projected_b[
            CAPTIVE_NAVIGATION_POINT_B_COUNT];
        for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i) {
            set_b[i] = (CaptiveDosNavigationMapPoint){
                .world_x = hm->navigation_points.set_b[i].x,
                .world_y = hm->navigation_points.set_b[i].y,
                .marker_type = 0,
            };
        }
        if (!captive_dos_navigation_points_project(
                set_b, CAPTIVE_NAVIGATION_POINT_B_COUNT, &hm->navigation,
                projected_b, CAPTIVE_NAVIGATION_POINT_B_COUNT))
            return false;
        for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i) {
                if (!projected_b[i].visible && !scale0124) continue;
                if (scale0124) {
                    int32_t origin_x = (int16_t)projected_b[i].x;
                    int32_t origin_y = (int16_t)projected_b[i].y;
                    if (hm->navigation.scale == 0u) {
                        holamap_draw_symmetric_symbol(
                            framebuffer, fb_width, fb_height,
                            origin_x, origin_y, hm->symmetric_patterns[2],
                            CAPTIVE_DOS_NAV_SYMMETRIC_SCALE2_PATTERN_COUNT,
                            set_b_color);
                    } else if (hm->navigation.scale == 1u) {
                        holamap_draw_symmetric_symbol(
                            framebuffer, fb_width, fb_height,
                            origin_x, origin_y, hm->six_point_pattern,
                            CAPTIVE_DOS_NAV_SIX_POINT_PATTERN_COUNT,
                            set_b_color);
                    } else if (hm->navigation.scale == 2u) {
                        holamap_draw_coordinate_symbol(hm, framebuffer,
                            fb_width, fb_height, projected_b[i].x,
                            projected_b[i].y, set_b_color);
                        holamap_draw_scale2_label(hm, framebuffer, fb_width,
                            fb_height, projected_b[i].x, projected_b[i].y, 1u);
                    } else {
                        if (origin_x < -16 || origin_x > 159 ||
                            origin_y < -16 || origin_y > 127)
                            continue;
                        holamap_draw_work_point(
                            framebuffer, fb_width, fb_height,
                            projected_b[i].x, projected_b[i].y,
                            set_b_color);
                        holamap_draw_work_point(
                            framebuffer, fb_width, fb_height,
                            (uint16_t)(projected_b[i].x - 1u),
                            projected_b[i].y, set_b_color);
                        holamap_draw_work_point(
                            framebuffer, fb_width, fb_height,
                            (uint16_t)(projected_b[i].x - 1u),
                            (uint16_t)(projected_b[i].y - 1u), set_b_color);
                    }
                    continue;
                }
                if (hm->navigation.scale >= 7u) {
                    /* Set B's callback returns immediately at these scales.
                     * CF26 still runs the independent discovery overlay. */
                    if (hm->navigation.marker_enabled && captive_navigation_marker_discovered(
                            hm->navigation.marker_mask, hm->navigation_points.metadata_b[i].type))
                        holamap_draw_work_point(framebuffer, fb_width, fb_height,
                            projected_b[i].x, projected_b[i].y, pl5_default_palette[31]);
                } else if (scale5) {
                    /* At scale 5 set B selects D34C, the single-pixel
                     * callback. Only set A uses D3C7's eight-point pattern. */
                    holamap_draw_work_point(framebuffer, fb_width, fb_height,
                                            projected_b[i].x, projected_b[i].y,
                                            set_b_color);
                } else if (scale3) {
                    if (!hm->eight_point_pattern_valid) {
                        holamap_draw_work_point(framebuffer, fb_width, fb_height,
                            projected_b[i].x, projected_b[i].y, set_b_color);
                        continue;
                    }
                    int16_t origin_x = (int16_t)projected_b[i].x;
                    int16_t origin_y = (int16_t)projected_b[i].y;
                    if (origin_x < -16 || origin_x > 159 ||
                        origin_y < -16 || origin_y > 127)
                        continue;
                    for (size_t vector = 0; vector < 8u; ++vector)
                        holamap_draw_work_point(
                            framebuffer, fb_width, fb_height,
                            (uint16_t)(projected_b[i].x +
                                hm->eight_point_pattern[vector].dx),
                            (uint16_t)(projected_b[i].y +
                                hm->eight_point_pattern[vector].dy),
                            set_b_color);
                } else {
                    holamap_draw_work_point(framebuffer, fb_width, fb_height,
                                            projected_b[i].x, projected_b[i].y,
                                            set_b_color);
                    if (hm->navigation.marker_enabled && captive_navigation_marker_discovered(
                            hm->navigation.marker_mask,
                            hm->navigation_points.metadata_b[i].type))
                        holamap_draw_work_point(
                            framebuffer, fb_width, fb_height,
                            projected_b[i].x, projected_b[i].y,
                            pl5_default_palette[0x1Fu]);
                }
        }
    }
    holamap_native_cursor(framebuffer, fb_width);
    return true;
}

/* A usable native map when a zoom's optional symbol patterns are missing.
 * Projection and discovery still use the decoded navigation state. */
static void holamap_render_native_points(const Holamap *hm, uint32_t *fb,
                                        int width, int height, bool preserve_frame) {
    if (width != DOS_VGA_FRAME_WIDTH || height != DOS_VGA_FRAME_HEIGHT) return;
    if (!preserve_frame) holamap_native_background(hm, fb, width, height);
    if (preserve_frame) {
        CaptiveDosNavigationMapPoint original[CAPTIVE_NAVIGATION_POINT_A_COUNT];
        CaptiveDosNavigationScreenPoint projected[CAPTIVE_NAVIGATION_POINT_A_COUNT];
        const CaptiveNavigationPointSets *reference = hm->reference_navigation_points_valid
            ? &hm->reference_navigation_points : &hm->navigation_points;
        CaptiveDosNavigationState opening = {.scale = 8u, .x = 72u, .y = 56u};
        for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
            original[i] = (CaptiveDosNavigationMapPoint){
                .world_x = reference->set_a[i].x, .world_y = reference->set_a[i].y};
        if (captive_dos_navigation_points_project(original,
                CAPTIVE_NAVIGATION_POINT_A_COUNT, &opening, projected,
                CAPTIVE_NAVIGATION_POINT_A_COUNT)) {
            for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i) {
                int x, y;
                if (!holamap_projected_pixel(&projected[i], &x, &y)) continue;
                uint32_t color = holamap_reference_pixel(hm, x, y);
                if (color == pl5_default_palette[17] || color == pl5_default_palette[31])
                    fb[y * width + x] = pl5_default_palette[16];
            }
        }
    }
    holamap_render_navigation_grid(hm, fb, width);
    holamap_draw_coordinate_label(hm, fb, width, height);
    if (hm->navigation.scale <= 8u) {
        /* Draw discovery markers last so coincident points cannot hide them. */
        for (unsigned pass = 0u; pass < 2u; ++pass)
        for (unsigned set = 0u; set < 2u; ++set) {
            size_t count = set ? CAPTIVE_NAVIGATION_POINT_B_COUNT : CAPTIVE_NAVIGATION_POINT_A_COUNT;
            CaptiveDosNavigationMapPoint points[CAPTIVE_NAVIGATION_POINT_B_COUNT];
            CaptiveDosNavigationScreenPoint projected[CAPTIVE_NAVIGATION_POINT_B_COUNT];
            for (size_t i = 0; i < count; ++i) {
                CaptiveNavigationPoint p = set ? hm->navigation_points.set_b[i]
                                               : hm->navigation_points.set_a[i];
                points[i] = (CaptiveDosNavigationMapPoint){.world_x = p.x, .world_y = p.y};
            }
            if (!captive_dos_navigation_points_project(points, count, &hm->navigation,
                                                        projected, count)) continue;
            for (size_t i = 0; i < count; ++i) {
                if (!projected[i].visible) continue;
                uint8_t type = set ? hm->navigation_points.metadata_b[i].type
                                   : hm->navigation_points.metadata_a[i].type;
                bool discovered = captive_navigation_marker_discovered(hm->discovery_mask, type);
                if (pass && !discovered) continue;
                uint32_t color = 0xffaaaaaau;
                if (hm->navigation_labels &&
                    hm->navigation_labels->point_palette[set] < PL5_COLORS)
                    color = pl5_default_palette[hm->navigation_labels->point_palette[set]];
                else if (preserve_frame && !pass) {
                    const CaptiveNavigationPointSets *reference = hm->reference_navigation_points_valid
                        ? &hm->reference_navigation_points : &hm->navigation_points;
                    CaptiveNavigationPoint original = set ? reference->set_b[i] : reference->set_a[i];
                    CaptiveDosNavigationMapPoint source = {.world_x = original.x, .world_y = original.y};
                    CaptiveDosNavigationState opening = {.scale = 8u, .x = 0x48u, .y = 0x38u};
                    CaptiveDosNavigationScreenPoint projected_source;
                    int sx, sy;
                    if (captive_dos_navigation_points_project(&source, 1u, &opening,
                            &projected_source, 1u) &&
                        holamap_projected_pixel(&projected_source, &sx, &sy)) {
                        uint32_t original_color = holamap_reference_pixel(hm, sx, sy);
                        if (original_color & 0x00ffffffu) color = original_color;
                    }
                }
                if (pass) color = pl5_default_palette[31];
                holamap_draw_work_point(fb, width, height, projected[i].x, projected[i].y, color);
            }
        }
    }
    holamap_native_cursor(fb, width);
}

void holamap_render(const Holamap *hm, uint32_t *framebuffer,
                    int fb_width, int fb_height) {
    if (!hm || !framebuffer ||
        fb_width <= 0 || fb_height <= 0)
        return;
    if (!hm->reference_rgba) {
        if (!hm->navigation_points_valid) return;
        Holamap native = *hm;
        native.reference_width = DOS_VGA_FRAME_WIDTH;
        native.reference_height = DOS_VGA_FRAME_HEIGHT;
        if (!holamap_render_navigation_points(&native, framebuffer, fb_width, fb_height))
            holamap_render_native_points(hm, framebuffer, fb_width, fb_height, false);
        holamap_draw_reserved_destination(hm, framebuffer, fb_width, fb_height);
        return;
    }
    if (hm->reference_width <= 0 || hm->reference_height <= 0) return;

    /* Only runtime-authenticated callback pairs with a verified D710 early
     * return are composed over the opening frame. */
    if (holamap_render_navigation_points(hm, framebuffer, fb_width, fb_height)) {
        holamap_draw_reserved_destination(hm, framebuffer, fb_width, fb_height);
        return;
    }
    holamap_render_reference_frame(hm->reference_rgba,
                                   hm->reference_width,
                                   hm->reference_height,
                                   framebuffer, fb_width, fb_height);
    bool centered = hm->navigation.x == 72u && hm->navigation.y == 56u &&
        hm->discovery_mask == 1u && (!hm->reference_navigation_points_valid ||
        memcmp(&hm->navigation_points, &hm->reference_navigation_points,
               sizeof(hm->navigation_points)) == 0);
    if (fb_width == DOS_VGA_FRAME_WIDTH && fb_height == DOS_VGA_FRAME_HEIGHT &&
        hm->navigation.scale != 6u && hm->navigation.scale != 7u &&
        !(centered && hm->navigation.scale == 8u))
        holamap_clear_navigation_window(framebuffer, fb_width);
    /* Unsupported symbol styles still need to follow the live projection.
     * Keep the authentic opening frame unchanged at its original view. */
    bool opening_view = hm->discovery_mask == 1u && hm->navigation.scale == 8u &&
        hm->navigation.x == 0x48u && hm->navigation.y == 0x38u &&
        (!hm->reference_navigation_points_valid ||
         memcmp(&hm->navigation_points, &hm->reference_navigation_points,
                sizeof(hm->navigation_points)) == 0);
    if (hm->navigation_points_valid && !opening_view &&
        hm->reference_width == DOS_VGA_FRAME_WIDTH &&
        hm->reference_height == DOS_VGA_FRAME_HEIGHT)
        holamap_render_native_points(hm, framebuffer, fb_width, fb_height, true);
    holamap_draw_reserved_destination(hm, framebuffer, fb_width, fb_height);
}

bool holamap_render_cappo_points(const uint8_t *memory, size_t memory_size,
                                 uint16_t ds_segment, uint16_t cs_segment,
                                 uint32_t *framebuffer, int fb_width,
                                 int fb_height) {
    if (!memory || !framebuffer || memory_size != DOS_VGA_MEMORY_SIZE ||
        fb_width != DOS_VGA_FRAME_WIDTH || fb_height != DOS_VGA_FRAME_HEIGHT)
        return false;

    CaptiveDosNavigationState state;
    CaptiveDosNavigationCallbacks set_a_callbacks, set_b_callbacks;
    if (!captive_dos_navigation_decode(memory, memory_size, ds_segment, &state) ||
        !captive_dos_navigation_callbacks_decode(
            memory, memory_size, ds_segment, CAPTIVE_DOS_NAV_POINTS_A,
            &set_a_callbacks) ||
        !captive_dos_navigation_callbacks_decode(
            memory, memory_size, ds_segment, CAPTIVE_DOS_NAV_POINTS_B,
            &set_b_callbacks))
        return false;

    uint16_t callback_a = set_a_callbacks.code_offsets[state.scale];
    uint16_t callback_b = set_b_callbacks.code_offsets[state.scale];
    /* Only combinations recovered from CAPPO are composited. Unknown zoom
     * callbacks fail closed rather than displaying a partial or guessed map. */
    bool scale3_symbols = state.scale == 3u &&
        callback_a == CAPTIVE_DOS_NAV_SYMMETRIC_POINT_CALLBACK &&
        callback_b == CAPTIVE_DOS_NAV_EIGHT_POINT_CALLBACK;
    bool scale0124_symbols =
        (state.scale == 0u &&
         callback_a == CAPTIVE_DOS_NAV_SYMMETRIC_SCALE0_CALLBACK &&
         callback_b == CAPTIVE_DOS_NAV_SYMMETRIC_SCALE2_CALLBACK) ||
        (state.scale == 1u &&
         callback_a == CAPTIVE_DOS_NAV_SYMMETRIC_SCALE1_CALLBACK &&
         callback_b == CAPTIVE_DOS_NAV_SYMMETRIC_POINT_CALLBACK) ||
        (state.scale == 2u &&
         callback_a == CAPTIVE_DOS_NAV_SYMMETRIC_SCALE2_CALLBACK &&
         callback_b == CAPTIVE_DOS_NAV_SYMMETRIC_SCALE4_CALLBACK) ||
        (state.scale == 4u &&
         callback_a == CAPTIVE_DOS_NAV_SYMMETRIC_SCALE4_CALLBACK &&
         callback_b == CAPTIVE_DOS_NAV_THREE_PIXEL_CALLBACK);
    if (!scale3_symbols &&
        !scale0124_symbols &&
        !((callback_a == CAPTIVE_DOS_NAV_CHUNKY_POINT_CALLBACK ||
           callback_a == CAPTIVE_DOS_NAV_THREE_PIXEL_CALLBACK ||
           callback_a == CAPTIVE_DOS_NAV_EIGHT_POINT_CALLBACK) &&
          (callback_b == CAPTIVE_DOS_NAV_CHUNKY_POINT_CALLBACK ||
           callback_b == CAPTIVE_DOS_NAV_NOOP_POINT_CALLBACK)))
        return false;

    uint8_t work[CAPTIVE_DOS_NAV_WORK_WIDTH * CAPTIVE_DOS_NAV_WORK_HEIGHT] = {0};
    uint8_t coverage[CAPTIVE_DOS_NAV_WORK_WIDTH * CAPTIVE_DOS_NAV_WORK_HEIGHT] = {0};
    if (!captive_dos_navigation_point_set_plot_covered(
            memory, memory_size, ds_segment, cs_segment, &state,
            CAPTIVE_DOS_NAV_POINTS_A, work, sizeof(work),
            coverage, sizeof(coverage)) ||
        !captive_dos_navigation_point_set_plot_covered(
            memory, memory_size, ds_segment, cs_segment, &state,
            CAPTIVE_DOS_NAV_POINTS_B, work, sizeof(work),
            coverage, sizeof(coverage)))
        return false;

    /* The recovered CAPPO work window is 144x112 inside a 160-byte row.
     * The original blit starts at the navigation frame origin. */
    uint32_t original[DOS_VGA_FRAME_SIZE];
    if (!dos_vga_reference_decode(memory, memory_size, original,
                                  DOS_VGA_FRAME_SIZE))
        return false;
    memcpy(framebuffer, original, sizeof(original));
    const int left = CAPPO_NAVIGATION_WORK_LEFT, top = CAPPO_NAVIGATION_WORK_TOP;
    const size_t code_base = (size_t)cs_segment * 16U;
    if (code_base + 0x000AU >= memory_size) return false;
    bool planar_mode = memory[code_base + 0x000AU] != 0U;
    static const size_t plane_offsets[4] = {
        0x1A40u, 0x1180u, 0x08C0u, 0x0000u,
    };
    for (int y = 0; y < (int)CAPTIVE_DOS_NAV_WORK_HEIGHT; ++y) {
        for (int x = 0; x < (int)CAPTIVE_DOS_NAV_VISIBLE_WIDTH; ++x) {
            size_t pixel_index = (size_t)y * CAPTIVE_DOS_NAV_WORK_WIDTH +
                                 (size_t)x;
            if (!coverage[pixel_index]) continue;
            uint32_t *frame_pixel =
                &framebuffer[(size_t)(top + y) * fb_width + left + x];
            uint8_t vga_index;
            if (planar_mode) {
                size_t byte_index =
                    (size_t)y * (CAPTIVE_DOS_NAV_WORK_WIDTH / 8U) +
                    ((size_t)x >> 3);
                size_t mask_at = (size_t)ds_segment * 16U + 0x144Eu +
                                 (size_t)((~x) & 7);
                if (mask_at >= memory_size) return false;
                uint8_t mask = memory[mask_at];
                vga_index = 0U;
                for (size_t plane = 0; plane < 4U; ++plane) {
                    size_t at = plane_offsets[plane] + byte_index;
                    if (at >= sizeof(work)) return false;
                    if (work[at] & mask)
                        vga_index |= (uint8_t)(1U << (3U - plane));
                }
            } else {
                uint8_t color = work[pixel_index];
                if (color == 0x1FU) {
                    vga_index = 0x1FU;
                } else {
                    size_t color_map = code_base + 0x10ADU + color;
                    if (color_map >= memory_size) return false;
                    vga_index = (uint8_t)((memory[color_map] >> 2) & 0x1FU);
                }
            }
            *frame_pixel = pl5_default_palette[vga_index];
        }
    }
    return true;
}
