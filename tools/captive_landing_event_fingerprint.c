#include "captive_landing_event.h"
#include <stdio.h>

int main(void) {
    unsigned count, position, a, b, event, aux, confirmed;
    while (scanf("%u %u %u %u %u %u %u", &count, &position, &a, &b,
                 &event, &aux, &confirmed) == 7) {
        if (count > 65535u || position > 65535u || a > 65535u || b > 65535u ||
            event > 65535u || aux > 65535u || confirmed > 1u) return 2;
        CaptiveLandingEventState state = {
            .interaction_count = (uint16_t)count, .position = (uint16_t)position,
            .records = {(uint16_t)a, (uint16_t)b}, .event = (uint16_t)event,
            .event_aux = (uint16_t)aux
        };
        unsigned record = 0;
        int ready = captive_landing_event_prepare(&state, &record);
        int committed = captive_landing_event_commit(&state, confirmed != 0u);
        printf("%d %d %u %u %u %u\n", ready, committed, state.records[0],
               state.records[1], state.event, state.event_aux);
    }
    return ferror(stdin) ? 2 : 0;
}
