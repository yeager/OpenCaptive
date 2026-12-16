#ifndef CAPTIVE_SPAWN_DISPATCH_H
#define CAPTIVE_SPAWN_DISPATCH_H

#include <stdint.h>
#include <stdbool.h>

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

#endif
