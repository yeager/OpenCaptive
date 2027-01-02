#include "liberation_citygen_grid.h"
#include <string.h>

/*
 * City generator of Liberation: Captive 2.
 *
 * This is a port of CityGen 1.12, the overlay the original game loads to lay
 * out a city. It follows the original routine by routine, including the order
 * in which the random generator is advanced, so that a mission and city number
 * give the same streets, houses and addresses as the Amiga and CD32 releases.
 * tests/test_liberation_citygen_grid.c holds checksums of original cities.
 *
 * During generation a cell holds a type in bits 0-5 and a direction in bits
 * 6-7. finalize_cells() turns that into the two planes used at run time.
 * Directions are 0 north, 1 east, 2 south and 3 west.
 */

/* Neighbouring city in each direction (N, E, S, W) for the nine cities of a
 * mission, or -1 where the map ends. */
const int8_t citygrid_neighbours[9][4] = {
    {-1, 1, 8, 7},
    {-1, -1, 2, 0},
    {1, -1, 3, 8},
    {2, -1, -1, 4},
    {8, 3, -1, 5},
    {6, 4, -1, -1},
    {7, 8, 5, -1},
    {-1, 0, 6, -1},
    {0, 2, 4, 6},
};

static const uint8_t road_tiles[13][16] = {
    {0x00, 0x02, 0x81, 0x96, 0x00, 0x01, 0xC3, 0x41, 0x00, 0xC4, 0xC1, 0xC1, 0x00, 0x00, 0xD7, 0x00},
    {0x00, 0x02, 0x81, 0x00, 0x00, 0x01, 0x81, 0x00, 0x00, 0x02, 0x81, 0x00, 0x00, 0x01, 0x81, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x41, 0x41, 0x17, 0x01, 0x03, 0xC1, 0x00, 0x01, 0x81, 0xD6},
    {0x00, 0x02, 0x81, 0x99, 0x00, 0x05, 0x87, 0x42, 0x1A, 0x02, 0x81, 0xC9, 0x00, 0x01, 0x81, 0xD8},
    {0x56, 0x02, 0x81, 0x00, 0x42, 0x83, 0x81, 0x97, 0xC1, 0xC1, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x42, 0x41, 0x42, 0x41, 0xC1, 0xC1, 0xC1, 0xC1, 0x00, 0x00, 0x00, 0x00},
    {0x59, 0x02, 0x89, 0x98, 0x42, 0x47, 0x42, 0x41, 0xC1, 0xC5, 0xC1, 0xC1, 0x00, 0x00, 0xDA, 0x00},
    {0x00, 0x57, 0x00, 0x00, 0x42, 0x41, 0x44, 0x00, 0xC1, 0x43, 0x81, 0x00, 0x16, 0x01, 0x81, 0x00},
    {0x58, 0x02, 0x81, 0x00, 0x4A, 0x01, 0x81, 0x9A, 0xC1, 0x08, 0x85, 0x00, 0x19, 0x01, 0x81, 0x00},
    {0x00, 0x5A, 0x00, 0x00, 0x42, 0x41, 0x46, 0x41, 0xC1, 0xC1, 0xC7, 0xC1, 0x18, 0x0A, 0x81, 0xD9},
    {0x6F, 0x02, 0x89, 0xAF, 0x4A, 0x47, 0x87, 0x42, 0xC1, 0x07, 0xC7, 0xC9, 0x2F, 0x0A, 0x81, 0xEF},
    {0x5B, 0x02, 0x89, 0x9B, 0x42, 0x47, 0x46, 0x41, 0xC1, 0xC5, 0xC7, 0xC1, 0x1B, 0x0A, 0x81, 0xDB},
    {0x5B, 0x02, 0x81, 0x9B, 0x4A, 0x05, 0x87, 0x42, 0xC1, 0x08, 0x85, 0xC9, 0x1B, 0x01, 0x81, 0xDB},
};

/* Cell on the near side of a side-street start */
static const int16_t side_tail[4] = { 64, -1, -64, 1 };

/* Junction corner positions */
static const int16_t side_end_a[4] = { 129, 62, -129, -62 };

/* Junction corner positions */
static const int16_t side_end_b[4] = { 65, 63, -65, -63 };

/* Junction corner positions */
static const int16_t side_end_c[4] = { -65, -63, 65, 63 };

/* Two cells ahead */
static const int16_t two_ahead[4] = { -128, 2, 128, -2 };

/* Two cells to the side */
static const int16_t two_left[4] = { -2, -128, 2, 128 };

/* Two cells to the side */
static const int16_t two_right[4] = { 2, 128, -2, -128 };

/* One cell to the left */
static const int16_t one_left[4] = { -1, -64, 1, 64 };

/* One cell to the right */
static const int16_t one_right[4] = { 1, 64, -1, -64 };

/* Outer corner of a bend */
static const int16_t turn_corner[4] = { 63, -65, -63, 65 };

/* Cells that must be empty for a left bend */
static const int16_t clear_left[4][8] = {
    {-66, -65, -64, -2, -1, 1, 62, 63},
    {-127, -63, 1, -128, -64, 64, -129, -65},
    {66, 65, 64, 2, 1, -1, -62, -63},
    {127, 63, -1, 128, 64, -64, 129, 65},
};

/* Cells that must be empty for a right bend */
static const int16_t clear_right[4][8] = {
    {-64, -63, -62, -1, 1, 2, 63, 66},
    {1, 65, 129, -64, 64, 128, -65, 127},
    {64, 63, 62, 1, -1, -2, -63, -66},
    {-1, -65, -129, 64, -64, -128, 65, -127},
};

/* Cells that must be empty to go straight on */
static const int16_t clear_ahead[4][6] = {
    {-65, -64, -63, -129, -128, -127},
    {-63, 1, 65, -62, 2, 66},
    {65, 64, 63, 129, 128, 127},
    {63, -1, -65, 62, -2, -66},
};

/* Cells that must be empty where a side street starts; the last one may
 * hold the kerb of the street it leaves */
static const int16_t clear_start[4][11] = {
    {-65, -64, -63, -129, -128, -127, -193, -192, -191, 129, 64},
    {-63, 1, 65, -62, 2, 66, -61, 3, 67, 62, -1},
    {65, 64, 63, 129, 128, 127, 193, 192, 191, -129, -64},
    {63, -1, -65, 62, -2, -66, 61, -3, -67, -62, 1},
};

/* Entrance path corners */
static const int16_t path_side_a[4] = { -65, -63, 65, 63 };

/* Entrance path corners */
static const int16_t path_side_b[4] = { 65, 63, -65, -63 };

/* Entrance path corners */
static const int16_t path_front[4][3] = {
    {-64, -63, 1},
    {1, 65, 64},
    {64, 63, -1},
    {-1, -65, -64},
};

/* Courtyard cells */
static const int16_t court_cells[5][4] = {
    {-64, 1, 64, -1},
    {-128, 2, 128, -2},
    {-127, 66, 127, -66},
    {-192, 3, 192, -3},
    {-191, 67, 191, -67},
};

/* House footprints: six cells, then two cells that must not be walls */
static const int16_t house_template[4][8] = {
    {63, 64, 65, 127, 128, 129, 66, 62},
    {-65, -1, 63, -66, -2, 62, 127, -129},
    {-63, -64, -65, -127, -128, -129, -66, -62},
    {65, 1, -63, 66, 2, -62, -127, 129},
};

/* Premises footprints: seven cells, two cells that must not be walls, and the
 * offset of the cell where the path starts */
static const int16_t premises_template[4][10] = {
    {127, 128, 129, 191, 192, 193, 64, 130, 126, 128},
    {-66, -2, 62, -67, -3, 61, -1, 126, -130, -2},
    {-127, -128, -129, -191, -192, -193, -64, -130, -126, -128},
    {66, 2, -62, 67, 3, -61, 1, -126, 130, 2},
};

static const uint8_t house_cells[6] = { 0xE0, 0x1E, 0x20, 0xA0, 0x9F, 0x60 };

static const uint8_t premises_cells[7] = { 0xD5, 0x13, 0x15, 0x95, 0x94, 0x55, 0x0D };

static const uint8_t houses_per_city[9] = { 0x46, 0x64, 0x46, 0x64, 0x46, 0x64, 0x46, 0x64, 0x1E };

static const uint8_t premises_per_city[9] = { 0x28, 0x0A, 0x28, 0x0A, 0x28, 0x0A, 0x28, 0x0A, 0x3C };

