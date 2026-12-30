#include "captive_navigation.h"
#include "captive_navigation_grid.h"

#include <stddef.h>
#include <string.h>
#include <math.h>

static int32_t captive_reveal_delta(uint16_t start, uint16_t target) {
    uint16_t delta = (uint16_t)(start - target);
    return delta < 0x8000u ? (int32_t)delta : (int32_t)delta - 0x10000;
}

static uint32_t captive_reveal_step(int32_t delta, uint32_t magnitude) {
    if (!magnitude) return 0x00010000u;
    uint32_t absolute = (uint32_t)(delta < 0 ? -delta : delta);
    uint32_t step = (uint32_t)(((uint64_t)absolute << 16u) / magnitude);
    return delta < 0 ? 0u - step : step;
}

void captive_navigation_reveal_start(CaptiveNavigationReveal *reveal,
    uint16_t start_x, uint16_t start_y, uint16_t target_x, uint16_t target_y) {
    if (!reveal) return;
    int32_t dx = captive_reveal_delta(start_x, target_x);
    int32_t dy = captive_reveal_delta(start_y, target_y);
    uint32_t ax = (uint32_t)(dx < 0 ? -dx : dx);
    uint32_t ay = (uint32_t)(dy < 0 ? -dy : dy);
    uint32_t magnitude = ax > ay ? ax : ay;
    *reveal = (CaptiveNavigationReveal){
        .x = (uint32_t)start_x << 16u, .y = (uint32_t)start_y << 16u,
        .step_x = captive_reveal_step(dx, magnitude),
        .step_y = captive_reveal_step(dy, magnitude),
        .remaining = (uint16_t)magnitude, .active = true
    };
}

bool captive_navigation_reveal_matches_target(const CaptiveNavigationReveal *r,
    uint16_t target_x, uint16_t target_y) {
    if (!r || !r->active || r->remaining > 0x8000u) return false;
    bool x_unit = r->step_x == 0x10000u || r->step_x == 0xffff0000u;
    bool y_unit = r->step_y == 0x10000u || r->step_y == 0xffff0000u;
    if ((!x_unit && !y_unit) ||
        (r->step_x > 0x10000u && r->step_x < 0xffff0000u) ||
        (r->step_y > 0x10000u && r->step_y < 0xffff0000u)) return false;
    /* The original divides the minor-axis step with truncation. Project
     * the remaining moves using word wrap; the major axis lands exactly,
     * and the minor axis can retain less than half a unit of rounding. */
    uint32_t end_x = r->x - r->step_x * (uint32_t)r->remaining;
    uint32_t end_y = r->y - r->step_y * (uint32_t)r->remaining;
    uint32_t dx = end_x - ((uint32_t)target_x << 16u);
    uint32_t dy = end_y - ((uint32_t)target_y << 16u);
    uint32_t ax = (dx & 0x80000000u) ? 0u - dx : dx;
    uint32_t ay = (dy & 0x80000000u) ? 0u - dy : dy;
    return (x_unit ? ax == 0u : ax <= 0x8000u) &&
           (y_unit ? ay == 0u : ay <= 0x8000u);
}

static bool captive_reveal_origin_in_view(uint16_t word, uint16_t view,
                                          uint16_t scale, unsigned extent) {
    uint32_t factor = 1u << scale;
    if (word % factor) return false;
    uint32_t period = 65536u / factor;
    return ((word / factor + (uint32_t)view) % period) < extent;
}

static bool captive_reveal_reachable(const CaptiveNavigationReveal *r,
    uint16_t target_x, uint16_t target_y, bool require_view, uint16_t scale,
    uint16_t view_x, uint16_t view_y) {
    if (require_view && scale > 8u) return false;
    if (!captive_navigation_reveal_matches_target(r, target_x, target_y)) return false;
    /* A checkpoint stores the remaining distance, but not the original
     * distance. Recover possible integer starts using the same wrapping
     * arithmetic as the animation, then reproduce the original step vector. */
    /* Checkpoints are taken between updates. Each active update advances
     * exactly 30 substeps, including the update that reaches remaining 0. */
    for (uint32_t distance = r->remaining; distance <= 0x8000u; distance += 30u) {
        uint32_t elapsed = distance - r->remaining;
        uint32_t start_x = r->x + r->step_x * elapsed;
        uint32_t start_y = r->y + r->step_y * elapsed;
        if ((start_x | start_y) & 0xffffu) continue;
        if (require_view &&
            (!captive_reveal_origin_in_view((uint16_t)(start_x >> 16u), view_x,
                                            scale, CAPTIVE_NAVIGATION_GRID_WIDTH) ||
             !captive_reveal_origin_in_view((uint16_t)(start_y >> 16u), view_y,
                                            scale, CAPTIVE_NAVIGATION_GRID_HEIGHT))) continue;
        CaptiveNavigationReveal initial;
        captive_navigation_reveal_start(&initial, (uint16_t)(start_x >> 16u),
            (uint16_t)(start_y >> 16u), target_x, target_y);
        if (initial.remaining == distance && initial.step_x == r->step_x &&
            initial.step_y == r->step_y) return true;
    }
    return false;
}

bool captive_navigation_reveal_reachable(const CaptiveNavigationReveal *r,
    uint16_t target_x, uint16_t target_y) {
    return captive_reveal_reachable(r, target_x, target_y, false, 0u, 0u, 0u);
}

bool captive_navigation_reveal_consistent(const CaptiveNavigationReveal *r) {
    if (!r || !r->active || r->remaining > 0x8000u) return false;
    /* The minor axis can end less than half a word away from the destination
     * because the original divides with truncation. Round to the nearest
     * integer using the same wrapping arithmetic as the animation. */
    uint32_t end_x = r->x - r->step_x * (uint32_t)r->remaining;
    uint32_t end_y = r->y - r->step_y * (uint32_t)r->remaining;
    uint16_t target_x = (uint16_t)((end_x + 0x8000u) >> 16u);
    uint16_t target_y = (uint16_t)((end_y + 0x8000u) >> 16u);
    return captive_navigation_reveal_reachable(r, target_x, target_y);
}

bool captive_navigation_reveal_from_view(const CaptiveNavigationReveal *r,
    uint16_t target_x, uint16_t target_y, uint16_t scale, uint16_t view_x,
    uint16_t view_y) {
    return captive_reveal_reachable(r, target_x, target_y, true, scale, view_x, view_y);
}

bool captive_navigation_reveal_tick(CaptiveNavigationReveal *reveal) {
    if (!reveal || !reveal->active) return false;
    for (unsigned i = 0; i < 30u; ++i) {
        reveal->remaining = (uint16_t)(reveal->remaining - 1u);
        if (reveal->remaining & 0x8000u) {
            reveal->active = false;
            return true;
        }
        reveal->x -= reveal->step_x;
        reveal->y -= reveal->step_y;
    }
    return false;
}

bool captive_navigation_landing_motion_start(CaptiveNavigationLandingMotion *motion,
    uint16_t state, uint16_t x, uint16_t y, uint16_t target_x, uint16_t target_y) {
    if (!motion || (state != 1u && state != 4u)) return false;
    CaptiveNavigationReveal leg;
    /* E1C7 calls the same DDEF vector routine as E1A1. */
    captive_navigation_reveal_start(&leg, x, y, target_x, target_y);
    *motion = (CaptiveNavigationLandingMotion){leg.x, leg.y, leg.step_x,
        leg.step_y, leg.remaining, state};
    return true;
}

