#include "liberation_city_nav.h"
#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static CityGridState make_test_grid(void) {
    CityGridState grid;
    memset(&grid, 0, sizeof(grid));
    for (int i = 0; i < CITYGRID_CELLS; i++)
        grid.cells[i] = CITYGRID_BORDER;

    /* Create a small road network */
    for (int x = 5; x <= 10; x++)
        grid.cells[5 * CITYGRID_WIDTH + x] = CITYGRID_ROAD;
    for (int y = 3; y <= 8; y++)
        grid.cells[y * CITYGRID_WIDTH + 7] = CITYGRID_ROAD;

    grid.cells[5 * CITYGRID_WIDTH + 8] = CITYGRID_START;
    /* A shop south of (9,5), with its door to the north. */
    grid.cells[6 * CITYGRID_WIDTH + 9] = CITYGRID_PREMISES;
    grid.details[6 * CITYGRID_WIDTH + 9] = 1 << 2 | CITY_DIR_NORTH;
    grid.owners[6 * CITYGRID_WIDTH + 9] = 1;
    grid.addresses[0].trade = 3;

    return grid;
}

static void test_init(void) {
    CityNavState nav;
    city_nav_init(&nav, 5, 5, CITY_DIR_EAST);
    assert(nav.cell_x == 5);
    assert(nav.cell_y == 5);
    assert(nav.facing == CITY_DIR_EAST);
    assert(!nav.moving);
}

static void test_teleport_updates_interpolated_position(void) {
    CityNavState nav;
    city_nav_init(&nav, 5, 5, CITY_DIR_WEST);
    nav.moving = true;
    nav.move_progress = 0.5f;
    assert(city_nav_teleport(&nav, 20, 21));
    assert(nav.cell_x == 20 && nav.cell_y == 21);
    assert(nav.smooth_x == 20 * CITY_CELL_SIZE + CITY_CELL_SIZE * 0.5f);
    assert(nav.smooth_y == 21 * CITY_CELL_SIZE + CITY_CELL_SIZE * 0.5f);
    assert(nav.facing == CITY_DIR_WEST);
    assert(!nav.moving && nav.move_progress == 0.0f);
    assert(!city_nav_teleport(&nav, -1, 0));
}

static void test_cell_queries(void) {
    CityGridState grid = make_test_grid();
    assert(city_nav_is_road(&grid, 5, 5));
    assert(city_nav_is_road(&grid, 10, 5));
    assert(city_nav_is_wall(&grid, 0, 0));
    assert(city_nav_is_wall(&grid, 4, 5));
    assert(city_nav_is_road(&grid, 8, 5));
    grid.cells[5 * CITYGRID_WIDTH + 6] = CITYGRID_RAIL_A;
    assert(!city_nav_is_road(&grid, 6, 5) && !city_nav_is_wall(&grid, 6, 5));
    assert(city_nav_is_wall(&grid, -1, 0));
    assert(city_nav_is_wall(&grid, 64, 0));
}

static void test_doors_and_exits(void) {
    CityGridState grid = make_test_grid();
    assert(city_nav_door(&grid, 9, 5, CITY_DIR_SOUTH) == 1);
    assert(city_nav_door(&grid, 9, 5, CITY_DIR_NORTH) == 0);
    assert(city_nav_door(&grid, 8, 5, CITY_DIR_SOUTH) == 0);
    assert(city_nav_door(&grid, 8, 6, CITY_DIR_EAST) == 0); /* its side wall */
    assert(city_nav_door(&grid, 0, 0, CITY_DIR_WEST) == 0);
    int x, y;
    CityDirection facing;
    assert(city_nav_find_door(&grid, 1, &x, &y, &facing));
    assert(x == 9 && y == 5 && facing == CITY_DIR_SOUTH);
    assert(!city_nav_find_door(&grid, 2, &x, &y, &facing));
    assert(city_nav_exit_side(&grid, 63, 31) == -1);
    grid.details[31 * CITYGRID_WIDTH + 63] = 0x81;
    assert(city_nav_exit_side(&grid, 63, 31) == CITY_DIR_EAST);
}

static void test_move_forward(void) {
    CityGridState grid = make_test_grid();
    CityNavState nav;
    city_nav_init(&nav, 5, 5, CITY_DIR_EAST);

    assert(city_nav_can_move_forward(&nav, &grid));
    city_nav_move_forward(&nav, &grid);
    assert(nav.moving);

    city_nav_update(&nav, 1.0f);
    assert(!nav.moving);
    assert(nav.cell_x == 6);
    assert(nav.cell_y == 5);
}