static const uint8_t walkers_per_city[9] = { 0x04, 0x03, 0x04, 0x03, 0x04, 0x02, 0x04, 0x03, 0x06 };

static const uint8_t fliers_per_city[9] = { 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x03 };

static const uint8_t gang_base[9] = { 0x04, 0x03, 0x04, 0x03, 0x04, 0x03, 0x04, 0x03, 0x05 };

static const uint8_t patrol_base[9] = { 0x04, 0x06, 0x04, 0x06, 0x04, 0x06, 0x04, 0x06, 0x03 };

/* The original keeps the three planes, the address table and a small map
 * behind each other in one block, and some loops read past a plane. mem[]
 * keeps that layout; GUARD covers reads just outside it. */
#define GUARD 512
#define ADDRESSES (CITYGRID_CELLS * 3)
#define STREETS (ADDRESSES + 0x1CC)
#define MEM_SIZE (STREETS + 256)

typedef struct {
    uint8_t mem[GUARD + MEM_SIZE + GUARD];
    uint8_t snap[GUARD + CITYGRID_CELLS + GUARD];
    uint8_t meta[64];
    uint8_t meta_id[64];
    uint16_t rng;
    uint16_t mission, city;
    /* Mutable copies of the plot's building records. */
    uint8_t *list[2];
    unsigned list_count[2];
    size_t list_bytes[2];
    unsigned exits, exit_count;
    unsigned meta_start;
    uint16_t walk_heading, walk_back;
    bool walk_resumed;
    unsigned street;      /* 11fe: last main street number */
    unsigned side_street; /* 11ff */
    unsigned premises;    /* 1201 */
    unsigned houses;      /* 1200 */
    int tries;
    uint8_t ground;       /* 10ef: ground style stored in plane 1 */
    int steps;            /* 10e6 */
    bool start_fits;
    uint8_t visitor_wait[2];
    CityGridVisitor visitor[2];
    unsigned record_left, record_index;
    bool in_second_list;
    CityGridState *out;
} Gen;

static uint8_t *cell(Gen *g, int pos) {
    static uint8_t outside[4]; /* room for a whole address */
    if (pos < -GUARD || pos > MEM_SIZE + GUARD - 4) {
        memset(outside, 0, sizeof(outside));
        return outside;
    }
    return &g->mem[GUARD + pos];
}
static uint8_t *ground_at(Gen *g, int pos) { return cell(g, pos + CITYGRID_CELLS); }
static uint8_t *owner_at(Gen *g, int pos) { return cell(g, pos + CITYGRID_CELLS * 2); }
static uint8_t *snap_at(Gen *g, int pos) {
    static uint8_t outside;
    if (pos < -GUARD || pos >= CITYGRID_CELLS + GUARD) {
        outside = 0;
        return &outside;
    }
    return &g->snap[GUARD + pos];
}
static uint8_t *address(Gen *g, int index) { return cell(g, ADDRESSES + index * 4); }
static int address_pos(Gen *g, int index) {
    const uint8_t *a = address(g, index);
    return (int16_t)((a[0] << 8) | a[1]);
}
static unsigned type_of(uint8_t v) { return v & 0x3Fu; }
static unsigned dir_of(uint8_t v) { return v >> 6; }

static uint16_t roll(Gen *g) {
    g->rng = (uint16_t)(g->rng * 0x5E5u + 0x29u);
    return g->rng;
}

static const int8_t step_x[4] = { 0, 1, 0, -1 };
static const int8_t step_y[4] = { -1, 0, 1, 0 };
static const int step_pos[4] = { -CITYGRID_WIDTH, 1, CITYGRID_WIDTH, -1 };

typedef struct { int x, y, pos; unsigned dir; } Walker;

static void walker_step(Walker *w) {
    w->x = (w->x + step_x[w->dir & 3]) & 0xFF;
    w->y = (w->y + step_y[w->dir & 3]) & 0xFF;
    w->pos += step_pos[w->dir & 3];
}
static Walker walker_random(Gen *g) {
    unsigned r = roll(g) >> 2;
    Walker w = { (int)(r & 63), (int)((r >> 6) & 63), (int)(r & 0xFFF), (r >> 12) & 3 };
    return w;
}
static bool walker_inside(const Walker *w) {
    return w->x > 4 && w->x <= 0x3A && w->y > 4 && w->y <= 0x3A;
}

static void take_snapshot(Gen *g) {
    memcpy(g->snap + GUARD, g->mem + GUARD, CITYGRID_CELLS);
}
static void use_snapshot(Gen *g) {
    memcpy(g->mem + GUARD, g->snap + GUARD, CITYGRID_CELLS);
}

/* ---- Main streets on an 8x8 map ------------------------------------- */

static const uint8_t exit_cell[4][2] = { {3, 0}, {6, 3}, {3, 6}, {0, 3} };

static void find_exits(Gen *g) {
    g->exits = 0;
    g->exit_count = 0;
    for (unsigned d = 0; d < 4; d++) {
        if (citygrid_neighbours[g->city][d] < 0) continue;
        g->exits |= 1u << d;
        g->exit_count++;
    }
}

static unsigned next_exit(const Gen *g, unsigned dir) {
    dir &= 3;
    while (!(g->exits >> dir & 1)) dir = (dir + 1) & 3;
    return dir;
}

static void walk_main_street(Gen *g, unsigned dir, int x, int y, unsigned heading) {
    g->walk_heading = (uint16_t)dir;
    for (;;) {
        unsigned at = (unsigned)(y * 8 + x) & 63u;
        if (!g->meta_id[at]) g->meta_id[at] = (uint8_t)g->street;
        bool resumed = g->walk_resumed;
        g->walk_resumed = false;
        if (!resumed) {
            uint8_t before = g->meta[at];
            heading = g->walk_heading;
            g->walk_back = (uint16_t)(heading ^ 2);
            g->meta[at] |= (uint8_t)(1u << ((heading ^ 2) & 7));
            if (before) return;
            unsigned r = (roll(g) >> 8) & 3;
            if (!(r & 1)) heading -= r - 1;
        }
        for (;;) {
            heading &= 3;
            bool edge = (heading == 0 && y == 0) || (heading == 1 && x == 6) ||
                        (heading == 2 && y == 6) || (heading == 3 && x == 0);
            if (!edge) break;
            do {
                heading += (g->rng & 0x0800) ? 3 : 1;
                heading &= 3;
            } while (heading == g->walk_back);
        }
        g->walk_heading = (uint16_t)heading;
        g->meta[at] |= (uint8_t)(1u << heading);
        x += step_x[heading];
        y += step_y[heading];
    }
}

static void lay_main_streets(Gen *g) {
    g->street = 1;
    unsigned dir = roll(g);
    for (unsigned i = 0; i < g->exit_count; i++) {
        dir = next_exit(g, dir);
        g->meta_start = exit_cell[dir][1] * 8u + exit_cell[dir][0];
        g->walk_resumed = false;
        walk_main_street(g, dir ^ 2, exit_cell[dir][0], exit_cell[dir][1], 0);
        g->street++;
        dir++;
    }
}

static void mark_reachable(Gen *g, int x, int y, unsigned bit, int from) {
    unsigned at = (unsigned)(y * 8 + x);
    uint8_t v = g->meta[at];
    if (!v || (v >> bit & 1)) return;
    g->meta[at] |= (uint8_t)(1u << bit);
    for (int d = 0; d < 4; d++) {
        if (d == from || !(v >> d & 1)) continue;
        int nx = x + step_x[d], ny = y + step_y[d];
        if (nx < 0 || ny < 0 || nx == 7 || ny == 7) continue;
        mark_reachable(g, nx, ny, bit, d ^ 2);
    }
}

/* Add streets until every way out of the city can be reached from the last. */
static void connect_main_streets(Gen *g) {
    for (;;) {
        for (int i = 0; i < 64; i++) g->meta[i] &= 0x0F;
        unsigned dir = 0;
        for (unsigned i = 0; i < g->exit_count; i++) {
            dir = next_exit(g, dir);
            g->meta_start = exit_cell[dir][1] * 8u + exit_cell[dir][0];
            mark_reachable(g, exit_cell[dir][0], exit_cell[dir][1], dir + 4, -1);
            dir++;
        }
        if ((unsigned)(g->meta[g->meta_start] >> 4) == g->exits) break;
        unsigned hi, links;
        do {
            hi = roll(g) >> 8;
            links = g->meta[hi & 63] & 15u;
        } while (g->meta[hi & 63] == 0 || links == 15);
        unsigned dir2 = (g->rng >> 2) & 3;
        while (links >> dir2 & 1) dir2++;
        g->walk_resumed = true;
        uint16_t saved = g->rng;
        walk_main_street(g, dir2, (int)(hi & 7), (int)((hi >> 3) & 7), links);
        g->rng = saved;
        g->street++;
    }
    g->street--;
}