bool captive_navigation_landing_motion_tick(CaptiveNavigationLandingMotion *motion) {
    if (!motion || (motion->state != 1u && motion->state != 4u)) return false;
    /* E1ED advances one substep per frame, unlike E386's batch of 30. */
    motion->remaining = (uint16_t)(motion->remaining - 1u);
    if (motion->remaining & 0x8000u) {
        motion->state = motion->state == 4u ? 0u : 2u;
        return true;
    }
    motion->x -= motion->step_x;
    motion->y -= motion->step_y;
    return false;
}

static uint16_t captive_reveal_project_axis(uint16_t word, uint8_t scale,
                                             uint16_t offset, uint16_t style) {
    /* SAR on a DOS word, including sign extension and wrapping additions. */
    int32_t signed_word = word < 0x8000u ? (int32_t)word : (int32_t)word - 65536;
    int32_t divisor = (int32_t)1 << scale;
    int32_t shifted = signed_word >= 0 ? signed_word / divisor
        : -((-signed_word + divisor - 1) / divisor);
    return (uint16_t)(shifted + offset + style);
}

bool captive_navigation_reveal_project(const CaptiveNavigationReveal *reveal,
    uint8_t scale, uint16_t offset_x, uint16_t offset_y,
    uint16_t style_x, uint16_t style_y, uint16_t *pixel_x, uint16_t *pixel_y) {
    if (!reveal || !pixel_x || !pixel_y || scale > 15u) return false;
    *pixel_x = captive_reveal_project_axis((uint16_t)(reveal->x >> 16u),
                                           scale, offset_x, style_x);
    *pixel_y = captive_reveal_project_axis((uint16_t)(reveal->y >> 16u),
                                           scale, offset_y, style_y);
    return true;
}

bool captive_navigation_reveal_target(const CaptiveNavigationPointSets *points,
    uint16_t mask, uint8_t *marker_type, uint16_t *point_index,
    uint16_t *encoded_index) {
    if (!points || !marker_type || !point_index || !encoded_index) return false;
    unsigned type = 0u;
    while (type <= 10u && (mask & (1u << type))) ++type;
    if (type > 10u) return false;
    if (type == 10u) {
        if (!points->reserved_valid) return false;
        *marker_type = 11u;
        *point_index = 0u;
        *encoded_index = 0u;
        return true;
    }
    /* E33C advances DI by four bytes and E345 advances AX once. */
    for (unsigned index = 1u; index <= CAPTIVE_NAVIGATION_POINT_COUNT; ++index) {
        uint8_t marker = index <= CAPTIVE_NAVIGATION_POINT_A_COUNT
            ? points->metadata_a[index - 1u].type
            : points->metadata_b[index - CAPTIVE_NAVIGATION_POINT_A_COUNT - 1u].type;
        if (marker != type + 1u) continue;
        *marker_type = marker;
        *point_index = (uint16_t)index;
        *encoded_index = (uint16_t)index;
        return true;
    }
    return false;
}

void captive_navigation_reveal_line(uint16_t x0, uint16_t y0,
    uint16_t x1, uint16_t y1, CaptiveNavigationPixelWriter write_pixel, void *context) {
    if (!write_pixel) return;
    int32_t dx = captive_reveal_delta(x1, x0), dy = captive_reveal_delta(y1, y0);
    uint32_t ax = (uint32_t)(dx < 0 ? -dx : dx);
    uint32_t ay = (uint32_t)(dy < 0 ? -dy : dy);
    uint32_t count = ax > ay ? ax : ay;
    if (!count) return;
    uint32_t sx = (uint32_t)(((uint64_t)ax << 16u) / count);
    uint32_t sy = (uint32_t)(((uint64_t)ay << 16u) / count);
    if (dx < 0) sx = 0u - sx;
    if (dy < 0) sy = 0u - sy;
    uint32_t x = ((uint32_t)x0 << 16u) | 0x8000u;
    uint32_t y = ((uint32_t)y0 << 16u) | 0x8000u;
    for (uint32_t i = 0; i < count; ++i, x += sx, y += sy) {
        uint16_t px = (uint16_t)(x >> 16u), py = (uint16_t)(y >> 16u);
        if (px < 144u && py < 112u) write_pixel(px, py, context);
    }
}


bool captive_navigation_apply_return(
    CaptiveNavigationPointSets *points, uint16_t point_index,
    uint16_t selector, uint16_t special_counter,
    uint16_t *marked_count, uint16_t *seed) {
    if (!points || !marked_count || !seed ||
        point_index > CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT)
        return false;

    if (point_index != 0u) {
        CaptiveNavigationPointMetadata *marker =
            point_index <= CAPTIVE_NAVIGATION_POINT_A_COUNT
                ? &points->metadata_a[point_index - 1u]
                : &points->metadata_b[point_index - CAPTIVE_NAVIGATION_POINT_A_COUNT - 1u];
        if (marker->type != 0u) {
            marker->flags |= 2u;
            *marked_count = (uint16_t)(*marked_count + 1u);
        }
    }
    if (selector != 0u && special_counter != 0u) {
        *seed = (uint16_t)(*seed + 1u);
        return true;
    }
    return false;
}

CaptiveNavigationReturnBoundary captive_navigation_return_dispatch(
    CaptiveNavigationPointSets *points, CaptiveNavigationReturnState *state) {
    if (!points || !state ||
        state->point_index > CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT)
        return CAPTIVE_RETURN_INVALID;
    if (!state->dirty) return CAPTIVE_RETURN_SELECT;

    state->dirty = 0u;
    bool finish_counter = false;
    if (state->special_counter != 0u) {
        state->special_counter = (uint16_t)(state->special_counter + 1u);
        finish_counter = state->special_counter > 40u;
        if (!finish_counter) state->dirty = 0xFFu;
    }
    if (!finish_counter) {
        if (state->phase != 3u) {
            if (!state->context) return CAPTIVE_RETURN_REFRESH;
            state->context = 0u;
            state->result = UINT16_C(0xFFFE);
            return CAPTIVE_RETURN_CLEAR_CONTEXT;
        }
        if (state->return_phase <= 1u) return CAPTIVE_RETURN_SELECT;
    }
    if (state->selector) state->result = 2u;
    if (state->point_index) state->context = UINT16_MAX;
    bool advanced = captive_navigation_apply_return(
        points, state->point_index, state->selector, state->special_counter,
        &state->marked_count, &state->seed);
    if (!state->selector) {
        state->phase = 1u;
        return CAPTIVE_RETURN_REENTER;
    }
    if (advanced) {
        state->return_phase = 0u;
        state->route_aux = 0u;
        state->marked_count = 0u;
        state->result = UINT16_MAX;
        return CAPTIVE_RETURN_RESET;
    }
    state->result = 2u;
    return CAPTIVE_RETURN_WAIT;
}

bool captive_navigation_arrived(uint16_t phase, uint16_t return_phase,
                                uint16_t player_x, uint16_t player_y,
                                uint16_t target_x, uint16_t target_y) {
    return phase == 1u && return_phase != 4u &&
           player_x == target_x && player_y == target_y;
}

