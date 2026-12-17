#ifndef CAPTIVE_MAP_REVEAL_H
#define CAPTIVE_MAP_REVEAL_H

#include "game_state.h"

/* CAPPO 659F marks the auxiliary cell and its cardinal neighbors.
 * The 0x60/0x61 cell family suppresses these marks. */
static inline unsigned captive_map_reveal_indices(int x, int y, uint8_t code,
                                                   unsigned indices[5]) {
    if (!indices || x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT ||
        (code & 0x7Eu) == 0x60u) return 0u;
    static const int dx[] = {0, 1, -1, 0, 0};
    static const int dy[] = {0, 0, 0, 1, -1};
    unsigned count = 0u;
    for (unsigned i = 0; i < 5u; ++i) {
        int nx = x + dx[i], ny = y + dy[i];
        if (nx >= 0 && nx < MAP_WIDTH && ny >= 0 && ny < MAP_HEIGHT)
            indices[count++] = (unsigned)(ny * MAP_WIDTH + nx);
    }
    return count;
}

#endif