static void stamp_tile(Gen *g, int pos, unsigned links, uint8_t owner) {
    links &= 15;
    if (links == 15) {
        unsigned r = (roll(g) >> 8) & 3;
        if (r != 3) links += r;
    }
    int tile = (int)links - 3;
    if (tile < 0) return;
    if (tile != 0 && --tile >= 4) tile--;
    for (int row = 0; row < 4; row++)
        for (int col = 0; col < 4; col++) {
            int at = pos + row * CITYGRID_WIDTH + col;
            *owner_at(g, at) = owner;
            *cell(g, at) = road_tiles[tile][row * 4 + col];
        }
}

static void draw_main_streets(Gen *g) {
    uint16_t saved = g->rng;
    for (int y = 0; y < 7; y++)
        for (int x = 0; x < 7; x++) {
            int pos = 0x186 + y * 512 + x * 8;
            unsigned at = (unsigned)(y * 8 + x);
            uint8_t links = g->meta[at], owner = g->meta_id[at];
            stamp_tile(g, pos, links, owner);
            if (links & 2) stamp_tile(g, pos + 4, 10, owner);
            if (links & 4) stamp_tile(g, pos + 0x100, 5, owner);
        }
    if (g->exits & 1) {
        stamp_tile(g, 0x1E, 5, g->meta_id[0x03]);
        stamp_tile(g, 0x9E, 5, g->meta_id[0x03]);
    }
    if (g->exits & 2) stamp_tile(g, 0x7BC, 10, g->meta_id[0x1E]);
    if (g->exits & 4) stamp_tile(g, 0xF1E, 5, g->meta_id[0x33]);
    if (g->exits & 8) {
        stamp_tile(g, 0x780, 10, g->meta_id[0x18]);
        stamp_tile(g, 0x782, 10, g->meta_id[0x18]);
    }
    g->rng = saved;
}

/* The edge keeps what it replaced in plane 1, so that the ways out show. */
static void draw_border(Gen *g) {
    for (int i = 0; i < CITYGRID_CELLS; i++) {
        int x = i & 63, y = i >> 6;
        if (x && x != 63 && y && y != 63) continue;
        *ground_at(g, i) = *cell(g, i);
        *cell(g, i) = 0xFF;
    }
}

/* ---- Side streets --------------------------------------------------- */

static void mark_side(Gen *g, int pos, uint8_t ground) {
    *ground_at(g, pos) = ground;
    *owner_at(g, pos) = (uint8_t)g->side_street;
}

static bool snap_clear(Gen *g, int pos, const int16_t *offsets, int count) {
    for (int i = 0; i < count; i++)
        if (*snap_at(g, pos + offsets[i])) return false;
    return true;
}

static bool can_bend(Gen *g, const Walker *w, bool right) {
    unsigned dir = (w->dir + (right ? 1u : 3u)) & 3;
    if ((dir == 0 && w->y <= 4) || (dir == 1 && w->x > 0x3A) ||
        (dir == 2 && w->y > 0x3A) || (dir == 3 && w->x <= 4)) return false;
    return snap_clear(g, w->pos, (right ? clear_right : clear_left)[w->dir], 8);
}

static void side_step(Gen *g, Walker *w) {
    walker_step(w);
    *owner_at(g, w->pos) = (uint8_t)g->side_street;
}

/* End at a main street's pavement. */
static bool finish_at_pavement(Gen *g, Walker *w) {
    uint8_t dir = (uint8_t)(w->dir << 6);
    *snap_at(g, w->pos) = 0x0D | dir;
    side_step(g, w);
    if (*snap_at(g, w->pos + one_right[w->dir])) return false;
    if (*snap_at(g, w->pos + one_left[w->dir])) return false;
    int end = w->pos + one_left[w->dir];
    *snap_at(g, end) = 0x18 | dir;
    mark_side(g, end, 0);
    *snap_at(g, w->pos) = 0x09 | dir;
    return true;
}

/* End in a junction with another side street. */
static bool finish_at_side_street(Gen *g, Walker *w) {
    int ahead = w->pos + two_ahead[w->dir];
    if (!*cell(g, ahead)) return false;
    unsigned other = dir_of(*snap_at(g, ahead));
    if ((other & 1) == (w->dir & 1)) return false;
    bool mirrored = w->dir != ((other + 1) & 3);
    uint8_t dir = (uint8_t)(w->dir << 6);
    *snap_at(g, w->pos) = 0x0D | dir;
    side_step(g, w);
    if (*snap_at(g, w->pos + one_right[w->dir])) return false;
    if (*snap_at(g, w->pos + two_left[w->dir])) return false;
    if (*snap_at(g, w->pos + two_right[w->dir])) return false;
    int end = w->pos + two_ahead[w->dir];
    if (*snap_at(g, end)) return false;
    *snap_at(g, end) = dir | (mirrored ? 0x17 : 0x16);
    uint8_t other_owner = *owner_at(g, w->pos + step_pos[w->dir]);
    *ground_at(g, end) = 8;
    *owner_at(g, end) = other_owner;
    *snap_at(g, w->pos) = dir | (mirrored ? 0x0B : 0x0C);
    return true;
}

static bool grow_side_street(Gen *g, Walker w, bool from_kerb) {
    g->start_fits = false;
    for (int t = 0; t < 4 && !g->start_fits; t++) {
        if (snap_clear(g, w.pos, clear_start[w.dir], 10)) {
            unsigned kerb = type_of(*snap_at(g, w.pos + clear_start[w.dir][10]));
            if (!from_kerb || kerb == 1 || kerb == 2) g->start_fits = true;
        }
        if (!g->start_fits) w.dir = (w.dir + 1) & 3;
    }
    if (!g->start_fits) return false;

    uint8_t *start = snap_at(g, w.pos);
    if (from_kerb) {
        uint8_t *tail = snap_at(g, w.pos + side_tail[w.dir]);
        unsigned along = (dir_of(*tail) + 1) & 3;
        *tail += 4;
        *start += 4;
        if (w.dir != along) *tail += 2;
        else *start += 2;
        uint8_t dir = *tail & 0xC0;
        int at = w.pos + side_end_a[w.dir];
        *snap_at(g, at) = 0x1A | dir;
        mark_side(g, at, 8);
        at = w.pos + side_end_c[w.dir];
        *snap_at(g, at) = 0x19 | (dir ^ 0x80);
        mark_side(g, at, 8);
    } else {
        bool mirrored = w.dir != ((dir_of(*start) + 1) & 3);
        *start += mirrored ? 4 : 3;
        int at = w.pos + (mirrored ? side_end_c : side_end_b)[w.dir];
        if (*snap_at(g, at)) return false;
        *snap_at(g, at) = (*start & 0xC0) | (mirrored ? 0x19 : 0x1A);
        mark_side(g, at, 8);
    }

    for (bool first = true;; first = false) {
        if (!first) {
            unsigned ahead = type_of(*snap_at(g, w.pos + two_ahead[w.dir]));
            if (ahead == 1 || ahead == 2) return finish_at_pavement(g, &w);
            if (ahead == 0x0D) return finish_at_side_street(g, &w);
            if (!snap_clear(g, w.pos, clear_ahead[w.dir], 6)) return false;
        }
        bool bend = (w.dir == 0 && w.y <= 3) || (w.dir == 1 && w.x > 0x3B) ||
                    (w.dir == 2 && w.y > 0x3B) || (w.dir == 3 && w.x <= 3);
        if (!bend && --g->steps < 0) {
            g->steps = (roll(g) >> 8) + 8;
            bend = true;
        }
        if (bend) {
            bool right = (roll(g) & 0x8000) != 0;
            if (!can_bend(g, &w, right)) {
                right = !right;
                if (!can_bend(g, &w, right)) return false;
            }
            uint8_t dir = (uint8_t)(w.dir << 6);
            *snap_at(g, w.pos) = right ? (uint8_t)(0x0E | dir)
                                       : (uint8_t)((0x0F | dir) + 0x40);
            int at = w.pos + turn_corner[w.dir];
            *snap_at(g, at) = dir | (right ? 0x17 : 0x16);
            mark_side(g, at, 0);
            w.dir = (w.dir + (right ? 1 : 3)) & 3;
        }
        side_step(g, &w);
        *snap_at(g, w.pos) = (uint8_t)((w.dir << 6) | 0x0D);
    }
}

