#ifndef CAPTIVE_LANDING_EVENT_H
#define CAPTIVE_LANDING_EVENT_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "captive_password.h"

/* CAPPO's dungeon cell-0x2E interaction uses a position word and two
 * records. These are runtime words, not inferred map coordinates. */
typedef struct {
    uint16_t interaction_count;
    uint16_t position;
    uint16_t records[2];
    uint16_t event;
    uint16_t event_aux;
} CaptiveLandingEventState;

/* Resolve the raw packed forward position used by CAPPO CS:2AAD when
 * called with BH=0xFF and CH=0. Coordinates outside the map still wrap as
 * bytes in the original; callers must check map bounds before reading cells. */
bool captive_landing_event_forward_position(uint8_t x, uint8_t y,
                                            unsigned direction,
                                            uint16_t *position);

/* Return the first matching record for the selection dialog at B444. */
bool captive_landing_event_prepare(const CaptiveLandingEventState *state,
                                  unsigned *record);
/* Apply the 7811 branch only after the caller has resolved the dialog.
 * The caller must handle the subsequent 71A1 boundary. */
bool captive_landing_event_commit(CaptiveLandingEventState *state, bool confirmed);
/* CAPPO 90FC applies event 5Bh to the discovery mask while its gate is set.
 * Returns whether a new marker type was discovered. */
bool captive_landing_discover(uint16_t *mask, bool enabled);
/* Final cell byte after CAPPO's 71A1/73D1 redraw for the ordinary
 * cell families. Other families may require external handlers. */
uint8_t captive_landing_redraw_cell(uint8_t cell);
/* CAPPO 9887 followed by 6EFF converts the live passage depth and
 * random high byte into the placement ordinal. This is the first writer
 * call only. The caller must handle the subsequent 6EA3 continuation. */
uint8_t captive_landing_passage_ordinal(uint16_t depth, uint8_t random_high,
                                       uint8_t passage_gate);

/* CAPPO's four 93AE records and parallel 93BE activity bytes. */
typedef struct {
    uint16_t position;
    uint8_t direction, flags, active;
} CaptivePassageRecord;

/* CAPPO 4B95 initializes the four 93AE records and 93BE activity bytes. */
void captive_landing_passages_reset(CaptivePassageRecord records[4]);
/* CAPPO 6F70..6F99 selects command 1Eh from the command strip.
 * position is the lookup word at 5E95, and input_active is the combined
 * 5E82/5E84 input gate. A matching position record enables selection. */
bool captive_landing_passage_select(uint16_t canvas_x, uint8_t cursor_cell,
    bool input_active, uint8_t command, uint16_t position,
    const CaptivePassageRecord records[4], uint8_t *selected_command);
/* 6E88 retires the first matching record and clears bit 2 of a 24h/25h
 * forward cell. Returns false when no position matches. */
bool captive_landing_passage_select_commit(CaptivePassageRecord records[4],
    uint16_t position, uint8_t *cell);
/* CAPPO 6E51 allocates the first inactive entry. 69C5 sets bit 2 of
 * the current cell when the caller's raw BH is 20h. The fourth record
 * byte is retained. A full table leaves the cell and records unchanged. */
bool captive_landing_passage_allocate(CaptivePassageRecord records[4],
    uint16_t position, uint8_t direction, uint8_t raw_bh, uint8_t *cell);

typedef enum {
    CAPTIVE_PASSAGE_INPUT_REDRAW,
    CAPTIVE_PASSAGE_INPUT_LATCHED,
    CAPTIVE_PASSAGE_INPUT_EMPTY,
    CAPTIVE_PASSAGE_INPUT_MARK,
    CAPTIVE_PASSAGE_INPUT_REDRAW_DIRECTION,
    CAPTIVE_PASSAGE_INPUT_ALLOCATE
} CaptivePassageInputBranch;

/* CAPPO 6DCF..6E49 classifies a command before its redraw or allocation.
 * The caller supplies the raw forward cell and the 69AD
 * comparison result for the allocation probe. */
CaptivePassageInputBranch captive_landing_passage_input(uint8_t forward_cell,
    uint16_t canvas_x, uint8_t direction, bool latched, uint8_t command,
    bool both_active_markers, bool allocation_probe_equal, uint8_t *raw_direction);

typedef struct {
    unsigned index;
    uint8_t ordinal;
} CaptivePassageContinuation;

/* One 6EA3 iteration after 985C opens a passage. The selected record's
 * busy word and counter are supplied by the caller when the gate is clear.
 * A successful iteration retires the matching record even if the placement
 * ring is full. The cell receives 6E88's 692C change. The caller applies
 * the placement and sets the redraw-pending flag when this returns true. */
bool captive_landing_passage_continue(uint16_t position, bool gate,
    uint16_t selected_busy, uint8_t selected_counter,
    CaptivePassageRecord records[4], uint8_t *cell, CaptivePassageContinuation *out);
/* Compare the entered text with the generated password before committing.
 * The caller supplies the authenticated seed, index and helper entry mode. */
bool captive_landing_event_password(CaptiveLandingEventState *state,
    const CaptivePasswordTables *tables, uint16_t seed, uint16_t index,
    bool alternate, const char *entered);
/* CS:7831 passes the matched zero-based record index as the password
 * seed and uses B444 mode 1 with the mission word at DS:5E86. */
bool captive_landing_event_confirm(CaptiveLandingEventState *state,
    const CaptivePasswordTables *tables, uint16_t mission_word, const char *entered);
/* A cancelled or unfinished entry leaves the event unchanged. */
bool captive_landing_event_submit(CaptiveLandingEventState *state,
    const CaptivePasswordTables *tables, uint16_t mission_word,
    const CaptivePasswordEntry *entry, CaptivePasswordEditResult result);

/* CAPPO 7855 scans nine position words before opening its selection dialog.
 * The returned selection is one-based. The caller owns the dialog and its
 * subsequent state changes. */
bool captive_panel_selection(uint16_t phase, uint16_t forward_position,
                             const uint16_t positions[9], unsigned *selection);

/* CAPPO 47F0 processes the 16 six-byte link records when entering tile 36.
 * position is updated even when no record matches. The destination byte is
 * cleared on a match, and the source record is retired. Out-of-map targets
 * follow CAPPO's dummy-cell behavior without writing outside the map. */
bool captive_landing_link_enter(uint16_t source, uint8_t records[96],
                                uint8_t *map, size_t map_size,
                                uint16_t *position);

/* CAPPO 6F5F..6F6D and 700E..7023 set the return-dispatch dirty
 * byte at the north edge. target_x is the runtime word at DS:5E7E.
 * The caller owns that word and the surrounding dispatcher. */
void captive_landing_check_return_edge(uint16_t player_x, uint16_t player_y,
                                       uint8_t raw_facing, uint16_t target_x,
                                       uint16_t phase, uint8_t *dirty);

#endif