void captive_navigation_finish_reentry(CaptiveNavigationReentryState *state,
                                       uint16_t setup_x, uint16_t setup_y) {
    if (!state) return;
    state->phase = 1u;
    state->return_phase = 4u;
    state->countdown = 0u;
    state->player_x = setup_x;
    state->player_y = setup_y;
}

CaptiveNavigationReturnTick captive_navigation_return_tick(
    CaptiveNavigationReturnClock *clock, uint16_t *frame) {
    if (!clock || !frame) return CAPTIVE_RETURN_TICK_IDLE;
    *frame = 0u;
    switch (clock->phase) {
        case 1u:
            clock->countdown = (uint16_t)(clock->countdown - 1u);
            if (clock->countdown) return CAPTIVE_RETURN_TICK_IDLE;
            clock->phase = 2u;
            return CAPTIVE_RETURN_TICK_ENTRY;
        case 4u: {
            clock->countdown = (uint16_t)(clock->countdown + 1u);
            if (clock->countdown < 100u) return CAPTIVE_RETURN_TICK_IDLE;
            uint16_t elapsed = (uint16_t)(clock->countdown - 100u);
            if (elapsed <= 90u || (elapsed & 7u)) return CAPTIVE_RETURN_TICK_IDLE;
            if (elapsed > 350u) elapsed = 345u;
            *frame = (uint16_t)(((elapsed - 89u) >> 4u) + 1u);
            return CAPTIVE_RETURN_TICK_FRAME;
        }
        case 2u:
            clock->countdown = (uint16_t)(clock->countdown + 1u);
            if (clock->countdown <= 13u) return CAPTIVE_RETURN_TICK_IDLE;
            clock->countdown = 0u;
            return CAPTIVE_RETURN_TICK_STEP;
        default:
            return CAPTIVE_RETURN_TICK_IDLE;
    }
}

bool captive_navigation_return_target(int party_x, int party_y, unsigned facing,
                                       uint16_t *position) {
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    if (!position || facing >= 4u || party_x < 0 || party_x >= 64 ||
        party_y < 0 || party_y >= 32) return false;
    int x = party_x + dx[facing], y = party_y + dy[facing];
    if (x < 0 || x >= 64 || y < 0 || y >= 32) return false;
    *position = (uint16_t)((y << 8) | x);
    return true;
}

bool captive_navigation_return_start(CaptiveNavigationReturnClock *clock,
    uint16_t phase, uint8_t command, int canvas_x, int canvas_y, uint8_t cell) {
    if (!clock || phase != 3u || command != 0x1bu ||
        canvas_x < 0x52 || canvas_x > 0x7c || canvas_y < 0x5d || canvas_y > 0x76 ||
        (cell & 0x7eu) != 0x28u) return false;
    *clock = (CaptiveNavigationReturnClock){1u, 100u};
    return true;
}

bool captive_navigation_return_entry_map(uint8_t *map, size_t size, uint16_t target) {
    if (!map || size < 64u * 32u || (target & 255u) >= 64u || (target >> 8u) >= 32u)
        return false;
    /* The original subtracts a packed word before its byte-wise loops. */
    uint16_t corner = (uint16_t)(target - 0x0202u);
    for (unsigned column = 0u; column < 5u; ++column) {
        uint8_t x = (uint8_t)(corner + column);
        for (unsigned row = 0u; row < 5u; ++row) {
            uint8_t y = (uint8_t)((corner >> 8u) + row);
            if (x >= 64u || y >= 32u) continue;
            uint8_t *cell = &map[(size_t)y * 64u + x];
            if ((*cell & 0x7Eu) == 0x28u) *cell = (uint8_t)(*cell - 2u);
        }
    }
    for (size_t i = 0u; i < 64u * 32u; ++i) {
        uint8_t value = map[i] & 0x7Fu;
        if (value == 0x1Bu) map[i] = (uint8_t)(map[i] + 5u);
        else if (value == 0x48u || value == 0x4Bu || value == 0x40u || value == 0x43u)
            map[i] |= 0x10u;
    }
    return true;
}

bool captive_navigation_return_view_open(uint8_t *map, size_t size,
                                         uint16_t target, bool *opened) {
    if (!map || size < 2048u || !opened ||
        (target & 255u) >= 64u || (target >> 8u) >= 32u) return false;
    size_t at = (size_t)(target >> 8u) * 64u + (target & 255u);
    *opened = (map[at] & 0x7eu) == 0x22u;
    if (*opened) map[at] = (uint8_t)(map[at] - 2u);
    return true;
}

void captive_navigation_projection_rows(uint16_t depth,
    const uint8_t shifts[10], const uint8_t offsets[10],
    const uint8_t limits[10], uint8_t rows[10]) {
    if (!shifts || !offsets || !limits || !rows) return;
    unsigned extra = 0u;
    if (depth > 22u) {
        extra = ((unsigned)depth - 21u) >> 8u;
        if (extra > 200u) extra = 200u;
        depth = 22u;
    }
    for (unsigned i = 0u; i < 10u; ++i) {
        unsigned shift = shifts[i] & 31u;
        uint16_t scaled = shift >= 16u ? 0u : (uint16_t)((uint32_t)depth << shift);
        uint16_t value = (uint16_t)(scaled + offsets[i]);
        if (value > limits[i]) value = limits[i];
        value = (uint16_t)(value + extra);
        rows[i] = value > 255u ? 255u : (uint8_t)value;
    }
}

bool captive_navigation_camera_step(uint16_t player, uint16_t target,
                                    uint16_t *camera) {
    if (!camera) return false;
    uint8_t x = (uint8_t)target, y = (uint8_t)(target >> 8u);
    uint8_t dx = (uint8_t)((uint8_t)player - x);
    uint8_t dy = (uint8_t)((uint8_t)(player >> 8u) - y);
    /* The original tests the horizontal difference first, then vertical. */
    if (dx == 0xffu) --x;
    else if (dx == 1u) ++x;
    else if (dy == 0xffu) --y;
    else if (dy == 1u) ++y;
    else return false;
    *camera = (uint16_t)(((uint16_t)y << 8u) | x);
    return true;
}