static bool add_side_street(Gen *g) {
    take_snapshot(g);
    for (;;) {
        Walker w = walker_random(g);
        unsigned found = 0;
        for (unsigned t = 0; t < 4 && !found; t++) {
            Walker at = w;
            at.dir = (w.dir + t) & 3;
            for (; walker_inside(&at) && !found; walker_step(&at)) {
                unsigned v = type_of(*cell(g, at.pos));
                if (v == 1 || v == 2) found = 2;
                else if (v == 0x0D) found = 1;
                if (found) { w = at; break; }
            }
        }
        if (!found) continue;
        uint16_t saved = g->rng;
        g->steps = (g->rng >> 8) + 8;
        bool ok = grow_side_street(g, w, found == 2);
        g->rng = saved;
        /* A start without room is replaced without counting as an attempt. */
        if (!g->start_fits) continue;
        if (ok) {
            use_snapshot(g);
            g->side_street++;
        }
        return ok;
    }
}

static void lay_side_streets(Gen *g) {
    g->side_street = g->street + 1;
    int tries = 0x7FF, wanted = 50;
    for (;;) {
        bool ok = add_side_street(g);
        if (--tries < 0) break;
        if (ok && --wanted == 0) break;
    }
    g->side_street = (g->side_street - (g->street + 1)) & 0xFF;
}

/* ---- Premises and houses -------------------------------------------- */

/* Find a stretch of street with room for a footprint. Returns the direction
 * of the template, or -1 when the search gives up. */
static int find_plot(Gen *g, const int16_t *templates, int stride, int solid, int *pos) {
    while (--g->tries >= 0) {
        uint16_t r = roll(g);
        int at = (r >> 2) & 0xFFF;
        bool found = type_of(*cell(g, at)) == 0x0D;
        for (unsigned i = 0; i < 4 && !found; i++) {
            unsigned d = ((r >> 14) + i) & 3;
            int x = (at & 63) + step_x[d], y = (at >> 6) + step_y[d];
            if (x < 0 || y < 0 || x > 63 || y > 63) continue;
            if (*cell(g, at + step_pos[d]) != 0x0D) continue;
            at += step_pos[d];
            found = true;
        }
        if (!found) continue;
        unsigned d = dir_of(*cell(g, at)) + ((r & 0x8000) ? 3 : 1);
        for (int side = 0; side < 2; side++) {
            d = (d + 2) & 3;
            const int16_t *t = templates + d * (unsigned)stride;
            bool fits = true;
            for (int i = 0; i < solid && fits; i++)
                if (*cell(g, at + t[i])) fits = false;
            for (int i = solid; i < solid + 2 && fits; i++) {
                unsigned v = type_of(*cell(g, at + t[i]));
                if (v > 0x12 && v <= 0x15) fits = false;
            }
            if (!fits) continue;
            *pos = at;
            return (int)d;
        }
    }
    return -1;
}

static void put_building(Gen *g, int pos, unsigned dir, const int16_t *t,
                         const uint8_t *cells, int count, uint8_t number) {
    uint8_t *a = address(g, (int)number - 1);
    a[0] = (uint8_t)(pos >> 8);
    a[1] = (uint8_t)pos;
    a[2] = 0xFF;
    a[3] = 7;
    *owner_at(g, pos) |= 0x80;
    for (int i = 0; i < count; i++) {
        int at = pos + t[i];
        *cell(g, at) = (uint8_t)(cells[i] + (dir << 6));
        *ground_at(g, at) = g->ground;
        *owner_at(g, at) = number;
    }
}

static void put_owned(Gen *g, int pos, uint8_t value) {
    *cell(g, pos) = value;
    *ground_at(g, pos) = g->ground;
    *owner_at(g, pos) = (uint8_t)g->premises;
}

/* Turn a wall end into a yard when the space behind it is free. */
static bool add_yard(Gen *g, int pos, unsigned dir) {
    if (type_of(*cell(g, pos + court_cells[0][dir])) != 0x0D) return false;
    for (int i = 1; i < 5; i++)
        if (*cell(g, pos + court_cells[i][dir])) return false;
    *cell(g, pos + court_cells[0][dir]) += 0x0F;
    uint8_t d = *cell(g, pos) & 0xC0;
    static const uint8_t yard[4] = { 0xD4, 0x55, 0xD5, 0x15 };
    for (int i = 0; i < 4; i++)
        put_owned(g, pos + court_cells[i + 1][dir], (uint8_t)(d + yard[i]));
    *cell(g, pos) = 0x12;
    return true;
}

/* Walk about inside the premises and push out the wall that is reached last. */
static void add_wing(Gen *g, int start) {
    unsigned r = roll(g);
    int wall = -1, pos = start;
    int steps = (int)((r >> 2) & 7) + 1;
    unsigned dir = dir_of(*cell(g, start)) + 2;
    unsigned straight = ((g->rng >> 4) & 7) + 1;
    do {
        uint8_t v = *cell(g, pos);
        unsigned d = dir_of(v), t = type_of(v), open = 0xCC;
        if (t == 0x12) open = 0xFF;
        else if (t == 0x1C) open = 0xAA;
        else if (t == 0x13) open = 0xEE;
        else if (t == 0x14) {
            open = 0xEE;
            /* The original unbalances its stack here and leaves the walk. */
            if (add_yard(g, pos, d)) return;
        }
        open = ((open << d) | (open >> (8 - d))) & 0xFF;
        if (straight-- == 0) {
            dir = roll(g);
            straight = (g->rng >> 4) & 7;
        }
        unsigned turned = 0;
        dir &= 3;
        while (!(open >> dir & 1)) {
            do {
                dir = (g->rng & 0x8000) ? dir - 1 : dir + 1;
                turned = (turned + 1) & 3;
            } while (turned == 2);
            dir &= 3;
        }
        pos += step_pos[dir];
        if (type_of(*cell(g, pos)) == 0x15) wall = pos;
    } while (--steps >= 0);
    if (wall < 0) return;

    const int16_t *front = path_front[dir_of(*cell(g, wall))];
    for (int i = 0; i < 3; i++)
        if (*cell(g, wall + front[i])) return;

    uint8_t d = *cell(g, wall) & 0xC0;
    *cell(g, wall) = 0x12;
    *ground_at(g, wall) = g->ground;

    uint8_t *side = cell(g, wall + path_side_a[d >> 6]);
    uint8_t value = (uint8_t)(d + 0xD5);
    if (*side == (uint8_t)(d + 0x15)) {
        value = (uint8_t)(*side - 1);
        *side = value;
    } else if (*side == (uint8_t)(d + 0x54)) {
        value = (uint8_t)(*side - 0x40);
        *side = 0x12;
    }
    put_owned(g, wall + front[0], value);
    put_owned(g, wall + front[1], (uint8_t)(d + 0x15));

    side = cell(g, wall + path_side_b[d >> 6]);
    value = (uint8_t)(d + 0x55);
    if (*side == (uint8_t)(d + 0x15)) {
        value = (uint8_t)(*side - 1 + 0x40);
        *side = value;
    } else if (*side == (uint8_t)(d + 0x14)) {
        value = (uint8_t)(*side + 0x40);
        *side = 0x12;
    }
    put_owned(g, wall + front[2], value);
}

static void place_premises(Gen *g) {
    g->premises = 1;
    g->tries = 0xFFF;
    for (int left = premises_per_city[g->city]; left >= 0; left--) {
        unsigned style = ((g->rng >> 8) & 15) + 1;
        g->ground = (uint8_t)(style > 15 ? 7 : style);
        int pos = 0;
        int dir = find_plot(g, premises_template[0], 10, 7, &pos);
        if (dir < 0) continue;
        const int16_t *t = premises_template[dir];
        put_building(g, pos, (unsigned)dir, t, premises_cells, 7, (uint8_t)g->premises);
        uint16_t saved = g->rng;
        for (int i = 0; i < 10; i++) add_wing(g, pos + t[9]);
        g->premises = (g->premises + 1) & 0xFF;
        g->rng = saved;
    }
    g->premises = (g->premises - 1) & 0xFF;
}

static void place_houses(Gen *g) {
    g->houses = (g->premises + 1) & 0xFF;
    g->tries = 0xFFF;
    for (int left = houses_per_city[g->city]; left >= 0; left--) {
        g->ground = (uint8_t)((g->rng >> 8) & 1);
        int pos = 0;
        int dir = find_plot(g, house_template[0], 8, 6, &pos);
        if (dir < 0) continue;
        put_building(g, pos, (unsigned)dir, house_template[dir], house_cells, 6,
                     (uint8_t)g->houses);
        g->houses = (g->houses + 1) & 0xFF;
    }
    g->houses = (g->houses - (g->premises + 1)) & 0xFF;
}

