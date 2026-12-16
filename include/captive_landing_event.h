#ifndef CAPTIVE_LANDING_EVENT_H
#define CAPTIVE_LANDING_EVENT_H

#include <stdbool.h>
#include <stdint.h>

/* CAPPO's dungeon cell-0x2E interaction uses a position word and two
 * records. These are runtime words, not inferred map coordinates. */
typedef struct {
    uint16_t interaction_count;
    uint16_t position;
    uint16_t records[2];
    uint16_t event;
    uint16_t event_aux;
} CaptiveLandingEventState;

/* Return the first matching record for the selection dialog at B444. */
bool captive_landing_event_prepare(const CaptiveLandingEventState *state,
                                  unsigned *record);
/* Apply the 7811 branch only after the caller has resolved the dialog.
 * The caller must handle the subsequent 71A1 boundary. */
bool captive_landing_event_commit(CaptiveLandingEventState *state, bool confirmed);

#endif