CaptiveNavigationReturnStep captive_navigation_return_map_step(
    uint8_t *map, size_t map_size, const uint8_t *aux, size_t aux_size,
    const uint16_t direction_words[12], const uint8_t quadrant[16],
    const uint16_t special_words[8], uint16_t *position) {
    if (!map || map_size < 2048u || !aux || aux_size < 2080u ||
        !direction_words || !quadrant || !special_words || !position)
        return CAPTIVE_RETURN_STEP_INVALID;
    uint16_t x = *position & 255u, y = *position >> 8u;
    if (x >= 64u || y >= 32u) return CAPTIVE_RETURN_STEP_INVALID;
    unsigned direction = aux[(size_t)y * 64u + x + 32u] & 7u;
    if (direction == 4u || direction == 5u) {
        unsigned region = ((((unsigned)y & 0x18u) << 3u) + x) >> 4u;
        unsigned choice = quadrant[region];
        unsigned offset = direction == 4u ? 1u : 2u;
        if (choice < offset || choice - offset >= 4u) return CAPTIVE_RETURN_STEP_INVALID;
        unsigned index = choice - offset;
        if (direction == 4u) {
            x = (uint16_t)(x + special_words[index]);
            y = (uint16_t)(y + special_words[index + 4u]);
        } else {
            x = (uint16_t)(x - special_words[index]);
            y = (uint16_t)(y - special_words[index + 4u]);
        }
    } else {
        x = (uint16_t)(x + direction_words[direction]);
        y = (uint16_t)(y + direction_words[direction + 4u]);
    }
    /* 46E3 tests the sign of the full Y word before storing its low byte. */
    if (y & 0x8000u) return CAPTIVE_RETURN_STEP_FINISHED;
    uint8_t px = (uint8_t)x, py = (uint8_t)y;
    /* A step outside the map cannot be committed by the dungeon bridge.
     * Reject it before changing either the position or the map. */
    if (px >= 64u || py >= 32u) return CAPTIVE_RETURN_STEP_INVALID;
    static const int dx[5] = {0, -1, 1, 0, 0};
    static const int dy[5] = {0, 0, 0, -1, 1};
    static const int offset[5] = {0, -1, 1, -64, 64};
    int indices[5];
    for (unsigned i = 0u; i < 5u; ++i) {
        uint8_t cx = (uint8_t)(px + dx[i]), cy = (uint8_t)(py + dy[i]);
        indices[i] = -1;
        if (cx >= 64u || cy >= 32u) continue;
        /* CAPPO advances the linear index separately from the byte checks. */
        int at = (int)py * 64 + px + offset[i];
        if (at < 0 || at >= 2048) return CAPTIVE_RETURN_STEP_INVALID;
        indices[i] = at;
    }
    *position = (uint16_t)((uint16_t)py << 8u) | px;
    for (unsigned i = 0u; i < 5u; ++i)
        if (indices[i] >= 0) map[indices[i]] = (uint8_t)((map[indices[i]] & 0x80u) | 0x26u);
    return CAPTIVE_RETURN_STEP_MOVED;
}

bool captive_navigation_return_path_valid(uint16_t position, const uint8_t *aux,
    size_t aux_size, const uint16_t directions[12], const uint8_t quadrant[16],
    const uint16_t special[8]) {
    /* The path depends only on the auxiliary low bits and fixed tables.
     * Revisiting a cell therefore cannot lead to the finishing branch. */
    bool visited[2048] = {false};
    uint8_t scratch[2048] = {0};
    for (unsigned i = 0u; i <= 2048u; ++i) {
        unsigned x = position & 255u, y = position >> 8u;
        if (x >= 64u || y >= 32u) return false;
        size_t at = y * 64u + x;
        if (visited[at]) return false;
        visited[at] = true;
        CaptiveNavigationReturnStep step = captive_navigation_return_map_step(
            scratch, sizeof(scratch), aux, aux_size, directions, quadrant, special, &position);
        if (step == CAPTIVE_RETURN_STEP_FINISHED) return true;
        if (step != CAPTIVE_RETURN_STEP_MOVED) return false;
    }
    return false;
}

bool captive_navigation_reserved_world(uint16_t seed, uint16_t marked_count,
                                       uint16_t *world_id) {
    if (!world_id || marked_count <= 9u) return false;
    *world_id = (uint16_t)((uint32_t)seed * 11u + 10u);
    return true;
}

bool captive_navigation_reserved_handoff(uint16_t seed, uint16_t marked_count,
    uint16_t previous_route_word, CaptiveNavigationGmHandoff *handoff) {
    uint16_t world;
    if (!handoff || !captive_navigation_reserved_world(seed, marked_count, &world))
        return false;
    *handoff = (CaptiveNavigationGmHandoff){world, previous_route_word, 1u, seed};
    return true;
}

bool captive_navigation_surface_selection(
    uint16_t seed, uint16_t point_index, uint16_t surface_ordinal,
    uint16_t marker_type, uint8_t point_flags, CaptiveNavigationSurfaceSelection *out) {
    if (!out || point_index == 0u ||
        point_index > CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT ||
        surface_ordinal > INT16_MAX || marker_type == 0u ||
        marker_type > 10u)
        return false;
    /* E27D multiplies the full seed by 11, then adds the marker type
     * minus one. The surface ordinal is checked for a negative sentinel.
     * E28D masks the seed to nine bits before its separate multiply by 150.
     * Both results are stored as 16-bit words. */
    CaptiveNavigationSurfaceSelection selection = {
        .world_id = (uint16_t)((uint32_t)seed * 11u + marker_type - 1u),
        .route_word = (uint16_t)((uint32_t)(seed & 0x01FFu) *
            CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT + point_index - 1u),
        .seed = seed,
        .action = (point_flags & 2u) ? 2u : 1u,
        .point_index = point_index,
    };
    /* E29C reserves FFFF as the no-route sentinel. The original decrements
     * a wrapped result equal to it before storing the route word. */
    if (selection.route_word == UINT16_MAX) --selection.route_word;
    *out = selection;
    return true;
}

bool captive_navigation_dispatch_selection(
    CaptiveNavigationSelectionState *state, uint16_t world_id) {
    if (!state || !state->pending_action) return false;
    uint16_t action = state->pending_action;
    state->return_phase = 0u;
    state->pending_action = 0u;
    state->redraw = 0u;
    state->context_word = world_id;
    switch (action) {
        case 1u: state->phase = 1u; break;
        case 2u: state->phase = 2u; break;
        case 3u: state->phase = 0u; break;
        default: state->phase = 3u; break;
    }
    return true;
}

bool captive_navigation_gm_mode(uint16_t phase, uint16_t point_index,
                                uint16_t *effective_phase, uint16_t *selector) {
    if (!effective_phase || !selector) return false;
    uint16_t bx = 6u;
    if (phase != 2u) {
        if (phase == 0u) {
            phase = 2u;
            bx = 14u;
        } else {
            bx = phase == 3u ? 0u : 2u;
        }
    }
    if (!point_index) {
        phase = 3u;
        bx = 1u;
    }
    *effective_phase = phase;
    *selector = bx;
    return true;
}

bool captive_navigation_setup_handoff(
    uint16_t phase, uint16_t return_phase, uint16_t player_x, uint16_t player_y,
    uint16_t target_x, uint16_t target_y, uint16_t point_index,
    const CaptiveNavigationGmHandoff *current, CaptiveNavigationGmHandoff *next) {
    if (!current || !next || current->cx != 2u || !point_index ||
        point_index > CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT ||
        !captive_navigation_arrived(phase, return_phase, player_x, player_y,
                                   target_x, target_y)) return false;
    uint16_t effective_phase, selector;
    if (!captive_navigation_gm_mode(3u, point_index, &effective_phase, &selector) ||
        effective_phase != 3u) return false;
    *next = *current;
    next->cx = selector;
    return true;
}