static void test_blocked_move(void) {
    CityGridState grid = make_test_grid();
    CityNavState nav;
    city_nav_init(&nav, 5, 5, CITY_DIR_WEST);

    assert(!city_nav_can_move_forward(&nav, &grid));
    city_nav_move_forward(&nav, &grid);
    assert(!nav.moving);
    assert(nav.cell_x == 5);
}

static void test_nonroad_building_cell_is_blocked(void) {
    CityGridState grid = make_test_grid();
    CityNavState nav;
    city_nav_init(&nav, 6, 5, CITY_DIR_EAST);
    grid.cells[5 * CITYGRID_WIDTH + 7] = CITYGRID_HOUSE;
    assert(city_nav_is_wall(&grid, 7, 5));
    assert(!city_nav_can_move_forward(&nav, &grid));
    city_nav_move_forward(&nav, &grid);
    assert(!nav.moving);
    assert(nav.cell_x == 6 && nav.cell_y == 5);
}

static void test_road_feature_is_not_rendered_as_wall(void) {
    CityGridState grid = make_test_grid();
    grid.cells[5 * CITYGRID_WIDTH + 7] = CITYGRID_POST_BOX;
    assert(city_nav_is_road(&grid, 7, 5));
    assert(city_nav_is_wall(&grid, 7, 5) == false);

    CityNavState nav;
    city_nav_init(&nav, 6, 5, CITY_DIR_EAST);
    assert(city_nav_can_move_forward(&nav, &grid));
    city_nav_move_forward(&nav, &grid);
    city_nav_update(&nav, 1.0f);
    assert(nav.cell_x == 7 && nav.cell_y == 5);
}

static void test_turn(void) {
    CityNavState nav;
    city_nav_init(&nav, 5, 5, CITY_DIR_NORTH);

    city_nav_turn_right(&nav);
    assert(nav.facing == CITY_DIR_EAST);

    city_nav_turn_right(&nav);
    assert(nav.facing == CITY_DIR_SOUTH);

    city_nav_turn_left(&nav);
    assert(nav.facing == CITY_DIR_EAST);

    city_nav_turn_around(&nav);
    assert(nav.facing == CITY_DIR_WEST);
}

static void test_move_backward(void) {
    CityGridState grid = make_test_grid();
    CityNavState nav;
    city_nav_init(&nav, 6, 5, CITY_DIR_EAST);

    assert(city_nav_can_move_backward(&nav, &grid));
    city_nav_move_backward(&nav, &grid);
    assert(nav.moving);

    city_nav_update(&nav, 1.0f);
    assert(nav.cell_x == 5);
}

static void test_smooth_movement(void) {
    CityGridState grid = make_test_grid();
    CityNavState nav;
    city_nav_init(&nav, 5, 5, CITY_DIR_EAST);

    float start_x = nav.smooth_x;
    city_nav_move_forward(&nav, &grid);

    city_nav_update(&nav, 0.1f);
    assert(nav.moving);
    assert(nav.smooth_x > start_x);
    assert(nav.smooth_x < start_x + CITY_CELL_SIZE);
}

static void test_update_rejects_invalid_state(void) {
    CityNavState nav;
    city_nav_init(&nav, 0, 0, CITY_DIR_NORTH);
    nav.moving = true;
    nav.move_dx = -1;
    nav.move_dy = 0;
    city_nav_update(&nav, 1.0f);
    assert(!nav.moving);
    assert(nav.cell_x == 0 && nav.cell_y == 0);

    nav.cell_x = CITYGRID_WIDTH;
    nav.moving = true;
    city_nav_update(&nav, 1.0f);
    assert(!nav.moving);

    city_nav_init(&nav, 5, 5, CITY_DIR_EAST);
    nav.moving = true;
    nav.move_dx = 1;
    nav.move_dy = 1;
    city_nav_update(&nav, 1.0f);
    assert(!nav.moving);
    assert(nav.cell_x == 5 && nav.cell_y == 5);

    city_nav_init(&nav, 5, 5, CITY_DIR_EAST);
    city_nav_move_forward(&nav, &(CityGridState){0});
    /* A NaN time step must not poison smooth coordinates. */
    nav.moving = true;
    float smooth_x = nav.smooth_x;
    city_nav_update(&nav, NAN);
    assert(nav.smooth_x == smooth_x);
}

