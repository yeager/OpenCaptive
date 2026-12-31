#include "captive_view_window.h"

#include <assert.h>
#include <string.h>

static void set_cell(DungeonLevel *level, int x, int y, CellType type) {
    level->cells[y][x].type = type;
}

static void fill_level(DungeonLevel *level, CellType type) {
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x)
            level->cells[y][x].type = type;
}

/* Coordinates in Captive's published renderer convention: forward is north,
 * lateral is east.  Keeping the test expressed in canonical cell positions
 * makes the visibility rules independent of host screen coordinates. */
static void set_visible_cell(DungeonLevel *level, int party_x, int party_y,
                             int cell, CellType type) {
    const CaptiveViewCellPosition p = captive_visible_cell_positions[cell - 1];
    set_cell(level, party_x + p.lateral, party_y - p.forward, type);
}

int main(void) {
    GameState state;
    memset(&state, 0, sizeof(state));
    state.num_levels = 1;
    state.party_x = 10;
    state.party_y = 10;
    fill_level(&state.levels[0], CELL_WALL);

    set_cell(&state.levels[0], 10, 8, CELL_GENERATOR);
    set_cell(&state.levels[0], 12, 10, CELL_SHOP);
    set_cell(&state.levels[0], 10, 12, CELL_TERMINAL);
    set_cell(&state.levels[0], 8, 10, CELL_DOOR);

    CaptiveViewWindow window;
    state.party_dir = DIR_NORTH;
    captive_view_window_build(&state, &window);
    assert(window.cells[2][2].type == CELL_GENERATOR);
    assert(window.cells[4][4].type == CELL_SHOP);
    assert(window.visible[11].type == CELL_GENERATOR); /* two forward */
    assert(window.visible[17].type == CELL_WALL);      /* current cell */

    state.party_dir = DIR_EAST;
    captive_view_window_build(&state, &window);
    assert(window.cells[2][2].type == CELL_SHOP);
    assert(window.cells[4][4].type == CELL_TERMINAL);
    assert(window.visible[11].type == CELL_SHOP);

    /* Every visible cell comes from the same forward-facing 5x5 sample,
     * including the far rows and the lateral cells at the party. */
    static const int fx[] = {0, 1, 0, -1}, fy[] = {-1, 0, 1, 0};
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x)
            state.levels[0].cells[y][x].captive_code = (uint8_t)(x + 17 * y);
    for (int dir = 0; dir < 4; ++dir) {
        state.party_dir = (Direction)dir;
        captive_view_window_build(&state, &window);
        for (int row = 0; row < 5; ++row)
            for (int col = 0; col < 5; ++col) {
                int f = 4 - row, l = col - 2;
                int x = 10 + f * fx[dir] + l * fx[(dir + 1) & 3];
                int y = 10 + f * fy[dir] + l * fy[(dir + 1) & 3];
                assert(window.cells[row][col].captive_code ==
                       state.levels[0].cells[y][x].captive_code);
            }
        for (int i = 0; i < CAPTIVE_VISIBLE_CELL_COUNT; ++i) {
            CaptiveViewCellPosition p = captive_visible_cell_positions[i];
            assert(memcmp(&window.visible[i], &window.cells[4 - p.forward][2 + p.lateral],
                          sizeof(MapCell)) == 0);
        }
    }
    state.party_dir = DIR_EAST;

    /* A return-frame camera must not relocate the actual party. */
    CaptiveViewWindow projected, expected;
    captive_view_window_build_at(&state, 12, 11, &projected);
    assert(state.party_x == 10 && state.party_y == 10);
    state.party_x = 12;
    state.party_y = 11;
    captive_view_window_build(&state, &expected);
    assert(memcmp(&projected, &expected, sizeof(expected)) == 0);
    state.party_x = 10;
    state.party_y = 10;

    /* A displaced return preview changes the view without moving the party. */
    int camera_x, camera_y;
    state.party_dir = DIR_NORTH;
    state.captive_runtime_active = true;
    state.captive_runtime.camera_preview = true;
    state.captive_runtime.camera_preview_direction = DIR_NORTH;
    state.captive_runtime.return_clock.phase = 4u;
    state.captive_runtime.return_position = (12u << 8u) | 11u;
    captive_view_display_origin(&state, &camera_x, &camera_y);
    assert(camera_x == 10 && camera_y == 12 && state.party_x == 10);
    state.captive_runtime_active = false;
    captive_view_display_origin(&state, &camera_x, &camera_y);
    assert(camera_x == 10 && camera_y == 10);
    state.captive_runtime_active = true;
    state.num_levels = 2;
    captive_view_display_origin(&state, &camera_x, &camera_y);
    assert(camera_x == 10 && camera_y == 10);
    state.num_levels = 1;
    captive_view_display_origin(&state, &camera_x, &camera_y);

    captive_view_window_build(&state, &window);
    captive_view_window_build_at(&state, camera_x, camera_y, &expected);
    assert(memcmp(&window, &expected, sizeof(window)) == 0);
    captive_view_window_build_at(&state, state.party_x, state.party_y, &projected);
    assert(memcmp(&window, &projected, sizeof(window)) != 0);
    state.captive_runtime.return_position = (10u << 8u) | 11u;
    captive_view_display_origin(&state, &camera_x, &camera_y);
    assert(camera_x == 10 && camera_y == 10);
    state.captive_runtime.return_position = (12u << 8u) | 11u;
    state.party_dir = DIR_EAST;
    captive_view_display_origin(&state, &camera_x, &camera_y);
    assert(camera_x == 10 && camera_y == 10);
    state.captive_runtime.camera_preview = false;

    state.party_x = 0;
    state.party_y = 0;
    state.party_dir = DIR_NORTH;
    captive_view_window_build(&state, &window);
    assert(window.cells[0][0].type == CELL_WALL);

    /* A wall in canonical cell 9 clears cells 4, 5 and 10. */
    memset(&state, 0, sizeof(state));
    state.num_levels = 1;
    state.party_x = 10;
    state.party_y = 10;
    state.party_dir = DIR_NORTH;
    fill_level(&state.levels[0], CELL_FLOOR);
    set_cell(&state.levels[0], 11, 7, CELL_WALL); /* cell 9: three forward, right one */
    captive_view_window_build(&state, &window);
    assert(window.hidden[3] && window.hidden[4] && window.hidden[9]);
    assert(!window.hidden[2]);

    /* Cell 15 is the near right-hand wall.  Its cleanup is conditional on
     * nearer/farther walls and is evaluated after cells cleared by prior
     * rules have stopped being walls. */
    fill_level(&state.levels[0], CELL_FLOOR);
    set_visible_cell(&state.levels[0], 10, 10, 15, CELL_WALL);
    set_visible_cell(&state.levels[0], 10, 10, 17, CELL_WALL);
    captive_view_window_build(&state, &window);
    assert(window.hidden[13] && window.hidden[10] && window.hidden[6]);
    assert(window.hidden[5] && window.hidden[0] && window.hidden[1]);
    assert(window.hidden[11] && window.hidden[7] && window.hidden[2]);

    /* A wall that has already been hidden cannot trigger a later cleanup
     * branch.  Wall 9 hides cell 10, so the cell-15 right branch must not
     * treat that copied-and-cleared cell as an occluder. */
    fill_level(&state.levels[0], CELL_FLOOR);
    set_visible_cell(&state.levels[0], 10, 10, 9, CELL_WALL);
    set_visible_cell(&state.levels[0], 10, 10, 10, CELL_WALL);
    set_visible_cell(&state.levels[0], 10, 10, 15, CELL_WALL);
    captive_view_window_build(&state, &window);
    assert(window.hidden[9]);
    assert(!window.hidden[15]); /* cell 16 is not hidden by stale cell 10 */

    /* Closed doors are opaque in combat and movement too; they must hide the
     * same cells as walls in the first-person view. */
    for (CellType opaque_type = CELL_DOOR;
         opaque_type <= CELL_DOOR_LOCKED; opaque_type++) {
        fill_level(&state.levels[0], CELL_FLOOR);
        set_visible_cell(&state.levels[0], 10, 10, 9, opaque_type);
        captive_view_window_build(&state, &window);
        assert(window.hidden[3] && window.hidden[4] && window.hidden[9]);
    }

    /* Each stage of a locked iris occludes the same cells as a closed door.
     * An open iris leaves the view behind it visible. */
    for (CellType type = CELL_IRIS_LOCKED_0; type <= CELL_IRIS_OPEN; type++) {
        fill_level(&state.levels[0], CELL_FLOOR);
        set_visible_cell(&state.levels[0], 10, 10, 9, type);
        captive_view_window_build(&state, &window);
        bool opaque = type != CELL_IRIS_OPEN;
        assert(window.hidden[3] == opaque && window.hidden[4] == opaque &&
               window.hidden[9] == opaque);
    }
    for (int type = CELL_IRIS_INVALID_1; type <= CELL_IRIS_INVALID_14; ++type) {
        fill_level(&state.levels[0], CELL_FLOOR);
        set_visible_cell(&state.levels[0], 10, 10, 9, (CellType)type);
        captive_view_window_build(&state, &window);
        assert(window.hidden[3] && window.hidden[4] && window.hidden[9]);
    }

    memset(&state, 0, sizeof(state));
    state.num_levels = MAX_LEVELS + 1;
    state.current_level = MAX_LEVELS;
    state.party_dir = DIR_NORTH;
    captive_view_window_build(&state, &window);
    assert(window.visible[0].type == CELL_WALL);

    memset(&state, 0, sizeof(state));
    state.num_levels = 1;
    state.current_level = 0;
    state.party_x = MAP_WIDTH;
    state.party_y = 0;
    state.party_dir = DIR_NORTH;
    captive_view_window_build(&state, &window);
    assert(window.visible[0].type == CELL_WALL);
    return 0;
}