bool captive_navigation_gm_handoff(
    const CaptiveNavigationSurfaceSelection *selection,
    CaptiveNavigationGmHandoff *handoff) {
    if (!selection || !handoff || !selection->point_index ||
        selection->point_index > CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT ||
        selection->route_word == UINT16_MAX ||
        (selection->action != 1u && selection->action != 2u))
        return false;
    CaptiveNavigationSelectionState state = {.pending_action = selection->action};
    if (!captive_navigation_dispatch_selection(&state, selection->world_id))
        return false;
    uint16_t selector;
    if (!captive_navigation_gm_mode(state.phase, selection->point_index,
                                   &state.phase, &selector)) return false;
    /* 6524 writes the action to 8CFD. CA03 maps modes 1 and 2
     * to the child selector words 2 and 6 respectively. */
    *handoff = (CaptiveNavigationGmHandoff){
        .ax = selection->world_id,
        .bx = selection->route_word,
        .cx = selector,
        .dx = selection->seed,
    };
    return true;
}

bool captive_navigation_handoff_matches_route(
    const CaptiveNavigationPointSets *points,
    const CaptiveNavigationGmHandoff *handoff, uint16_t i) {
    if (!points || !handoff || !i || i > CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT ||
        (handoff->cx != 0u && handoff->cx != 2u && handoff->cx != 6u)) return false;
    const CaptiveNavigationPointMetadata *marker =
        i <= CAPTIVE_NAVIGATION_POINT_A_COUNT
            ? &points->metadata_a[i - 1u]
            : &points->metadata_b[i - CAPTIVE_NAVIGATION_POINT_A_COUNT - 1u];
    CaptiveNavigationSurfaceSelection selection;
    CaptiveNavigationGmHandoff candidate;
    /* Selector 0 follows a phase-1 selector-2 handoff at the setup target.
     * The saved selector preserves the original action after marker changes. */
    return captive_navigation_surface_selection(handoff->dx, i, 0u,
               marker->type, handoff->cx == 6u ? 2u : 0u, &selection) &&
           captive_navigation_gm_handoff(&selection, &candidate) &&
           candidate.ax == handoff->ax && candidate.bx == handoff->bx;
}

bool captive_navigation_handoff_route(
    const CaptiveNavigationPointSets *points,
    const CaptiveNavigationGmHandoff *handoff, uint16_t *route_index) {
    if (!points || !handoff || !route_index) return false;
    uint16_t found = 0u;
    for (uint16_t i = 1u; i <= CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT; ++i) {
        if (!captive_navigation_handoff_matches_route(points, handoff, i)) continue;
        if (found) return false;
        found = i;
    }
    if (!found) return false;
    *route_index = found;
    return true;
}

static CaptiveNavigationPoint route_point_at(
    const CaptiveNavigationPointSets *points, uint16_t route_index) {
    if (!route_index) return points->reserved;
    if (route_index <= CAPTIVE_NAVIGATION_POINT_A_COUNT)
        return points->set_a[route_index - 1u];
    return points->set_b[route_index - CAPTIVE_NAVIGATION_POINT_A_COUNT - 1u];
}

bool captive_navigation_flight_matches_points(const CaptiveNavigationFlight *flight,
    const CaptiveNavigationPointSets *points) {
    if (!flight || !points || !flight->active || flight->phase < 1u ||
        flight->phase > 6u || flight->route_index > CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT ||
        (!flight->route_index && !points->reserved_valid)) return false;
    CaptiveNavigationPoint point = route_point_at(points, flight->route_index);
    return point.x == flight->point_x && point.y == flight->point_y;
}

static int16_t navigation_signed_word(uint16_t value) {
    return value < 0x8000u ? (int16_t)value
                           : (int16_t)((int32_t)value - 0x10000);
}

bool captive_navigation_flight_matches_direction(const CaptiveNavigationFlight *flight,
    const uint16_t thresholds[CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT]) {
    if (!flight || !thresholds || !flight->active || flight->phase < 1u ||
        flight->phase > 6u || (flight->target_heading & 1u)) return false;
    if (flight->phase == 1u || flight->phase == 3u) {
        int16_t x = navigation_signed_word((uint16_t)(flight->ship_x_16_16 >> 16u));
        int16_t y = navigation_signed_word((uint16_t)(flight->ship_y_16_16 >> 16u));
        return flight->target_heading == captive_navigation_direction_code(
            x, y, flight->target_x, flight->target_y, thresholds);
    }
    if (flight->phase == 5u && flight->target_heading != 0x40u) return false;
    /* Alignment compares the low byte, which can wrap independently of the
     * high byte during a turn. */
    return flight->phase == 5u ||
        (uint8_t)flight->heading == (uint8_t)flight->target_heading;
}

static void flight_set_heading(CaptiveNavigationFlight *flight,
                               const uint16_t *thresholds) {
    int16_t x = navigation_signed_word((uint16_t)(flight->ship_x_16_16 >> 16u));
    int16_t y = navigation_signed_word((uint16_t)(flight->ship_y_16_16 >> 16u));
    flight->target_heading = captive_navigation_direction_code(
        x, y, flight->target_x, flight->target_y, thresholds);
}

static void flight_prepare_transit(CaptiveNavigationFlight *flight) {
    int16_t x = navigation_signed_word((uint16_t)(flight->ship_x_16_16 >> 16u));
    int16_t y = navigation_signed_word((uint16_t)(flight->ship_y_16_16 >> 16u));
    captive_navigation_vector_16_16(x, y, flight->target_x,
                                    flight->target_y, &flight->vector);
    flight->schedule.remaining = flight->vector.magnitude;
    flight->schedule.step_count = 10u;
    flight->schedule.step_delay = 1u;
}

static int16_t flight_orbit_component(
    const uint16_t orbit_table[CAPTIVE_NAVIGATION_ORBIT_TABLE_COUNT],
    uint16_t angle, uint16_t radius) {
    uint16_t table_index = (uint16_t)(angle & 0x007Eu);
    uint32_t product = (uint32_t)orbit_table[table_index / 2u] * radius;
    product <<= 2u;
    if ((angle & 0x0080u) != 0u)
        product = 0u - product;
    return navigation_signed_word((uint16_t)(product >> 16u));
}

bool captive_navigation_flight_matches_target(const CaptiveNavigationFlight *flight,
    const uint16_t orbit_table[CAPTIVE_NAVIGATION_ORBIT_TABLE_COUNT]) {
    if (!flight || !orbit_table || !flight->active || flight->phase < 1u ||
        flight->phase > 6u || flight->route_index > CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT)
        return false;
    uint16_t x = (uint16_t)flight->point_x, y = (uint16_t)flight->point_y;
    if (flight->phase >= 3u && !flight->orbit_leg_active)
        y = (uint16_t)(y - (flight->route_index && flight->route_index <= 50u ? 0x50u : 0x20u));
    if (flight->orbit_leg_active) {
        if (flight->phase != 6u || flight->orbit_angle > 0xFEu ||
            (flight->orbit_angle & 1u)) return false;
        uint16_t radius = flight->route_index && flight->route_index <= 50u ? 0x50u : 0x20u;
        x = (uint16_t)(x - (uint16_t)flight_orbit_component(orbit_table, flight->orbit_angle, radius));
        y = (uint16_t)(y - (uint16_t)flight_orbit_component(orbit_table,
            (uint16_t)(flight->orbit_angle + 0x40u), radius));
    }
    return (uint16_t)flight->target_x == x && (uint16_t)flight->target_y == y;
}

