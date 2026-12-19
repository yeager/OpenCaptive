#include "captive_dos_map_load.h"
#include "captive_gm_generator.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Verifies the captured-map -> DungeonLevel converter (the piece that renders a
 * real, savestate-captured Captive dungeon).  The input bytes here are a small
 * hand-built fixture in CAPPO's exact 64x32 layout; per the project rule this
 * synthetic input is allowed solely because its purpose is to exercise the path
 * that renders REAL captured data. */

static void test_wall_predicate(void) {
    assert(!captive_dos_cell_is_wall(0x00));
    assert(!captive_dos_cell_is_wall(0x1A));
    assert(captive_dos_cell_is_wall(0x1B));
    assert(captive_dos_cell_is_wall(0x26)); /* walk stamp */
    assert(captive_dos_cell_is_wall(0x1E)); /* digger stamp */
    assert(captive_dos_cell_is_wall(0x80 | 0x40)); /* marker bit masked off */
    assert(!captive_dos_cell_is_wall(0x80 | 0x00));
    assert(captive_dos_cell_is_wall(0x20));
    assert(!captive_gm_output_cell_is_blocked(0x20));
    assert(captive_gm_output_cell_is_blocked(0x00));
    assert(captive_gm_output_cell_is_blocked(0x80));
    assert(captive_gm_output_cell_is_blocked(0xA0));
    assert(!captive_gm_output_cell_is_blocked(0x1E));
    assert(captive_gm_output_cell_is_blocked(0x10));
    assert(!captive_gm_output_cell_is_blocked(0x28));
    assert(captive_gm_output_cell_is_blocked(0x44)); /* CAPPO iris blocker */
    assert(captive_gm_output_cell_is_blocked(0x4F));
}

static void test_gm_output_conversion(void) {
    uint8_t raw[CAPTIVE_DOS_RAW_MAP_SIZE] = {0};
    raw[0] = 0x20;
    raw[1] = 0xA0;
    raw[2] = 0x28;
    raw[3] = 0x10;
    raw[4] = 0x44;
    raw[5] = 0x93;
    DungeonLevel level;
    captive_gm_output_map_to_level(&level, raw);
    assert(level.cells[0][0].type == CELL_FLOOR);
    assert(level.cells[0][1].type == CELL_FLOOR &&
           level.cells[0][1].captive_code == 0xA0 &&
           level.cells[0][1].flags == 0x80);
    assert(level.cells[0][2].type == CELL_FLOOR);
    assert(level.cells[0][3].type == CELL_DOOR);
    assert(level.cells[0][5].type == CELL_DOOR &&
           level.cells[0][5].captive_code == 0x93 && level.cells[0][5].flags == 0x80);
    assert(level.cells[0][4].type == CELL_WALL);
    assert(level.cells[0][4].captive_code == 0x44);
    assert(level.cells[0][0].captive_code == 0x20);
    assert(level.cells[0][0].gm_source_type == UINT16_MAX);
    assert(level.cells[0][0].gm_selector == UINT16_MAX);
}

static void test_convert(void) {
    uint8_t raw[CAPTIVE_DOS_RAW_MAP_SIZE];
    memset(raw, 0, sizeof(raw));

    /* A little room: border of walls (0x26) around an open interior. */
    for (int x = 0; x < MAP_WIDTH; ++x) {
        raw[0 * MAP_WIDTH + x] = 0x26;               /* top row wall */
        raw[(MAP_HEIGHT - 1) * MAP_WIDTH + x] = 0x26; /* bottom row wall */
    }
    for (int y = 0; y < MAP_HEIGHT; ++y) {
        raw[y * MAP_WIDTH + 0] = 0x26;                /* left col wall */
        raw[y * MAP_WIDTH + (MAP_WIDTH - 1)] = 0x26;  /* right col wall */
    }
    raw[5 * MAP_WIDTH + 10] = 0x80 | 0x26;            /* wall + marker bit */
    raw[6 * MAP_WIDTH + 10] = 0x0A;                   /* open floor (<=0x1a) */

    DungeonLevel level;
    captive_dos_map_to_level(&level, raw);

    /* borders are walls */
    assert(level.cells[0][0].type == CELL_WALL);
    assert(level.cells[0][MAP_WIDTH - 1].type == CELL_WALL);
    assert(level.cells[MAP_HEIGHT - 1][5].type == CELL_WALL);
    /* interior default is floor */
    assert(level.cells[10][20].type == CELL_FLOOR);
    /* marker bit preserved in flags, still a wall */
    assert(level.cells[5][10].type == CELL_WALL);
    assert(level.cells[5][10].flags == 0x80);
    /* low value is floor */
    assert(level.cells[6][10].type == CELL_FLOOR);
}

static void test_null_safe(void) {
    DungeonLevel level;
    captive_dos_map_to_level(&level, NULL); /* must not crash */
    captive_dos_map_to_level(NULL, NULL);   /* must not crash */
    (void)level;
}