static void test_render(void) {
    CityGridState grid = make_test_grid();
    CityNavState nav;
    city_nav_init(&nav, 7, 5, CITY_DIR_NORTH);

    Lib3dState render;
    lib3d_init(&render);

    /* Polygon colours come from the original palette; lib3d draws nothing for
     * an index it cannot resolve.  A flat white fixture keeps every shaded
     * result grey, so it can never collide with the sky or ground constants
     * below. */
    static uint32_t palette[64];
    for (int i = 0; i < 64; i++) palette[i] = 0xFFFFFFFF;

    city_nav_render(&nav, &grid, &render, NULL, palette, 64);

    assert(render.vis_count > 0);

    static uint32_t dest[320 * 200];
    memset(dest, 0, sizeof(dest));
    lib3d_present(&render, dest, 320, 200, 32, 20);

    bool has_wall = false;
    for (int i = 0; i < 320 * 200; i++)
        if (dest[i] != 0xFF4466AA && dest[i] != 0xFF446644 && dest[i] != 0)
            has_wall = true;
    assert(has_wall);
}

/* Without the original palette no geometry is drawn.  lib3d used to invent a
 * colour ramp so every polygon rendered in fabricated colours. */
static void test_render_without_palette_draws_no_geometry(void) {
    CityGridState grid = make_test_grid();
    CityNavState nav;
    city_nav_init(&nav, 7, 5, CITY_DIR_NORTH);

    Lib3dState render;
    lib3d_init(&render);

    city_nav_render(&nav, &grid, &render, NULL, NULL, 0);

    static uint32_t dest[320 * 200];
    memset(dest, 0, sizeof(dest));
    lib3d_present(&render, dest, 320, 200, 32, 20);

    for (int i = 0; i < 320 * 200; i++)
        assert(dest[i] == 0xFF4466AA || dest[i] == 0xFF446644 || dest[i] == 0);
}

static void test_render_rejects_corrupt_coordinates(void) {
    CityGridState grid = make_test_grid();
    CityNavState nav;
    Lib3dState render;
    lib3d_init(&render);
    city_nav_init(&nav, 5, 5, CITY_DIR_NORTH);
    nav.cell_x = INT_MAX;
    city_nav_render(&nav, &grid, &render, NULL, NULL, 0);
    assert(render.vis_count == 0);
}

/* A postbox north of the party must appear ahead only when facing north, the
 * walls beside the party must be drawn, and walls must rise above the eye. */
static void test_render_matches_facing(void) {
    static CityGridState grid;
    static Lib3dState render;
    static uint32_t view[LIB3D_VP_WIDTH * LIB3D_VP_HEIGHT];
    uint32_t palette[CITY_NAV_COLORS];
    memset(&grid, 0, sizeof(grid));
    memset(grid.cells, CITYGRID_HOUSE, sizeof(grid.cells));
    for (int y = 10; y <= 30; y++)
        grid.cells[y * CITYGRID_WIDTH + 20] = CITYGRID_ROAD;
    grid.cells[17 * CITYGRID_WIDTH + 20] = CITYGRID_POST_BOX;
    for (int i = 0; i < CITY_NAV_COLORS; i++)
        palette[i] = city_nav_palette[i] == 0xFFA01818 ? 0xFFFF0000 : 0xFF808080;

    for (int dir = CITY_DIR_NORTH; dir <= CITY_DIR_SOUTH; dir += 2) {
        CityNavState nav;
        city_nav_init(&nav, 20, 20, (CityDirection)dir);
        lib3d_init(&render);
        city_nav_render(&nav, &grid, &render, NULL, palette, CITY_NAV_COLORS);
        lib3d_present(&render, view, LIB3D_VP_WIDTH, LIB3D_VP_HEIGHT, 0, 0);
        bool postbox = false;
        for (int y = 0; y < LIB3D_VP_HEIGHT; y++)
            for (int x = LIB3D_VP_WIDTH / 2 - 10; x < LIB3D_VP_WIDTH / 2 + 10; x++)
                postbox |= view[y * LIB3D_VP_WIDTH + x] == 0xFFFF0000;
        assert(postbox == (dir == CITY_DIR_NORTH));
        int above_eye = (LIB3D_VP_HEIGHT / 2 - 20) * LIB3D_VP_WIDTH;
        assert(view[above_eye] != 0xFF4466AA);
        assert(view[above_eye + LIB3D_VP_WIDTH - 1] != 0xFF4466AA);
        assert(view[above_eye + LIB3D_VP_WIDTH / 2] == 0xFF4466AA);
    }
}

int main(void) {
    test_init();
    test_render_matches_facing();
    test_teleport_updates_interpolated_position();
    test_cell_queries();
    test_doors_and_exits();
    test_move_forward();
    test_blocked_move();
    test_nonroad_building_cell_is_blocked();
    test_road_feature_is_not_rendered_as_wall();
    test_turn();
    test_move_backward();
    test_smooth_movement();
    test_update_rejects_invalid_state();
    test_render();
    test_render_without_palette_draws_no_geometry();
    test_render_rejects_corrupt_coordinates();
    printf("All liberation_city_nav tests passed\n");
    return 0;
}
