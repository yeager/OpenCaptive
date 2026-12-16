#include "captive_landing_event.h"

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