static void test_build_level_from_generator(void) {
    /* End-to-end: the native GM.EXE generator feeds the DungeonLevel converter.  The
     * result must retain its blocked/open/door structure and stay deterministic
     * per mission. The recorded GM entrance is classified as walkable even
     * though its raw translated value otherwise looks solid. */
    const uint16_t missions[] = {1u, 2u, 3u};
    for (size_t c = 0; c < sizeof(missions)/sizeof(missions[0]); ++c) {
        DungeonLevel level;
        assert(captive_gm_build_level(&level, missions[c]) == 0);
        int walls = 0, floors = 0, doors = 0;
        for (int y = 0; y < MAP_HEIGHT; ++y)
            for (int x = 0; x < MAP_WIDTH; ++x) {
                if (level.cells[y][x].type == CELL_WALL) ++walls;
                else if (level.cells[y][x].type == CELL_DOOR) ++doors;
                else ++floors;
            }
        assert(walls > 0 && floors > 0); /* a real dungeon, not all-solid */
        assert(doors > 0);
        /* Determinism: a second run must match byte-for-byte. */
        DungeonLevel again;
        assert(captive_gm_build_level(&again, missions[c]) == 0);
        assert(memcmp(&level, &again, sizeof(level)) == 0);
    }

    /* A GM four-word set (ax 0x15, bx=0, cx=dx=1) must use
     * the same full-parameter orchestrator path verified against GM.EXE. */
    CaptiveDosGmParams params = {0x15u, 0u, 1u, 1u};
    DungeonLevel level;
    int entry_x = -1, entry_y = -1;
    assert(captive_gm_build_level_with_params(&level, &params,
                                              &entry_x, &entry_y) == 0);
    assert(entry_x >= 0 && entry_x < MAP_WIDTH && entry_y == 0);
    assert(level.cells[entry_y][entry_x].type == CELL_FLOOR);

    CaptiveGmWork *work = malloc(sizeof(*work));
    assert(work != NULL);
    captive_gm_generate(work, params.ax, params.bx, params.cx, params.dx);
    assert(level.cells[entry_y][entry_x].captive_code ==
           work->b[CAPTIVE_GM_OUTPUT_MAP + entry_x]);

    for (int i = 0; i < CAPTIVE_DOS_RAW_MAP_SIZE; ++i) {
        const MapCell *cell = &level.cells[i / MAP_WIDTH][i % MAP_WIDTH];
        assert(cell->captive_code == work->b[CAPTIVE_GM_OUTPUT_MAP + i]);
        assert(cell->captive_aux == work->b[CAPTIVE_GM_SECOND_MAP + i]);
        assert(cell->gm_source_type == captive_gm_wget(
            work, (uint16_t)(0x1048u + (uint16_t)(i * 2))));
        assert(cell->gm_selector == captive_gm_wget(
            work, (uint16_t)(0x0038u + (uint16_t)(i * 2))));
    }
    free(work);

    /* Point 1 and point 43 were observed at these CAPPO landing checkpoints.
     * The landing marker is separate from the north-boundary walk origin. */
    const CaptiveDosGmParams landings[] = {{0u, 0u, 2u, 0u}, {2u, 42u, 2u, 0u}};
    const int expected_x[] = {23, 25}, expected_y[] = {18, 0};
    for (size_t i = 0; i < 2; ++i) {
        int x = -1, y = -1;
        uint16_t target = UINT16_MAX;
        assert(captive_gm_build_level_with_return_target(
            &level, &landings[i], true, &x, &y, &target) == 0);
        assert(x == expected_x[i] && y == expected_y[i]);
        work = malloc(sizeof(*work));
        assert(work);
        captive_gm_generate(work, landings[i].ax, landings[i].bx,
                            landings[i].cx, landings[i].dx);
        assert(target == captive_gm_wget(work, 0x0020u));
        free(work);
        assert((level.cells[y][x].captive_code & 0x7Fu) == 0x2Eu);
        assert((level.cells[y][x].gm_source_type & 0xFFu) == 0x13u);
    }
}

static void test_landing_iris_records(void) {
    DungeonLevel level;
    CaptiveGmWork *work = malloc(sizeof(*work));
    assert(work);
    unsigned indexed = 0u, indexed_alternate = 0u;
    for (unsigned route = 0; route < 300u; ++route) {
        CaptiveDosGmParams params = {(uint16_t)(route / 150u),
                                     (uint16_t)(route % 150u), 2u, 0u};
        assert(captive_gm_build_level_with_params(&level, &params, NULL, NULL) == 0);
        captive_gm_generate(work, params.ax, params.bx, params.cx, params.dx);
        for (int y = 0; y < MAP_HEIGHT; ++y)
            for (int x = 0; x < MAP_WIDTH; ++x) {
                const MapCell *cell = &level.cells[y][x];
                if ((cell->captive_code & 0x7Fu) == 0x44u &&
                    cell->gm_source_type == 0x0415u && cell->gm_selector == 1u)
                    assert(cell->captive_iris_index != 0u);
            }
        uint16_t table = captive_gm_wget(work, 0x3584u);
        for (unsigned slot = 0; slot < 8u; ++slot) {
            uint16_t pos = captive_gm_wget(work, (uint16_t)(table + slot * 4u));
            uint16_t record = captive_gm_wget(work, (uint16_t)(table + slot * 4u + 2u));
            unsigned x = pos & 255u, y = pos >> 8u;
            unsigned index = ((record >> 12u) & 15u) | ((record & 1u) << 4u);
            if ((!pos && !record) || x >= MAP_WIDTH || y >= MAP_HEIGHT || index >= 24u)
                continue;
            const MapCell *cell = &level.cells[y][x];
            uint8_t code = cell->captive_code & 0x7fu;
            if ((code != 0x44u && code != 0x4cu) ||
                (cell->gm_source_type & 0xffu) != 0x15u ||
                cell->gm_selector != 1u)
                continue;
            assert(cell->type == CELL_IRIS_LOCKED_0);
            assert(cell->captive_iris_index == index + 1u);
            ++indexed;
            if (code == 0x4cu) ++indexed_alternate;
        }
    }
    assert(indexed > 1u && indexed_alternate > 0u);
    free(work);
}

int main(void) {
    test_wall_predicate();
    test_gm_output_conversion();
    test_convert();
    test_null_safe();
    test_build_level_from_generator();
    test_landing_iris_records();
    printf("captive_dos_map_load: all tests passed\n");
    return 0;
}