static void flight_begin_orbit_leg(
    CaptiveNavigationFlight *flight,
    const uint16_t orbit_table[CAPTIVE_NAVIGATION_ORBIT_TABLE_COUNT]) {
    uint8_t low_angle = (uint8_t)flight->orbit_angle;
    low_angle = (uint8_t)(low_angle + 2u);
    flight->orbit_angle = (uint16_t)((flight->orbit_angle & 0xFF00u) |
                                     low_angle);

    uint16_t heading = (uint16_t)((flight->orbit_angle & 0xFF00u) |
        (uint8_t)((uint8_t)flight->orbit_angle + 0x40u));
    flight->heading = heading;
    flight->target_heading = heading;

    uint16_t radius = flight->route_index >= 1u &&
                      flight->route_index <= 50u ? 0x50u : 0x20u;
    int16_t offset_x = flight_orbit_component(
        orbit_table, flight->orbit_angle, radius);
    uint16_t angle_y = (uint16_t)(flight->orbit_angle + 0x0040u);
    int16_t offset_y = flight_orbit_component(orbit_table, angle_y, radius);
    flight->target_x = navigation_signed_word(
        (uint16_t)((uint16_t)flight->point_x - (uint16_t)offset_x));
    flight->target_y = navigation_signed_word(
        (uint16_t)((uint16_t)flight->point_y - (uint16_t)offset_y));
    flight->phase = 6u;
    flight->orbit_leg_active = true;
    flight_prepare_transit(flight);
}

bool captive_navigation_flight_start(
    CaptiveNavigationFlight *flight, uint16_t route_index,
    const CaptiveNavigationPointSets *points,
    const uint16_t direction_thresholds[
        CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT]) {
    return captive_navigation_flight_start_from(flight, route_index, points,
        direction_thresholds, 0x00008000u, 0x00008000u, 0x0040u);
}

unsigned captive_navigation_flight_ticks_due(uint64_t *last_ms, uint64_t now_ms) {
    if (!last_ms) return 0u;
    if (now_ms < *last_ms) {
        *last_ms = now_ms;
        return 0u;
    }
    uint64_t elapsed = now_ms - *last_ms;
    uint64_t ticks = elapsed / 74u;
    if (ticks > 8u) {
        *last_ms = now_ms - elapsed % 74u;
        return 8u;
    }
    *last_ms += ticks * 74u;
    return (unsigned)ticks;
}

uint8_t captive_navigation_tick_fraction(uint64_t last_ms, uint64_t now_ms) {
    return now_ms >= last_ms ? (uint8_t)((now_ms - last_ms) % 74u) : 0u;
}

uint64_t captive_navigation_reanchor_ticks(uint64_t now_ms, uint8_t fraction) {
    return fraction < 74u && now_ms >= fraction ? now_ms - fraction : now_ms;
}

int captive_navigation_wheel_steps(float *remainder, float delta) {
    if (!remainder) return 0;
    if (!isfinite(*remainder) || !isfinite(delta)) {
        *remainder = 0.0f;
        return 0;
    }
    if (delta > 8.0f) delta = 8.0f;
    if (delta < -8.0f) delta = -8.0f;
    float total = *remainder + delta;
    if (total > 8.0f) total = 8.0f;
    if (total < -8.0f) total = -8.0f;
    int steps = (int)total;
    *remainder = total - (float)steps;
    return steps;
}

bool captive_navigation_flight_start_from(
    CaptiveNavigationFlight *flight, uint16_t route_index,
    const CaptiveNavigationPointSets *points,
    const uint16_t direction_thresholds[CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT],
    uint32_t ship_x_16_16, uint32_t ship_y_16_16, uint16_t heading) {
    if (!flight || !points || !direction_thresholds || (!route_index && !points->reserved_valid) ||
        route_index > CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT)
        return false;

    memset(flight, 0, sizeof(*flight));
    flight->active = true;
    flight->phase = 1u;
    flight->route_index = route_index;
    CaptiveNavigationPoint point = route_point_at(points, route_index);
    flight->point_x = point.x;
    flight->point_y = point.y;
    flight->target_x = point.x;
    flight->target_y = point.y;
    flight->ship_x_16_16 = ship_x_16_16;
    flight->ship_y_16_16 = ship_y_16_16;
    flight->heading = heading;
    flight_set_heading(flight, direction_thresholds);
    return true;
}

static bool captive_navigation_flight_update_staged(
    CaptiveNavigationFlight *flight,
    const uint16_t direction_thresholds[
        CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT],
    const uint16_t step_thresholds[
        CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT],
    const uint16_t orbit_table[CAPTIVE_NAVIGATION_ORBIT_TABLE_COUNT]) {
    if (!flight || !flight->active || !direction_thresholds ||
        !step_thresholds || !orbit_table)
        return false;

    bool aligned = false;
    bool arrived = false;
    switch (flight->phase) {
        case 1u:
            if (!captive_navigation_angle_advance(
                    &flight->heading, flight->target_heading, &aligned))
                return false;
            if (aligned) {
                flight->phase = 2u;
                flight_prepare_transit(flight);
            }
            break;
        case 2u:
        case 4u:
            if (!captive_navigation_transit_advance(
                    &flight->schedule, &flight->ship_x_16_16,
                    &flight->ship_y_16_16, flight->vector.x,
                    flight->vector.y, step_thresholds, &arrived))
                return false;
            if (arrived && flight->phase == 2u) {
                flight->target_x = flight->point_x;
                flight->target_y = navigation_signed_word((uint16_t)(
                    (uint16_t)flight->point_y -
                    (flight->route_index && flight->route_index <= 50u ? 0x50u : 0x20u)));
                flight->phase = 3u;
                flight_set_heading(flight, direction_thresholds);
            } else if (arrived && flight->phase == 4u) {
                flight->phase = 5u;
                flight->target_heading = 0x0040u;
                flight->orbit_angle = 0u;
            }
            break;
        case 3u:
            if (!captive_navigation_angle_advance(
                    &flight->heading, flight->target_heading, &aligned))
                return false;
            if (aligned) {
                flight->phase = 4u;
                flight_prepare_transit(flight);
            }
            break;
        case 5u:
            if (!captive_navigation_angle_advance(
                    &flight->heading, flight->target_heading, &aligned))
                return false;
            if (aligned) {
                flight->phase = 6u;
            }
            break;
        case 6u:
            /* E0AD's phase-6 branch runs E108, resets the transit vector and
             * returns to E036 in the same game update. */
            for (unsigned chained_leg = 0u; chained_leg < 64u;
                 ++chained_leg) {
                if (!flight->orbit_leg_active)
                    flight_begin_orbit_leg(flight, orbit_table);
                if (!captive_navigation_transit_advance(
                        &flight->schedule, &flight->ship_x_16_16,
                        &flight->ship_y_16_16, flight->vector.x,
                        flight->vector.y, step_thresholds, &arrived))
                    return false;
                if (!arrived) break;
                flight->orbit_leg_active = false;
            }
            if (arrived) return false;
            break;
        default:
            return false;
    }
    return true;
}