/* ---- Street numbers ------------------------------------------------- */

typedef struct { int pos; unsigned dir; } Follower;

static void follow_step(Follower *f) { f->pos += step_pos[f->dir & 3]; }

/* True while the follower is on the given street; bends turn it. */
static bool on_street(Gen *g, Follower *f, unsigned street, int sense) {
    if ((*owner_at(g, f->pos) & 0x7Fu) != street) return false;
    unsigned v = type_of(*cell(g, f->pos));
    if (v <= 0x0C) return false;
    if (v == 0x1C) return true;
    if (v > 0x11) return false;
    if (v == 0x0E) f->dir = (f->dir - (unsigned)sense) & 3;
    else if (v == 0x0F) f->dir = (f->dir + (unsigned)sense) & 3;
    return true;
}

static void follow_to_start(Gen *g, Follower *f, unsigned street) {
    f->dir ^= 2;
    int last = f->pos;
    while (on_street(g, f, street, 1)) {
        last = f->pos;
        follow_step(f);
    }
    f->pos = last;
}

typedef struct { uint16_t high, last; } Numbering;

static int address_count(const Gen *g) { return (int)((g->houses + g->premises) & 0xFF); }

/* One side of the street gets odd numbers and the other even ones. */
static void number_buildings_at(Gen *g, const Follower *f, Numbering *n) {
    for (int id = 1; id <= address_count(g); id++) {
        if (address_pos(g, id - 1) != f->pos) continue;
        uint8_t house = (unsigned)id > g->premises ? 0xFF : 0;
        unsigned side = 0;
        for (unsigned s = 1; s <= 2; s++) {
            Follower look = { f->pos, s == 1 ? f->dir - 1 : f->dir + 1 };
            follow_step(&look);
            if (*owner_at(g, look.pos) != (uint8_t)id) continue;
            uint8_t gate = type_of(*cell(g, look.pos)) == 0x1E ? 0xFF : 0;
            if (gate == house) side = s;
        }
        uint16_t number = house;
        if (side == 1) number = (uint16_t)((n->high + 1) | 1);
        else if (side == 2) number = (uint16_t)((n->high & 0xFFFE) + 2);
        address(g, id - 1)[2] = (uint8_t)number;
        if ((int16_t)number >= (int16_t)n->last) n->last = number;
    }
    n->high = n->last;
}

static void number_streets(Gen *g) {
    for (int i = 0; i < address_count(g); i++) {
        if (address(g, i)[2] != 0xFF) continue;
        Follower f = { address_pos(g, i), 0 };
        unsigned street = *owner_at(g, f.pos) & 0x7Fu;
        f.dir = dir_of(*cell(g, f.pos));
        follow_to_start(g, &f, street);
        f.dir ^= 2;
        Numbering n = { 0, 0 };
        for (;;) {
            if (*owner_at(g, f.pos) & 0x80) number_buildings_at(g, &f, &n);
            if (!on_street(g, &f, street, -1)) break;
            follow_step(&f);
        }
    }
}

/* ---- Buildings named by the plot ------------------------------------ */

static unsigned street_index(Gen *g, int id) {
    unsigned owner = *owner_at(g, address_pos(g, id)) & 0x7Fu;
    return (owner - g->street) & 0xFF;
}
static uint8_t *street_name(Gen *g, unsigned index) { return cell(g, STREETS + (int)index); }

static uint8_t *next_record(Gen *g, int which, uint8_t *rec) {
    size_t at = (size_t)(rec - g->list[which]) + 8;
    if (!(rec[3] & 0x80)) at += (rec[3] & 3u) * 8u;
    return at + 8 <= g->list_bytes[which] ? g->list[which] + at : NULL;
}

static bool can_be_meeting_place(Gen *g, const uint8_t *rec) {
    if (rec[3] & 0xA0) return false;
    size_t room = (size_t)(rec - g->list[g->in_second_list]) + 8;
    /* The original advances by 10 here although a room is 8 bytes. */
    for (int links = rec[3] & 3; links > 0; links--, room += 10) {
        if (room + 2 > g->list_bytes[g->in_second_list]) break;
        const uint8_t *w = g->list[g->in_second_list] + room;
        if ((w[0] & 0x80) && (w[1] & 3) == 1) return false;
    }
    return true;
}

static void consider_visitor(Gen *g, const uint8_t *rec, int id) {
    if (!g->record_left) return;
    int which = -1;
    if (g->visitor_wait[0]-- == 0) which = 0;
    else if (g->in_second_list && g->visitor_wait[1]-- == 0) which = 1;
    if (which < 0) return;
    g->visitor_wait[which] = 0xFF;
    if (!can_be_meeting_place(g, rec)) return;
    address(g, id)[3] |= 0x20;
    g->visitor[which].present = true;
    g->visitor[which].record = (uint8_t)(g->record_index | (g->in_second_list ? 0x80u : 0u));
    g->visitor[which].pos = (uint16_t)address_pos(g, id);
}

static unsigned wanted_number(const Gen *g, const uint8_t *rec) {
    uint16_t v = (uint16_t)(((g->mission << 8) | rec[1]) ^ 0x1234);
    uint8_t lo = (uint8_t)v;
    lo = (uint8_t)((lo >> 3) | (lo << 5));
    return (((unsigned)(v & 0xFF00) | lo) % 14u) + 1u;
}

static void claim_address(Gen *g, uint8_t *rec, int id, unsigned street) {
    uint8_t *a = address(g, id);
    a[2] |= 0x80;
    a[3] = rec[2] & 15;
    consider_visitor(g, rec, id);
    *street_name(g, street & 0x7F) = rec[1];
    rec[4] = (uint8_t)(id + 1);
    rec[2] |= 0x40;
}

/* Renumber a street so that a building gets the number the plot gave it. */
static void shift_street_numbers(Gen *g, uint8_t *rec, int id, uint8_t by) {
    unsigned street = street_index(g, id);
    for (int i = 0; i < address_count(g); i++)
        if (street_index(g, i) == street) address(g, i)[2] += by;
    claim_address(g, rec, id, street);
}

static void choose_address(Gen *g, uint8_t *rec, bool houses) {
    int id = houses ? (int)g->premises : 0;
    int end = id + (int)(houses ? g->houses : g->premises);
    unsigned wanted = wanted_number(g, rec);
    int nearest = 0x80, nearest_id = -1;
    for (; id < end; id++) {
        const uint8_t *a = address(g, id);
        if (a[2] & 0x80) continue;
        int diff = (int8_t)(uint8_t)(wanted - a[2]);
        if (diff < 0 || diff > nearest) continue;
        unsigned street = street_index(g, id);
        if (*street_name(g, street) != 0xFF) continue;
        if (diff == 0) {
            claim_address(g, rec, id, street);
            return;
        }
        nearest = diff;
        nearest_id = id;
    }
    if (nearest > 0x11) {
        rec[2] |= 0x80;
        return;
    }
    rec[2] |= 0x10;
    shift_street_numbers(g, rec, nearest_id, (uint8_t)nearest);
}

static void place_record(Gen *g, uint8_t *rec) {
    if (rec[2] & 0x40) { /* placed on an earlier visit */
        int id = (int)rec[4] - 1;
        uint8_t *a = address(g, id);
        a[2] |= 0x80;
        a[3] = rec[2] & 15;
        if (!(rec[2] & 0x10)) consider_visitor(g, rec, id);
        *street_name(g, street_index(g, id)) = rec[1];
        if (rec[2] & 0x10)
            shift_street_numbers(g, rec, id, (wanted_number(g, rec) - a[2]) & 0x3F);
        return;
    }
    bool houses = (rec[2] & 15) == 7;
    choose_address(g, rec, houses);
    if (!(rec[2] & 0x80)) return;
    rec[2] &= 0x7F;
    choose_address(g, rec, !houses);
}

/* Records that no street number fits get any free address. */
static void place_leftover(Gen *g, uint8_t *rec) {
    bool houses = (rec[2] & 15) == 7;
    for (int round = 0; round < 2; round++, houses = !houses) {
        int first = houses ? (int)g->premises : 0;
        int end = first + (int)(houses ? g->houses : g->premises);
        for (int id = first; id < end; id++) {
            uint8_t *a = address(g, id);
            if (a[2] & 0x80) continue;
            rec[4] = (uint8_t)(id + 1);
            a[2] |= 0x80;
            a[3] = rec[2] & 15;
            consider_visitor(g, rec, id);
            return;
        }
    }
}

