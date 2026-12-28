#include "captive_landing_event.h"
#include "captive_navigation.h"

bool captive_landing_discover(uint16_t *mask, bool enabled) {
    uint8_t type;
    return enabled && mask && captive_navigation_next_discovery(*mask, &type) &&
        captive_navigation_commit_discovery(mask, type);
}

bool captive_landing_link_enter(uint16_t source, uint8_t records[96],
                                uint8_t *map, size_t map_size,
                                uint16_t *position) {
    if (!records || !map || map_size < 2048u || !position) return false;
    *position = source;
    for (unsigned i = 0u; i < 16u; ++i) {
        uint8_t *record = records + i * 6u;
        if (((uint16_t)record[1] << 8u | record[0]) != source) continue;
        *position = (uint16_t)((uint16_t)record[3] << 8u | record[2]);
        unsigned x = record[2], y = record[3];
        uint8_t target = x < 64u && y < 32u ? map[y * 64u + x] : 0u;
        record[0] = 0xffu;
        record[1] = target & 0x7fu;
        if (x < 64u && y < 32u) map[y * 64u + x] = 0u;
        return true;
    }
    return false;
}

bool captive_landing_event_forward_position(uint8_t x, uint8_t y,
                                            unsigned direction,
                                            uint16_t *position) {
    static const int dx[4] = {0, -1, 0, 1};
    static const int dy[4] = {-1, 0, 1, 0};
    if (!position || direction >= 4u) return false;
    uint8_t target_x = (uint8_t)((int)x + dx[direction]);
    uint8_t target_y = (uint8_t)((int)y + dy[direction]);
    *position = (uint16_t)((uint16_t)target_y << 8) | target_x;
    return true;
}

bool captive_landing_event_prepare(const CaptiveLandingEventState *state,
                                  unsigned *record) {
    if (!state || !record || state->interaction_count > 1u) return false;
    for (unsigned i = 0; i < 2u; ++i) {
        if (state->records[i] == state->position) {
            *record = i;
            return true;
        }
    }
    return false;
}

bool captive_landing_event_commit(CaptiveLandingEventState *state, bool confirmed) {
    unsigned record;
    if (!confirmed || !captive_landing_event_prepare(state, &record)) return false;
    state->records[record] = UINT16_MAX;
    state->event = 0x005Bu;
    state->event_aux = 0u;
    return true;
}

uint8_t captive_landing_redraw_cell(uint8_t cell) {
    uint8_t family = cell & 0x7eu;
    /* 71B1 queues the redraw and 74A5 clears bit zero for these cells.
     * 22h/23h enter 98E8 instead and require a separate handler. */
    if ((family >= 0x1eu && family <= 0x28u && family != 0x22u) ||
        family == 0x34u || family == 0x36u || family == 0x60u)
        return cell & 0xfeu;
    return cell;
}

uint8_t captive_landing_passage_ordinal(uint16_t depth, uint8_t random_high,
                                       uint8_t passage_gate) {
    /* 9887 clamps the depth and combines it with bits from 9309.
     * 6EFF saturates the resulting word when its high byte is set. */
    unsigned level = passage_gate || depth > 15u ? 15u : depth;
    unsigned value = level * 16u + 14u + ((0x81u | random_high) >> 3u) + 32u;
    return (uint8_t)(value > 255u ? 255u : value);
}

void captive_landing_passages_reset(CaptivePassageRecord records[4]) {
    if (!records) return;
    for (unsigned i = 0u; i < 4u; ++i) {
        records[i].position = UINT16_MAX;
        records[i].direction = records[i].flags = UINT8_MAX;
        records[i].active = 0u;
    }
}

bool captive_landing_passage_select(uint16_t canvas_x, uint8_t cursor_cell,
    bool input_active, uint8_t command, uint16_t position,
    const CaptivePassageRecord records[4], uint8_t *selected_command) {
    if (!records || !selected_command || !input_active || command ||
        canvas_x < 0x52u || canvas_x > 0x7cu ||
        ((cursor_cell & 0x7fu) >= 0x40u && (cursor_cell & 0x7fu) <= 0x5fu))
        return false;
    /* 7541 searches positions even for inactive entries. 6F94 rejects
     * the negative result returned when no position matches. */
    for (unsigned i = 0u; i < 4u; ++i) {
        if (records[i].position != position) continue;
        *selected_command = 0x1eu;
        return true;
    }
    return false;
}

