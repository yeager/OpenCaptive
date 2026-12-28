#ifndef CAPTIVE_SPAWN_DISPATCH_H
#define CAPTIVE_SPAWN_DISPATCH_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "captive_step_records.h"

/* Boundaries of CAPPO's group proximity dispatcher after its 972D call.
 * The caller handles the indicated continuation and the separate 972D effects. */
typedef struct {
    uint16_t position;
    uint16_t random_word;
    uint8_t player_x, player_y;
    uint8_t group_flags, candidate, candidate_table_byte, dispatch_state;
} CaptiveSpawnDispatchInput;

typedef enum {
    CAPTIVE_SPAWN_SPECIAL = 0x9853,
    CAPTIVE_SPAWN_RANDOM = 0x95c2,
    CAPTIVE_SPAWN_DIAGONAL = 0x9571,
    CAPTIVE_SPAWN_RANGE = 0x9597,
    CAPTIVE_SPAWN_DIRECTION_MISMATCH = 0x9532,
    CAPTIVE_SPAWN_UPDATE = 0x9610,
    CAPTIVE_SPAWN_DIRECTION_TURNED = 0x9666,
    CAPTIVE_SPAWN_CHECK_POSITION = 0x95f7,
    CAPTIVE_SPAWN_PLACE = 0x951f
} CaptiveSpawnDispatchBoundary;

typedef struct {
    CaptiveSpawnDispatchBoundary boundary;
    uint8_t direction, dispatch_state;
    uint16_t check_direction_word;
} CaptiveSpawnDispatchResult;

CaptiveSpawnDispatchResult captive_spawn_dispatch_gate(
    const CaptiveSpawnDispatchInput *input);

typedef struct {
    uint16_t random_word, rotated_word, direction_word;
    uint8_t group_flags;
    bool check_position;
} CaptiveSpawnRandomStep;

/* CAPPO 95C2..95F7. A position check requires the separate 6291/978B
 * continuations. The direction word is the value at that call boundary. */
CaptiveSpawnRandomStep captive_spawn_random_step(uint16_t random_word,
    uint8_t group_flags, uint8_t direction);

typedef struct {
    uint8_t cell, step_status, group_header, group_flags, candidate;
    uint8_t player_x, player_y, target_x, target_y;
    uint16_t candidate_flags, dungeon_mode;
} CaptiveSpawnPositionInput;

typedef struct {
    bool accepted;
    uint8_t group_flags;
    bool event_requested;
} CaptiveSpawnPositionResult;

/* CAPPO 978B's result after the separate 6291 cell-step helper. The caller
 * supplies that helper's status and the resulting cell byte. */
CaptiveSpawnPositionResult captive_spawn_position_result(
    const CaptiveSpawnPositionInput *input);

/* CAPPO 6291 in dungeon mode 3. Source and target are the raw map bytes
 * before masking. The record position is the target's y:x word. */
/* CAPPO 6284 uses a separate cell classification outside dungeon mode 3. */
bool captive_spawn_step_status_mode(uint8_t source, uint8_t target,
    uint8_t direction, uint16_t target_position, uint16_t dungeon_mode,
    const CaptiveStepRecords *records, uint8_t *status);
bool captive_spawn_step_status(uint8_t source, uint8_t target,
    uint8_t direction, uint16_t target_position,
    const CaptiveStepRecords *records, uint8_t *status);

/* CAPPO 69AD tests the 6284 result and its returned cell family.
 * The caller resolves the forward cell and the live position records. */
bool captive_spawn_passage_probe_equal(uint8_t source, uint8_t target,
    uint8_t direction, uint16_t target_position, uint16_t dungeon_mode,
    const CaptiveStepRecords *records, bool *equal);

/* Finish 95F7..960D using the 6291 and 978B results. The accepted path
 * changes the group's direction to the checked direction. */
bool captive_spawn_check_position(uint8_t source, uint16_t target_position,
    uint16_t direction_word, const CaptiveStepRecords *records,
    const CaptiveSpawnPositionInput *input, CaptiveSpawnPositionResult *result);

typedef enum {
    CAPTIVE_SPAWN_MOVED, CAPTIVE_SPAWN_EVENT, CAPTIVE_SPAWN_TURNED
} CaptiveSpawnUpdateAction;

typedef struct {
    uint16_t position;
    uint8_t flags, timer;
    CaptiveSpawnUpdateAction action;
} CaptiveSpawnUpdate;

/* Finish 9610..9666 after the position check. The caller applies map marker
 * changes when MOVED and handles the separate event continuation for EVENT. */
CaptiveSpawnUpdate captive_spawn_update(uint16_t position, uint16_t target,
    uint8_t timer, uint8_t timer_source, uint8_t direction, uint16_t random_word,
    CaptiveSpawnPositionResult check);

typedef struct {
    CaptiveSpawnDispatchBoundary boundary;
    uint8_t target_direction, dispatch_state, pending, flags;
} CaptiveSpawnProximity;

/* Continue the diagonal/range gate at 9571/9597. auxiliary is the second
 * map byte at the group position. */
CaptiveSpawnProximity captive_spawn_proximity_continue(
    CaptiveSpawnDispatchBoundary boundary, uint8_t flags, uint8_t x, uint8_t y,
    uint8_t player_x, uint8_t player_y, uint16_t dungeon_mode,
    uint8_t auxiliary, uint8_t dispatch_state);

typedef struct {
    uint8_t flags, timer;
    bool place, update;
} CaptiveSpawnDirectionChange;

/* CS:9532..956E and the 9636/964A turn continuations. Called after
 * the proximity gate reports a direction mismatch; target_direction is
 * the direction toward the party. */
CaptiveSpawnDirectionChange captive_spawn_direction_change(uint8_t flags,
    uint8_t target_direction, uint16_t random_word, uint8_t candidate_table_byte,
    uint8_t timer, uint8_t timer_source, uint8_t pending);

typedef enum {
    CAPTIVE_SPECIAL_RETURN,
    CAPTIVE_SPECIAL_EFFECT_THEN_FINALIZE,
    CAPTIVE_SPECIAL_EFFECT_THEN_RECHECK
} CaptiveSpawnSpecialAction;

typedef struct {
    uint16_t position;
    uint8_t group_flags, cell;
    CaptiveSpawnSpecialAction action;
} CaptiveSpawnSpecial;

/* CS:9853 through the first effect call or return. The caller handles the
 * effect and its continuation, including rechecking the pending byte. */
CaptiveSpawnSpecial captive_spawn_special_begin(uint16_t position,
    uint8_t group_flags, uint8_t cell, uint8_t pending);

typedef struct {
    uint16_t random_word, rotated_word, latched_word, active_word, mode_word;
} CaptiveSpawnClock;

typedef enum {
    CAPTIVE_SCHEDULE_INVALID = -1, CAPTIVE_SCHEDULE_DONE, CAPTIVE_SCHEDULE_DUE
} CaptiveSpawnScheduleResult;

/* CAPPO 5063..506E retains only the previous attention bit at scan start. */
uint8_t captive_spawn_dispatch_scan_begin(uint8_t previous_state);

/* CAPPO 9412..9435 advances the shared clock once per scan. */
void captive_spawn_schedule_begin(CaptiveSpawnClock *clock);

/* Scan CAPPO's packed group records in order, updating their timer bytes.
 * Start cursor at zero. On DUE, dispatch that record before requesting the
 * next one. The buffer must include the signed-size terminator. */
CaptiveSpawnScheduleResult captive_spawn_schedule_next(uint8_t *records,
    size_t size, size_t *cursor, size_t *due_offset);

#endif