static void place_plot_buildings(Gen *g) {
    for (unsigned i = 0; i < 51; i++) *street_name(g, i) = 0xFF;
    g->visitor_wait[0] = (g->rng >> 8) & 0x1F;
    g->visitor_wait[1] = g->rng & 0x1F;
    for (int pass = 0; pass < 2; pass++)
        for (int which = 0; which < 2; which++) {
            g->in_second_list = which != 0;
            g->record_index = 0;
            uint8_t *rec = g->list[which];
            for (unsigned left = g->list_count[which]; left && rec; left--) {
                g->record_left = left - 1;
                if ((rec[0] & 15u) == g->city) {
                    if (pass == 0) place_record(g, rec);
                    else if (rec[2] & 0x80) place_leftover(g, rec);
                }
                g->record_index++;
                rec = next_record(g, which, rec);
            }
        }
}

static void give_trade(Gen *g, uint8_t trade) {
    for (int id = 0; id < 115; id++) {
        uint8_t *a = address(g, id);
        if ((a[2] | a[3]) & 0x80) continue;
        a[3] = trade | 0x80;
        return;
    }
}

/* Give every city the services a player needs, then the other premises a
 * trade of their own. */
static void assign_trades(Gen *g) {
    unsigned have[8] = { 0 };
    for (int which = 0; which < 2; which++) {
        uint8_t *rec = g->list[which];
        for (unsigned left = g->list_count[which]; left && rec; left--) {
            if ((rec[0] & 15u) == g->city) {
                unsigned type = rec[2] & 15;
                if (type & 8) type = (type & 1) ? 2 : 1;
                have[type & 7]++;
            }
            rec = next_record(g, which, rec);
        }
    }
    if (!have[0]) give_trade(g, 0);
    if (!have[1]) give_trade(g, 8);
    if (!have[2]) give_trade(g, 9);
    for (int id = 0; id < (int)g->premises; id++) {
        uint8_t *a = address(g, id);
        if ((a[2] | a[3]) & 0x80) continue;
        a[3] = (uint8_t)(((roll(g) >> 8) & 3) + 3);
    }
    /* Only as many entries as there are houses lose their work flags. */
    for (int id = 0; id < (int)g->houses; id++) {
        uint8_t *a = address(g, id);
        a[0] &= 0x0F;
        a[2] &= 0xBF;
        a[3] &= 0x2F;
    }
}

/* ---- Street furniture and railings ---------------------------------- */

enum { NOT_ROAD = 1, NOT_PAVEMENT = 2, NOT_WALL = 4, ONLY_FIND = 8 };

static int random_road_cell(Gen *g) {
    for (;;) {
        int pos = walker_random(g).pos;
        if (type_of(*cell(g, pos)) == 0x0D) return pos;
    }
}

/* Put an object on a free cell beside a street or wall; returns the cell. */
static int scatter(Gen *g, uint8_t type, unsigned flags) {
    for (;;) {
        Walker w = walker_random(g);
        for (unsigned t = 0; t < 4; t++) {
            Walker at = w;
            at.dir = (w.dir + t) & 3;
            unsigned side = at.dir;
            for (; walker_inside(&at); walker_step(&at)) {
                unsigned v = type_of(*cell(g, at.pos));
                uint8_t ground = 0;
                if (v == 1 || v == 2) {
                    if (flags & NOT_PAVEMENT) continue;
                } else if (v == 0x0D) {
                    if (flags & NOT_ROAD) continue;
                } else if (v == 0x14) {
                    if (flags & NOT_WALL) continue;
                    ground = *ground_at(g, at.pos);
                } else {
                    continue;
                }
                for (unsigned s = 1; s <= 2; s++) {
                    side = (side + s) & 3;
                    int spot = at.pos + step_pos[side];
                    if (*cell(g, spot)) continue;
                    if (!(flags & ONLY_FIND)) {
                        *cell(g, spot) = (uint8_t)(type | ((side + 1) << 6));
                        *ground_at(g, spot) = ground;
                    }
                    return spot;
                }
            }
        }
    }
}

typedef struct { int pos; uint8_t dir, type; } Rail; /* dir is times four */

enum { RAIL_A = 0x29, RAIL_B = 0x26, RAIL_C = 0x27, RAIL_ROAD = 0x28 };

static void retype(Gen *g, int pos, uint8_t add) {
    uint8_t *c = cell(g, pos);
    *c = (uint8_t)((*c & 0xC0) + add);
}

static void note_gate(Gen *g, int gate, int beside) {
    CityGridState *o = g->out;
    if (o->gate_count >= CITYGRID_MAX_GATES) return;
    o->gates[o->gate_count].pos = (uint16_t)gate;
    o->gates[o->gate_count].owner = *owner_at(g, beside);
    o->gate_count++;
}

enum { RAIL_BLOCKED, RAIL_GOES_ON, RAIL_DONE };

typedef struct {
    Rail now, before, older;
    uint8_t kind;
    unsigned turn;
} Railing;

static void rail_advance(Railing *r, int pos, unsigned dir, uint8_t type) {
    r->older = r->before;
    r->before = r->now;
    r->now = (Rail){ pos, (uint8_t)dir, type };
}

/* Try to put the next piece of a railing on a cell. */
static int rail_try(Gen *g, Railing *r, int at, unsigned dir) {
    uint8_t raw = *cell(g, at);
    unsigned v = type_of(raw);
    bool straight = dir == r->now.dir;
    bool have_before = r->before.pos < 0x8000;

    if (!raw) {
        if (r->kind != RAIL_A && !(roll(g) & 0x2A8) && straight &&
            r->kind == r->now.type && r->kind == r->before.type) {
            retype(g, r->now.pos, r->kind == RAIL_B ? 0xA4 : 0xA5);
            r->kind = r->kind == RAIL_B ? RAIL_A : RAIL_B;
        }
        *cell(g, at) = (uint8_t)(r->kind + (dir << 4));
        rail_advance(r, at, dir, r->kind);
        return RAIL_GOES_ON;
    }
    if (v > 0x23) {
        if (v != RAIL_A && v != RAIL_B && v != RAIL_C) return RAIL_BLOCKED;
        if (v != RAIL_A && type_of(*snap_at(g, at)) != v) return RAIL_BLOCKED;
        if (v == r->now.type) return RAIL_DONE;
        if (!straight || r->now.type != r->before.type) return RAIL_BLOCKED;
        static const uint8_t joins[4][3] = {
            { RAIL_A, RAIL_B, 0x24 }, { RAIL_B, RAIL_A, 0xA4 },
            { RAIL_B, RAIL_C, 0x25 }, { RAIL_C, RAIL_B, 0xA5 },
        };
        for (int j = 0; j < 4; j++)
            if (joins[j][0] == r->now.type && joins[j][1] == v) {
                retype(g, r->now.pos, joins[j][2]);
                return RAIL_DONE;
            }
        return RAIL_BLOCKED;
    }
    if (v == 1 || v == 2 || v == 0x0D) {
        bool cross = r->now.type == RAIL_C || r->now.type == RAIL_ROAD;
        if (!cross && straight && have_before && r->now.type == r->before.type) {
            if (r->now.type != RAIL_A) {
                cross = true;
            } else if (r->older.type == RAIL_A && r->before.dir == dir) {
                retype(g, r->before.pos, 0x24);
                r->before.type = 0x24;
                cross = true;
            }
            if (cross) {
                retype(g, r->now.pos, 0x25);
                r->now.type = 0x25;
                r->kind = RAIL_C;
            }
        }
        if (cross) {
            uint8_t over = v == 1 ? 0x2A : v == 2 ? 0x2B : 0x2C;
            /* The original keeps the turn in the same register. */
            r->turn = over;
            *cell(g, at) = (raw & 0xC0) | over;
            rail_advance(r, at, dir, RAIL_ROAD);
            return RAIL_GOES_ON;
        }
        if (r->now.type == RAIL_A) {
            if (r->before.type != RAIL_A || !straight) return RAIL_BLOCKED;
            *cell(g, r->now.pos) = (uint8_t)(0x24 + (dir << 4));
            return RAIL_DONE;
        }
        if (r->now.type != RAIL_B || !have_before) return RAIL_BLOCKED;
        if (v == 0x0D) note_gate(g, r->now.pos, at);
        return RAIL_DONE;
    }
    if (v == 0x20) {
        if (!(g->rng & 0x2000) || (*ground_at(g, at) & 1)) return RAIL_BLOCKED;
        if (r->now.type != RAIL_B || r->before.type != RAIL_B || !straight)
            return RAIL_BLOCKED;
        *cell(g, r->now.pos) = (uint8_t)(0x25 + (dir << 4));
        return RAIL_DONE;
    }
    return RAIL_BLOCKED;
}