bool captive_navigation_flight_update(
    CaptiveNavigationFlight *flight,
    const uint16_t direction_thresholds[
        CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT],
    const uint16_t step_thresholds[
        CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT],
    const uint16_t orbit_table[CAPTIVE_NAVIGATION_ORBIT_TABLE_COUNT]) {
    if (!flight) return false;
    CaptiveNavigationFlight next = *flight;
    if (!captive_navigation_flight_update_staged(&next, direction_thresholds,
                                                 step_thresholds, orbit_table))
        return false;
    *flight = next;
    return true;
}

uint16_t captive_navigation_direction_code(
    int16_t current_x, int16_t current_y, int16_t target_x, int16_t target_y,
    const uint16_t thresholds[CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT]) {
    if (!thresholds) return 0u;

    uint16_t signs = 0u;
    uint16_t dx = (uint16_t)((uint16_t)current_x - (uint16_t)target_x);
    if ((dx & 0x8000u) != 0u) {
        signs++;
        dx = (uint16_t)(0u - dx);
    }
    uint16_t dy = (uint16_t)((uint16_t)current_y - (uint16_t)target_y);
    if ((dy & 0x8000u) != 0u) {
        signs = (uint16_t)(signs + 2u);
        dy = (uint16_t)(0u - dy);
    }

    uint16_t angle;
    if (dx == dy) {
        angle = 0x0020u;
    } else {
        if (dx < dy) {
            signs = (uint16_t)(signs + 4u);
            uint16_t swap = dx;
            dx = dy;
            dy = swap;
        }
        if (dx == 0u || dy == 0u) {
            angle = 0u;
        } else {
            uint16_t ratio = (uint16_t)(((uint32_t)dy << 16u) / dx);
            ratio >>= 2u;
            angle = 0xFFFCu;
            for (size_t i = 0;; ++i) {
                angle = (uint16_t)(angle + 2u);
                if (angle == 0x001Eu || ratio <= thresholds[i]) break;
            }
        }
    }

    uint8_t low = (uint8_t)angle;
    if ((signs & 2u) == 0u) {
        signs ^= 1u;
        low = (uint8_t)(low + 0x80u);
    }
    if ((signs & 1u) == 0u) {
        signs ^= 4u;
        low = (uint8_t)(low + 0x40u);
    }
    if ((signs & 4u) != 0u) {
        low ^= 0x3Eu;
        low = (uint8_t)(low + 2u);
    }
    low = (uint8_t)(low + 0x80u);
    return (uint16_t)(((angle & 0xFF00u) | low) & 0xFFFEu);
}

bool captive_navigation_angle_advance(uint16_t *current, uint16_t target,
                                      bool *aligned) {
    /* Each turn clears bit zero. An odd target cannot be reached after a
     * turn, so reject it before advancing the flight state. */
    if (!current || !aligned || (target & 1u)) return false;

    /* DFE3 subtracts the target's low byte from AL. Equality completes the
     * turn; otherwise the sign chooses CX=+2 or -2, which is subtracted from
     * the full word before bit zero is cleared. Keep the 16-bit wrap because
     * CAPPO can briefly represent a wrapped low-byte angle above 0x00FF. */
    uint8_t difference = (uint8_t)((uint8_t)*current - (uint8_t)target);
    if (difference == 0u) {
        *aligned = true;
        return true;
    }

    *aligned = false;
    if ((difference & 0x80u) != 0u)
        *current = (uint16_t)(*current + 2u);
    else
        *current = (uint16_t)(*current - 2u);
    *current &= 0xFFFEu;
    return true;
}

bool captive_navigation_vector_valid(const CaptiveNavigationFixedVector *vector) {
    if (!vector || vector->magnitude > 0x8000u) return false;
    /* Equal zero displacement takes the diagonal branch with positive units. */
    if (!vector->magnitude)
        return vector->x == 0x10000u && vector->y == 0x10000u;
    /* SUB/SBB applies the sign to the complete 32-bit component. */
    uint32_t x = (vector->x & 0x80000000u) ? 0u - vector->x : vector->x;
    uint32_t y = (vector->y & 0x80000000u) ? 0u - vector->y : vector->y;
    return x <= 0x10000u && y <= 0x10000u &&
           (x == 0x10000u || y == 0x10000u);
}

void captive_navigation_vector_16_16(int16_t current_x, int16_t current_y,
                                    int16_t target_x, int16_t target_y,
                                    CaptiveNavigationFixedVector *vector) {
    if (!vector) return;

    uint16_t signs = 0u;
    uint16_t dx = (uint16_t)((uint16_t)current_x - (uint16_t)target_x);
    if ((dx & 0x8000u) != 0u) {
        signs++;
        dx = (uint16_t)(0u - dx);
    }
    uint16_t dy = (uint16_t)((uint16_t)current_y - (uint16_t)target_y);
    if ((dy & 0x8000u) != 0u) {
        signs = (uint16_t)(signs + 2u);
        dy = (uint16_t)(0u - dy);
    }

    uint32_t x = 0u;
    uint32_t y = 0u;
    uint16_t magnitude = 0u;
    if (dx == dy) {
        magnitude = dx;
        x = 0x00010000u;
        y = 0x00010000u;
    } else if (dx > dy) {
        magnitude = dx;
        /* CAPPO stores only the fractional low word for the minor axis; its
         * sign is applied to the full 32-bit 16.16 value afterward. */
        uint16_t y_fraction = dx == 0u
            ? 0u : (uint16_t)(((uint32_t)dy << 16u) / dx);
        x = 0x00010000u;
        y = y_fraction;
    } else {
        magnitude = dy;
        uint16_t x_fraction = dy == 0u
            ? 0u : (uint16_t)(((uint32_t)dx << 16u) / dy);
        x = x_fraction;
        y = 0x00010000u;
    }

    if ((signs & 1u) != 0u) x = 0u - x;
    if ((signs & 2u) != 0u) y = 0u - y;
    vector->x = x;
    vector->y = y;
    vector->magnitude = magnitude;
}

bool captive_navigation_flight_matches_vector(const CaptiveNavigationFlight *flight) {
    if (!flight || !flight->active || flight->phase < 1u || flight->phase > 6u)
        return false;
    const CaptiveNavigationFixedVector *v = &flight->vector;
    if (flight->phase == 1u)
        return !v->x && !v->y && !v->magnitude &&
            !flight->schedule.remaining && !flight->schedule.step_count &&
            !flight->schedule.step_delay;
    if (!captive_navigation_vector_valid(v)) return false;
    bool moving = flight->phase == 2u || flight->phase == 4u ||
        (flight->phase == 6u && flight->orbit_leg_active);
    uint32_t steps;
    if (moving) {
        if (flight->schedule.remaining > v->magnitude) return false;
        steps = (uint32_t)v->magnitude - flight->schedule.remaining;
    } else {
        /* The completed leg underflows the remaining word without moving. */
        if (flight->schedule.remaining != UINT16_MAX) return false;
        steps = v->magnitude;
    }
    /* Each committed step subtracts the vector modulo 2^32. The direction
     * is computed from the integer words at the start of the leg. */
    uint32_t origin_x = flight->ship_x_16_16 + steps * v->x;
    uint32_t origin_y = flight->ship_y_16_16 + steps * v->y;
    int16_t target_x = flight->phase == 3u ? flight->point_x : flight->target_x;
    int16_t target_y = flight->phase == 3u ? flight->point_y : flight->target_y;
    CaptiveNavigationFixedVector expected;
    captive_navigation_vector_16_16(navigation_signed_word((uint16_t)(origin_x >> 16u)),
        navigation_signed_word((uint16_t)(origin_y >> 16u)), target_x, target_y, &expected);
    return expected.x == v->x && expected.y == v->y && expected.magnitude == v->magnitude;
}