bool captive_landing_passage_select_commit(CaptivePassageRecord records[4],
    uint16_t position, uint8_t *cell) {
    if (!records || !cell) return false;
    for (unsigned i = 0u; i < 4u; ++i) {
        if (records[i].position != position) continue;
        records[i].position = UINT16_MAX;
        records[i].direction = records[i].flags = UINT8_MAX;
        records[i].active = 0u;
        if ((*cell & 0x7eu) == 0x24u) *cell &= 0xfbu;
        return true;
    }
    return false;
}

bool captive_landing_passage_allocate(CaptivePassageRecord records[4],
    uint16_t position, uint8_t direction, uint8_t raw_bh, uint8_t *cell) {
    if (!records || !cell) return false;
    for (unsigned i = 0u; i < 4u; ++i) {
        if (records[i].active) continue;
        records[i].active = 1u;
        if (raw_bh == 0x20u) *cell |= 4u;
        records[i].position = position;
        records[i].direction = direction;
        return true;
    }
    return false;
}

CaptivePassageInputBranch captive_landing_passage_input(uint8_t forward_cell,
    uint16_t canvas_x, uint8_t direction, bool latched, uint8_t command,
    bool both_active_markers, bool allocation_probe_equal, uint8_t *raw_direction) {
    /* 6DD8 rejects the low cell families before updating the latch. */
    if ((forward_cell & 0x7fu) <= 0x17u) return CAPTIVE_PASSAGE_INPUT_REDRAW;
    if (latched) return CAPTIVE_PASSAGE_INPUT_LATCHED;
    if ((uint8_t)canvas_x < 0x68u) direction = (uint8_t)(direction - 1u);
    if (raw_direction) *raw_direction = direction;
    if (!command) return CAPTIVE_PASSAGE_INPUT_EMPTY;
    if (!both_active_markers && command == 0x1eu)
        return allocation_probe_equal ? CAPTIVE_PASSAGE_INPUT_REDRAW
                                      : CAPTIVE_PASSAGE_INPUT_ALLOCATE;
    if (!both_active_markers && command == 0x5eu &&
        (forward_cell & 0x7eu) == 0x20u) return CAPTIVE_PASSAGE_INPUT_MARK;
    return CAPTIVE_PASSAGE_INPUT_REDRAW_DIRECTION;
}

bool captive_landing_passage_continue(uint16_t position, bool gate,
    uint16_t selected_busy, uint8_t selected_counter,
    CaptivePassageRecord records[4], uint8_t *cell, CaptivePassageContinuation *out) {
    if (!records || !cell || !out || (position & 255u) >= 64u || (position >> 8u) >= 32u)
        return false;
    unsigned index = 0u;
    while (index < 4u && records[index].position != position) ++index;
    if (index == 4u || (!gate && (selected_busy || selected_counter <= 15u)))
        return false;
    unsigned value = gate ? 25u : (unsigned)selected_counter + 6u;
    out->index = index;
    out->ordinal = (uint8_t)(value > 255u ? 255u : value);
    records[index].position = UINT16_MAX;
    records[index].direction = records[index].flags = UINT8_MAX;
    records[index].active = 0u;
    if ((*cell & 0x7eu) == 0x24u) *cell &= 0xfbu;
    return true;
}

bool captive_panel_selection(uint16_t phase, uint16_t forward_position,
                             const uint16_t positions[9], unsigned *selection) {
    if (phase != 3u || !positions || !selection) return false;
    for (unsigned i = 0u; i < 9u; ++i) {
        if (positions[i] != forward_position) continue;
        *selection = i + 1u;
        return true;
    }
    return false;
}

void captive_landing_check_return_edge(uint16_t player_x, uint16_t player_y,
                                       uint8_t raw_facing, uint16_t target_x,
                                       uint16_t phase, uint8_t *dirty) {
    if (dirty && player_y == 0u && raw_facing == 0u &&
        player_x == target_x && phase == 3u)
        *dirty = 0xFFu;
}
