#ifndef CAPTIVE_SPAWN_DISPATCH_H
#define CAPTIVE_SPAWN_DISPATCH_H

#include <stdint.h>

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
    CAPTIVE_SPAWN_PLACE = 0x951f
} CaptiveSpawnDispatchBoundary;

typedef struct {
    CaptiveSpawnDispatchBoundary boundary;
    uint8_t direction, dispatch_state;
} CaptiveSpawnDispatchResult;

CaptiveSpawnDispatchResult captive_spawn_dispatch_gate(
    const CaptiveSpawnDispatchInput *input);

#endif