void captive_navigation_subtract_fixed_delta(uint32_t *position,
                                             uint32_t delta) {
    if (position) *position -= delta;
}

bool captive_navigation_transit_advance(
    CaptiveNavigationTransitSchedule *schedule,
    uint32_t *position_x_16_16, uint32_t *position_y_16_16,
    uint32_t vector_x_16_16, uint32_t vector_y_16_16,
    const uint16_t thresholds[CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT],
    bool *arrived) {
    if (!schedule || !position_x_16_16 || !position_y_16_16 || !thresholds ||
        !arrived || schedule->step_count == 0u ||
        schedule->step_count > CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT)
        return false;

    *arrived = false;
    bool grow_step_count = schedule->remaining > 0x1388u;
    if (schedule->remaining <= 0x1388u) {
        size_t table_index = 0u;
        while (table_index < CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT &&
               schedule->remaining > thresholds[table_index])
            ++table_index;
        /* CAPPO's authored table covers the complete 0..5000 range. Fail
         * closed if caller-supplied data does not have that property. */
        if (table_index == CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT)
            return false;
        uint16_t table_steps = (uint16_t)(table_index + 1u);
        if (table_steps <= schedule->step_count) {
            schedule->step_count = table_steps;
        } else {
            grow_step_count = true;
        }
    }
    /* E05A is shared by the over-5000 branch and a table index above the
     * current step count. A signed countdown underflow holds the count;
     * otherwise it raises the count by one (up to 25) and resets to ten. */
    if (grow_step_count) {
        schedule->step_delay = (uint16_t)(schedule->step_delay - 1u);
        if ((schedule->step_delay & 0x8000u) == 0u) {
            if (schedule->step_count <= 25u)
                ++schedule->step_count;
            schedule->step_delay = 10u;
        }
    }

    for (uint16_t step = 0u; step < schedule->step_count; ++step) {
        /* E075 decrements the remaining budget once per scheduled movement.
         * If it underflows, E0AD handles the phase immediately and no final
         * position delta is applied. */
        schedule->remaining = (uint16_t)(schedule->remaining - 1u);
        if ((schedule->remaining & 0x8000u) != 0u) {
            *arrived = true;
            return true;
        }
        /* E08D..E0A5 uses SUB/SBB, so the signed 16.16 words wrap modulo 2^32. */
        *position_x_16_16 -= vector_x_16_16;
        *position_y_16_16 -= vector_y_16_16;
    }
    return true;
}

uint8_t captive_navigation_scan_for_action(CaptiveNavigationAction action) {
    switch (action) {
        case CAPTIVE_NAV_ACTION_UP: return 0x48;       /* keypad 8 */
        case CAPTIVE_NAV_ACTION_DOWN: return 0x50;     /* keypad 2 */
        case CAPTIVE_NAV_ACTION_LEFT: return 0x4B;     /* keypad 4 */
        case CAPTIVE_NAV_ACTION_RIGHT: return 0x4D;    /* keypad 6 */
        case CAPTIVE_NAV_ACTION_ORBIT: return 0x47;    /* keypad 7 */
        case CAPTIVE_NAV_ACTION_LAND: return 0x49;     /* keypad 9 */
        case CAPTIVE_NAV_ACTION_ZOOM_OUT: return 0x4F; /* keypad 1 */
        case CAPTIVE_NAV_ACTION_ZOOM_IN: return 0x51;  /* keypad 3 */
        /* Pyramid is a control-bank button, not an authenticated key scan. */
        case CAPTIVE_NAV_ACTION_PYRAMID: return 0;
        default: return 0;
    }
}

CaptiveNavigationAction captive_navigation_action_at(int x, int y) {
    /* Native hit targets aligned with the visible 18x18 GAME SCRN buttons.
     * CAPPO's DOS mouse hitboxes remain unverified. */
    if (x >= 193 && x < 211 && y >= 65 && y < 83)
        return CAPTIVE_NAV_ACTION_ORBIT;
    if (x >= 242 && x < 260 && y >= 65 && y < 83)
        return CAPTIVE_NAV_ACTION_LAND;
    if (x >= 193 && x < 211 && y >= 105 && y < 123)
        return CAPTIVE_NAV_ACTION_ZOOM_OUT;
    if (x >= 242 && x < 260 && y >= 105 && y < 123)
        return CAPTIVE_NAV_ACTION_ZOOM_IN;
    if (x >= 218 && x < 236 && y >= 85 && y < 103)
        return CAPTIVE_NAV_ACTION_PYRAMID;
    if (x >= 218 && x < 236 && y >= 65 && y < 83)
        return CAPTIVE_NAV_ACTION_UP;
    if (x >= 193 && x < 211 && y >= 85 && y < 103)
        return CAPTIVE_NAV_ACTION_LEFT;
    if (x >= 242 && x < 260 && y >= 85 && y < 103)
        return CAPTIVE_NAV_ACTION_RIGHT;
    if (x >= 218 && x < 236 && y >= 105 && y < 123)
        return CAPTIVE_NAV_ACTION_DOWN;
    return CAPTIVE_NAV_ACTION_NONE;
}

CaptiveNavigationDirection captive_navigation_direction_at(int x, int y) {
    switch (captive_navigation_action_at(x, y)) {
        case CAPTIVE_NAV_ACTION_UP:    return CAPTIVE_NAV_UP;
        case CAPTIVE_NAV_ACTION_DOWN:  return CAPTIVE_NAV_DOWN;
        case CAPTIVE_NAV_ACTION_LEFT:  return CAPTIVE_NAV_LEFT;
        case CAPTIVE_NAV_ACTION_RIGHT: return CAPTIVE_NAV_RIGHT;
        default: return CAPTIVE_NAV_NONE;
    }
}

int captive_navigation_quantize_motion(float *remainder, float delta,
                                       float threshold,
                                       CaptiveNavigationAction negative,
                                       CaptiveNavigationAction positive,
                                       CaptiveNavigationAction *actions,
                                       int action_capacity) {
    int count = 0;
    if (!remainder) return 0;
    /* A poisoned accumulator must not disable later valid pointer motion. */
    if (!isfinite(*remainder)) {
        *remainder = 0.0f;
        return 0;
    }
    if (!actions || action_capacity <= 0 || threshold <= 0.0f ||
        !isfinite(threshold) || !isfinite(delta))
        return 0;
    /* A large host event must not spend unbounded time producing actions
     * that cannot fit in the caller's buffer. Retain the fractional step
     * and discard excess whole steps after filling the buffer. */
    double pending = (double)*remainder + (double)delta;
    while (pending <= -(double)threshold && count < action_capacity) {
        actions[count++] = negative;
        pending += threshold;
    }
    while (pending >= (double)threshold && count < action_capacity) {
        actions[count++] = positive;
        pending -= threshold;
    }
    if (pending <= -(double)threshold || pending >= (double)threshold)
        pending = fmod(pending, (double)threshold);
    *remainder = (float)pending;
    return count;
}