/* Run a railing from a free cell until it meets something it can end at. */
static bool run_railing(Gen *g, int pos) {
    int x = pos & 63, y = (pos >> 6) & 63;
    unsigned hi = g->rng >> 8;
    unsigned dir = ((hi >> 4) | (hi << 4)) & 0xFF;
    Railing r = {
        .kind = (g->rng & 0x8000) ? RAIL_B : RAIL_A,
        .turn = (g->rng & 0x80) ? 12 : 4,
        .before = { 0xFFFF, 0xFF, 0xFF },
        .older = { 0xFFFF, 0xFF, 0xFF },
    };
    r.now = (Rail){ pos, (uint8_t)dir, r.kind };
    *cell(g, pos) = r.kind;
    for (bool first = true;; first = false) {
        if (!first && !(g->rng & 0x2208)) {
            roll(g);
            dir += r.turn;
        }
        int result = RAIL_BLOCKED;
        for (int t = 0; t < 4; t++) {
            dir &= 12;
            unsigned d = dir >> 2;
            int nx = x + step_x[d], ny = y + step_y[d];
            if ((dir ^ 8) != r.now.dir && nx > 2 && nx <= 0x3C && ny > 2 && ny <= 0x3C)
                result = rail_try(g, &r, pos + step_pos[d], dir);
            if (result == RAIL_DONE) return true;
            if (result == RAIL_GOES_ON) {
                x = nx;
                y = ny;
                pos += step_pos[d];
                break;
            }
            dir += r.turn;
        }
        if (result == RAIL_BLOCKED) return false;
    }
}

static void lay_railings(Gen *g) {
    take_snapshot(g);
    int tries = 0xFF, wanted = 51;
    for (;;) {
        int pos = scatter(g, 0, NOT_WALL | ONLY_FIND);
        uint16_t saved = g->rng;
        bool ok = run_railing(g, pos);
        g->rng = saved;
        if (ok) take_snapshot(g);
        else use_snapshot(g);
        if (--tries < 0) break;
        if (ok && --wanted == 0) break;
    }
}

/* Give one house a back door that can be reached. */
static void open_back_door(Gen *g) {
    for (;;) {
        Walker w = walker_random(g);
        bool found = false;
        for (unsigned t = 0; t < 4 && !found; t++) {
            Walker at = w;
            at.dir = (w.dir + t) & 3;
            for (; walker_inside(&at); walker_step(&at))
                if (type_of(*cell(g, at.pos)) == 0x1F) {
                    found = true;
                    w = at;
                    break;
                }
        }
        if (!found) continue;
        int door = w.pos;
        w.dir = dir_of(*cell(g, door));
        for (int t = 0; t < 4; t++) {
            walker_step(&w);
            Walker last = w;
            for (; walker_inside(&w); walker_step(&w)) {
                unsigned v = type_of(*cell(g, w.pos));
                if (v == 0x24 || v == 0x21 || v == 0x29 || v == 0x0D || v == 1) {
                    *cell(g, door) = (*cell(g, door) & 0xC0) | 0x2E;
                    address(g, (int)*owner_at(g, door) - 1)[3] |= 0x10;
                    return;
                }
                if ((v >= 0x12 && v <= 0x15) || (v >= 0x1D && v <= 0x20)) break;
                last = w;
            }
            w = last;
            w.dir = (w.dir + 1) & 3;
        }
    }
}

/* ---- People --------------------------------------------------------- */

/* Flags: 1, 2, 4 and 8 keep a person off railings of either kind, streets
 * and open ground. 0x10, 0x20 and 0x40 choose the height they stand at. */
typedef struct { uint8_t type, flags; } Role;
static const Role roles[] = {
    { 0xAE, 0x4B }, { 0xB5, 0x98 }, { 0xBB, 0x98 }, { 0xBA, 0x98 }, { 0xB6, 0x20 },
    { 0xB7, 0x20 }, { 0xAE, 0x4B }, { 0xD7, 0x4B }, { 0xD8, 0x4B }, { 0xD9, 0x4B },
    { 0xB3, 0xCB }, { 0xA6, 0x98 },
};

static Role role_of(uint8_t type) {
    for (size_t i = 0; i < sizeof(roles) / sizeof(roles[0]); i++)
        if (roles[i].type == type) return roles[i];
    return roles[0];
}

static CityGridPerson *add_person(Gen *g, int pos, uint8_t type) {
    CityGridState *o = g->out;
    if (o->person_count >= CITYGRID_MAX_PEOPLE) return NULL;
    CityGridPerson *p = &o->people[o->person_count++];
    memset(p, 0, sizeof(*p));
    p->pos = (uint16_t)pos;
    p->type = type;
    return p;
}

static bool beside_door(Gen *g, int pos) {
    for (int d = 0; d < 4; d++) {
        unsigned v = type_of(*cell(g, pos + step_pos[d]));
        if (v == 0x13 || v == 0x1E) return true;
    }
    return false;
}

static void spawn_person(Gen *g, uint8_t type, uint8_t kind, uint8_t data) {
    Role role = role_of(type);
    for (;;) {
        Walker w = walker_random(g);
        for (unsigned t = 0; t < 4; t++) {
            Walker at = w;
            at.dir = (w.dir + t) & 3;
            for (; walker_inside(&at); walker_step(&at)) {
                unsigned v = type_of(*cell(g, at.pos)), avoid;
                if (v == 0) avoid = 8;
                else if (v == RAIL_A) avoid = 1;
                else if (v == RAIL_B) avoid = 2;
                else if (v == 0x0D) avoid = 4;
                else continue;
                if ((role.flags & avoid) || beside_door(g, at.pos)) continue;
                int pos = at.pos;
                if (!(role.flags & 0x10)) {
                    if (role.flags & 0x20) pos += 0x2000;
                    else if (role.flags & 0x40) pos += 0x1000;
                    else return;
                }
                CityGridPerson *p = add_person(g, pos, role.type);
                if (p) {
                    p->kind = kind;
                    p->data = data;
                }
                return;
            }
        }
    }
}

static void spawn_any_of(Gen *g, int count, const uint8_t *types, unsigned n) {
    for (int i = 0; i < count; i++)
        spawn_person(g, types[(n * (unsigned)roll(g)) >> 16], 0, 0);
}

/* Patrols: the row whose limit the threat roll reaches decides the type. */
typedef struct { uint8_t from, type, data, odd_type, odd_data; } PatrolRow;
static const PatrolRow gang_rows[] = {
    { 0x50, 0xB3, 0xC0, 0xB3, 0xC0 }, { 0x28, 0xB3, 0xE0, 0xB3, 0xE0 },
    { 0x14, 0xA6, 0xC0, 0xA6, 0xC0 }, { 0x0A, 0xA6, 0xE0, 0xA6, 0xE0 },
    { 0x05, 0xB3, 0x80, 0xB3, 0x80 }, { 0x00, 0xA6, 0x80, 0xA6, 0x80 },
};
static const PatrolRow police_rows[] = {
    { 0x1E, 0xB5, 0x40, 0xBA, 0x40 }, { 0x05, 0xB5, 0x70, 0xB5, 0x70 },
    { 0x00, 0xB5, 0x30, 0xBA, 0x50 },
};

typedef struct { uint8_t type, data; } Patrol;

static int roll_patrols(Gen *g, Patrol *out, int used, int count, unsigned threat,
                        const PatrolRow *rows, bool first_is_guard) {
    for (int i = 0; i < count; i++) {
        Patrol p = { 0xBA, 0x50 };
        if (!(first_is_guard && i == 0)) {
            unsigned level = ((unsigned)roll(g) * threat >> 16) & 0xFF;
            const PatrolRow *row = rows;
            while (level < row->from) row++;
            if (g->rng & 0x80) p = (Patrol){ row->odd_type, row->odd_data };
            else p = (Patrol){ row->type, row->data };
        }
        if (used < 16) out[used++] = p;
    }
    return used;
}

static void add_visitors(Gen *g) {
    for (uint8_t i = 0; i < 2; i++) {
        g->out->visitors[i] = g->visitor[i];
        if (!g->visitor[i].present) continue;
        CityGridPerson *p = add_person(g, g->visitor[i].pos, 0xBB);
        if (!p) continue;
        p->kind = 0xA0 | i;
        p->data = 0x98;
    }
}

