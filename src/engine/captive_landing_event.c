#include "captive_landing_event.h"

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