static void people_city(Gen *g, const CityGridInput *in) {
    static const uint8_t walkers[4] = { 0xAE, 0xD7, 0xD8, 0xD9 };
    static const uint8_t fliers[2] = { 0xB7, 0xB6 };
    uint16_t saved = g->rng;
    g->rng = (uint16_t)((in->people_seed << 8) | (g->rng & 0xFF));
    spawn_any_of(g, walkers_per_city[g->city], walkers, 4);
    spawn_any_of(g, fliers_per_city[g->city], fliers, 2);
    g->rng = saved;

    if (in->revisit) {
        for (uint8_t i = 0; i < CITYGRID_MAX_SAVED_PATROLS; i++) {
            const CityGridSavedPatrol *s = &in->saved[i];
            if (!s->present) continue;
            CityGridPerson *p = add_person(g, s->pos, s->type);
            if (!p) return;
            p->slot = s->state;
            p->kind = (uint8_t)(0xC0 | ((s->state & 0x80) ? 0 : 0x20) | i);
            p->data = s->state & 0xF0;
        }
        return;
    }
    add_visitors(g);

    int balance = (int)in->police_heat - (int)in->gang_heat;
    int over = balance < 0 ? -balance : balance;
    int shift = over < 20 ? 0 : over < 50 ? 1 : 2;
    if (balance < 0) shift = -shift;
    int gangs = gang_base[g->city] - shift, police = patrol_base[g->city] + shift;
    unsigned size = g->mission >> 1;
    if (size > 0x1F) size = 0x1F;
    Patrol patrols[16];
    int used = roll_patrols(g, patrols, 0, police, in->police_heat, police_rows, true);
    used = roll_patrols(g, patrols, used, gangs, size + in->gang_heat, gang_rows, false);
    for (int i = 0; i < used; i++) spawn_person(g, patrols[i].type, 0x80, patrols[i].data);
}

/* ---- Result --------------------------------------------------------- */

static void find_start(Gen *g, int *start) {
    if (*start != 0) return; /* keep a given place; -1 means none wanted */
    for (int tries = 0; tries < 30; tries++) {
        Follower f = { random_road_cell(g), 0 };
        f.dir = dir_of(*cell(g, f.pos));
        follow_to_start(g, &f, *owner_at(g, f.pos) & 0x7Fu);
        if (type_of(*cell(g, f.pos)) != 0x0D) continue;
        *start = f.pos;
        return;
    }
}

static void finalize_cells(Gen *g, int start) {
    for (int i = 0; i < CITYGRID_CELLS; i++) {
        uint8_t raw = *cell(g, i), ground = *ground_at(g, i);
        unsigned t = type_of(raw), kind, detail, dir = raw & 0xC0u;
        unsigned fl = (ground & 15u) << 2;
        if (t == 0) { kind = CITYGRID_OPEN; detail = dir = 0; }
        else if (raw == 0xFF) {
            kind = CITYGRID_BORDER; detail = dir = 0;
            if (ground) {
                detail = (i == 0x1F || i == 0xFE0 || i == 0x7FF || i == 0x800) ? 0x20 : 0x21;
                dir = ground & 0xC0u;
            }
        }
        else if (t == 0x21) { kind = CITYGRID_LAMP; detail = raw; dir = 0; }
        else if (t == 0x23) { kind = CITYGRID_PHONE; detail = fl; }
        else if (t == 0x22) { kind = CITYGRID_POST_BOX; detail = raw; dir = 0; }
        else if (t <= 0x11) { kind = CITYGRID_ROAD; detail = t - 1; }
        else if (t <= 0x15) { kind = CITYGRID_PREMISES; detail = (t == 0x13) | fl; }
        else if (t <= 0x1B) { kind = CITYGRID_CORNER; detail = ((t - 0x16) & 7) | (ground & 0x38u); }
        else if (t == 0x2F) { kind = CITYGRID_CORNER; detail = 6 | (ground & 0x38u); }
        else if (t == 0x1C) { kind = CITYGRID_ARCH; detail = 0; }
        else if (t <= 0x20) { kind = CITYGRID_HOUSE; detail = (t == 0x1E) | fl; }
        else if (t == 0x29) { kind = CITYGRID_RAIL_A; detail = raw; dir = 0; }
        else if (t == 0x26) { kind = CITYGRID_RAIL_B; detail = raw; dir = 0; }
        else if (t == 0x27) { kind = CITYGRID_RAIL_C; detail = raw; dir = 0; }
        else if (t == 0x24) { kind = CITYGRID_RAIL_AB; detail = raw; dir = 0; }
        else if (t == 0x25) { kind = CITYGRID_RAIL_BC; detail = raw; dir = 0; }
        else if (t == 0x2A) { kind = CITYGRID_BRIDGE; detail = 0; }
        else if (t == 0x2B) { kind = CITYGRID_BRIDGE; detail = 1; }
        else if (t == 0x2C) { kind = CITYGRID_BRIDGE; detail = 12; }
        else if (t == 0x2E) { kind = CITYGRID_HOUSE; detail = 2 | fl; }
        else { kind = 0; detail = dir = 0; }
        uint8_t packed = (uint8_t)(detail | dir);
        *cell(g, i) = (uint8_t)kind;
        *ground_at(g, i) = (uint8_t)((packed << 2) | (packed >> 6));
    }
    if (start != -1) *cell(g, start) = CITYGRID_START;
}

static void load_plot(Gen *g, const CityGridInput *in) {
    for (int i = 0; i < 2; i++) {
        g->list[i] = in->plot[i].records;
        g->list_count[i] = in->plot[i].records ? in->plot[i].count : 0;
        g->list_bytes[i] = in->plot[i].bytes;
        if (g->list_bytes[i] < 8) g->list_count[i] = 0;
    }
}

void citygrid_input_init(CityGridInput *in, uint16_t mission, uint16_t city) {
    if (!in) return;
    memset(in, 0, sizeof(*in));
    in->mission = mission;
    in->city = city;
}

bool citygrid_generate(CityGridState *out, const CityGridInput *in) {
    if (!out || !in || in->city >= CITYGRID_CITIES) return false;
    memset(out, 0, sizeof(*out));
    static Gen gen; /* too large for small thread stacks */
    Gen *g = &gen;
    memset(g, 0, sizeof(*g));
    g->out = out;
    g->mission = in->mission;
    g->city = in->city;
    g->rng = (uint16_t)((in->mission << 4) + in->city);
    load_plot(g, in);

    find_exits(g);
    lay_main_streets(g);
    connect_main_streets(g);
    draw_main_streets(g);
    draw_border(g);
    lay_side_streets(g);
    place_premises(g);
    place_houses(g);
    number_streets(g);
    place_plot_buildings(g);
    assign_trades(g);
    for (int i = 0; i < 4; i++) scatter(g, 0x22, NOT_WALL);
    for (int i = 0; i < 10; i++) scatter(g, 0x21, NOT_PAVEMENT | NOT_WALL);
    scatter(g, 0x23, NOT_ROAD | NOT_PAVEMENT);
    lay_railings(g);
    for (int i = 0; i < 5; i++) open_back_door(g);

    int start = in->start;
    uint16_t saved = g->rng;
    find_start(g, &start);
    g->rng = saved;
    people_city(g, in);
    finalize_cells(g, start);

    memcpy(out->cells, g->mem + GUARD, CITYGRID_CELLS);
    memcpy(out->details, g->mem + GUARD + CITYGRID_CELLS, CITYGRID_CELLS);
    memcpy(out->owners, g->mem + GUARD + CITYGRID_CELLS * 2, CITYGRID_CELLS);
    out->mission = in->mission;
    out->city = in->city;
    out->start = (int16_t)start;
    out->main_streets = (uint8_t)g->street;
    out->side_streets = (uint8_t)g->side_street;
    out->premises = (uint8_t)g->premises;
    out->houses = (uint8_t)g->houses;
    for (int i = 0; i < address_count(g) && i < CITYGRID_MAX_ADDRESSES; i++) {
        const uint8_t *a = address(g, i);
        out->addresses[i].pos = (uint16_t)address_pos(g, i);
        out->addresses[i].number = a[2];
        out->addresses[i].trade = a[3];
    }
    for (unsigned i = 0; i < CITYGRID_MAX_STREETS; i++)
        out->street_names[i] = *street_name(g, i);
    return true;
}
